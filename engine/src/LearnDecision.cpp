#include "comp1/learn/Decision.h"
#include <plugkit/LearnLevels.h>
#include <cmath>
#include <stdexcept>
namespace comp1::learn {
int replayProfile(float*,int,int,int,const Settings&,double*,double*,const Stop&,float*);

static double db(double v){return 20*std::log10(std::max(3.162277660168379e-8,v));}
static double peak(Audio a){double p=0;for(float x:a)p=std::max(p,std::abs(double(x)));return db(p);}
static double rms(Audio a){double e=0;for(float x:a)e+=double(x)*x;return db(std::sqrt(e/a.size()));}
static Numbers levels(Audio a,int W){
    Numbers v;
    for(size_t i=0;i<a.size();i+=W)v.push_back(rms(a.subspan(i,W)));
    return v;
}
static double quant(Numbers x,double p,const Stop& stop={}){
    double z=(x.size()-1)*p;size_t i=size_t(z);
    if(!stop)std::sort(x.begin(),x.end());
    else {
        unsigned comparisons=0;
        std::sort(x.begin(),x.end(),[&](double a,double b){
            if((++comparisons & 4095u)==0)checkpoint(stop);
            return a<b;
        });
    }
    return std::lerp(x[i],x[std::min(i+1,x.size()-1)],z-i);
}
static int above(const Numbers& x){return std::count_if(x.begin(),x.end(),[](double v){return v>-60;});}
// The shared meter measures a single plane. Link frame maxima before
// computing activity so a quiet or anti-phase side cannot mask the other.
static plugkit::learn::Levels linkedLevels (Audio left, Audio right, int hz)
{
    using namespace plugkit::learn;
    const auto l = measure (left, hz);
    if (right.empty() || l.quality == Quality::incomplete || l.quality == Quality::invalid)
        return l;
    const auto r = measure (right, hz);
    if (r.quality == Quality::incomplete || r.quality == Quality::invalid)
        return r;

    Levels linked;
    linked.peak = std::max (l.peak, r.peak);
    linked.quality = l.quality == Quality::silent && r.quality == Quality::silent
                       ? Quality::silent : Quality::measured;
    Numbers all, active, stable;
    for (size_t i = 0; i < l.frames.size(); ++i)
    {
        const auto& a = l.frames[i];
        const auto& b = r.frames[i];
        all.push_back (std::max (a.rmsDb, b.rmsDb));
        linked.frames.push_back ({ all.back(), std::max (a.peakDb, b.peakDb),
                                   std::max (a.rms300Db, b.rms300Db), false });
    }
    linked.anchor = quantile (all, .95);
    linked.range = linked.anchor - quantile (all, .1);
    linked.aboveMinus60 = above (all);
    if (linked.quality == Quality::silent) return linked;

    int count = 0;
    for (size_t i = 0; i < linked.frames.size(); ++i)
    {
        auto& frame = linked.frames[i];
        frame.active = frame.rmsDb >= linked.anchor - 18;
        count += frame.active;
        if (i >= 15) count -= linked.frames[i - 15].active;
        if (! frame.active) continue;
        active.push_back (frame.rmsDb);
        linked.activePeak = std::max (linked.activePeak, frame.peakDb);
        if (i >= 14 && count >= 10) stable.push_back (frame.rms300Db);
    }
    linked.active = static_cast<int> (active.size());
    linked.stable = static_cast<int> (stable.size());
    if (! stable.empty()) linked.stableRms = quantile (stable, .5);
    linked.p10 = quantile (active, .1);
    linked.p90 = quantile (active, .9);
    return linked;
}

static Observation observeAt (Audio x, int hz, Audio right = {})
{
    const auto levels = linkedLevels (x, right, hz);
    Observation result;
    if (levels.quality == plugkit::learn::Quality::incomplete)
    {
        result.reasons = { "incomplete_capture" };
        return result;
    }
    result.peak = levels.peak;
    result.anchor = levels.anchor;
    result.range = levels.range;
    if (levels.clipped) result.reasons.push_back ("rail");
    if (levels.anchor < -50 || levels.aboveMinus60 < 20) result.reasons.push_back ("no signal");
    if ((levels.quality != plugkit::learn::Quality::silent && levels.active < 20)) result.reasons.push_back ("sparse");
    if (levels.range < 6) result.reasons.push_back ("no level contrast");
    if (! result.reasons.empty() || levels.quality != plugkit::learn::Quality::measured)
    {
        result.status = levels.quality == plugkit::learn::Quality::invalid ? Status::Invalid : Status::Insufficient;
        if (result.reasons.empty()) result.reasons.push_back ("invalid_input");
        return result;
    }
    result.status = Status::Valid;
    result.active = levels.active;
    result.activePeak = levels.activePeak;
    result.stable = levels.stable;
    result.stableRms = levels.stableRms;
    result.p10 = levels.p10;
    result.p90 = levels.p90;
    for (const auto& f : levels.frames)
        result.frames.push_back ({ f.rmsDb - levels.anchor, f.peakDb, f.rms300Db, f.active });
    return result;
}
Observation observe(Audio x){return observeAt(x,48000);}
// Runs a new private engine for each measurement. The only settings changed
// are on this disposable instance. No live parameter or host reference.
struct Replay {
    std::vector<float> y,second;
    Numbers g;
    Replay(Audio x,double threshold,int hz,const Stop& stop,Audio right={},const Settings* projected=nullptr):y(x.begin(),x.end()),g(x.size()){
        if(!right.empty())second.assign(right.begin(),right.end());
        checkpoint(stop);
        Numbers r(x.size()/16*6);
        Settings settings;
        settings.thresholdDb=threshold;
        if(projected)settings=*projected;
        int n=replayProfile(y.data(),int(x.size()),hz,0,settings,g.data(),r.data(),stop,second.empty()?nullptr:second.data());
        checkpoint(stop);
        if(n!=int(x.size()/16))throw std::runtime_error("missing telemetry");
        for(int i=0;i<n;i++){
            if(i%256==0)checkpoint(stop);
            auto b=g.begin()+16*i;
            if(std::abs(*std::max_element(b,b+16)-r[i*6+2])>=.001)
                throw std::runtime_error("detector mismatch");
        }
    }
    double maximum() const {return *std::max_element(g.begin(),g.end());}
};
static Measurement measure(Audio x,const Replay& r,double floor,int start,const CheckedMeter& meter,int hz,const Stop& stop,bool second=false){
    const int W=int(windowSamples(hz));
    checkpoint(stop);
    Audio output(second?r.second:r.y);
    Audio w=output.subspan(start);auto u=x.subspan(start);
    Numbers g(r.g.begin()+start,r.g.end()),entry;
    auto v=levels(x,W);
    for(int i=std::max(2,start/W);i<int(v.size());i++)
        if(v[i]>=floor&&v[i-1]<floor&&v[i-2]<floor)
            entry.push_back(rms(x.subspan(i*W,W/2))-rms(output.subspan(i*W,W/2)));
    auto seconds=[&](double t){return std::count_if(g.begin(),g.end(),[t](double a){return a>t;})/double(hz);};
    checkpoint(stop);
    Measurement a{*std::max_element(g.begin(),g.end()),quant(g,.95,stop),seconds(1),seconds(6),
        peak(u),peak(w),meter(w.data(),int(w.size())),{},{}};
    checkpoint(stop);
    if(!std::isfinite(a.truePeak))throw std::runtime_error("meter failure");
    if(!entry.empty())a.entry=quant(entry,.95);
    if(a.entry&&*a.entry>1.5)a.issues.push_back("entry");
    if(a.gr>6)a.issues.push_back("cap");
    if(a.truePeak> -1)a.issues.push_back("headroom");
    for(size_t i=0;i<w.size();i++)if(!u[i]&&w[i]){a.issues.push_back("zero");break;}
    return a;
}
static Decision evaluateImpl(Audio x,Token token,const CheckedMeter& meter,const Stop& stop,int hz,bool stereo=false,const Projection& project={}){
    checkpoint(stop);
    if(!supportedRate(hz))throw std::invalid_argument("sample rate");
    const int W=int(windowSamples(hz)),N=int(captureSamples(hz));
    if(!meter||x.size()>3*N||x.size()%W||!std::all_of(x.begin(),x.end(),[](float a){return std::isfinite(a);}))
        throw std::invalid_argument("audio");
    Decision d{};d.version=token;
    // Four seconds per plane. Live continuation is checked by PostCapture.
    Audio right;
    if(stereo){
        if(x.size()!=size_t(2*N)){d.reasons={"incomplete_capture"};return d;}
        right=x.subspan(N);x=x.first(N);
    }
    auto cap=x.first(std::min(x.size(),size_t(N)));
    auto& s=d.capture;s=observeAt(cap,hz,right);checkpoint(stop);d.reasons=s.reasons;
    if(s.status!=Status::Valid)return d;
    if(s.activePeak<=-18){d.reasons={"below_boundary"};return d;}
    auto maxAt=[&](double t){checkpoint(stop);return Replay(cap,t,hz,stop,right).maximum();};
    auto hit=[](double a){return a>=3&&a<=4;};
    d.stock=maxAt(-18);
    d.method="stock";
    if(!hit(d.stock)){
        d.method="one step";
        d.threshold=std::clamp(std::nearbyint(10*(-18+(d.stock-3.5)/.75))/10.,-54.,0.);
        if(!hit(maxAt(d.threshold))){
            double lo=-54,hi=0;
            if(maxAt(lo)<3.5){d.reasons={"threshold_bound"};return d;}
            for(int i=0;i<9;i++){
                double mid=(lo+hi)/2;
                if(maxAt(mid)>=3.5)lo=mid;else hi=mid;
            }
            d.method="bisection";d.threshold=lo;
        }
    }
    d.requested=d.threshold;
    if(project){
        d.rendered=project(d.requested);
        d.threshold=d.rendered->thresholdDb;
    }
    Replay render(cap,d.threshold,hz,stop,right,d.rendered ? &*d.rendered : nullptr);
    d.measured=measure(cap,render,s.anchor-18,0,meter,hz,stop);
    if(stereo){
        d.left=d.measured;
        d.right=measure(right,render,s.anchor-18,0,meter,hz,stop,true);
        auto& pair=*d.measured;
        const auto& b=*d.right;
        pair.inPeak=std::max(pair.inPeak,b.inPeak);
        pair.outPeak=std::max(pair.outPeak,b.outPeak);
        pair.truePeak=std::max(pair.truePeak,b.truePeak);
        pair.entry=std::max(pair.entry,b.entry);
        pair.issues.insert(pair.issues.end(),b.issues.begin(),b.issues.end());
    }
    auto &a=*d.measured;d.reasons=a.issues;
    if(!a.target())d.reasons.push_back("amount");
    if(a.inPeak-a.outPeak<.5)d.reasons.push_back("peak_unchanged");
    if(!d.preview()||x.size()==N)return d;
    auto post=x.subspan(N);auto l=levels(post,W);double p=peak(post),q=quant(l,.95);
    d.later=Later{p>s.peak+1||q>s.anchor+1,p,q};
    auto& b=*d.later;
    if(p>=0)b.reason="rail";
    else if(above(l)<20)b.reason="insufficient";
    else {
        b.measured=measure(x,Replay(x,d.threshold,hz,stop),s.anchor-18,N,meter,hz,stop);
        if(!b.measured->issues.empty())b.reason="guard";
        else if(b.outside){b.reason="range";b.action="recapture";}
        else {b.reason="observed";b.action="preview_only";}
    }
    return d;
}

Decision evaluate(Audio x,Token token,Meter meter){
    return evaluateImpl(x,token,meter,{},48000);
}
std::optional<Decision> evaluateUntil(Audio x,Token token,const CheckedMeter& meter,const Stop& stop,int hz,bool stereo,const Projection& project){
    try {
        auto result=evaluateImpl(x,token,meter,stop,hz,stereo,project);
        checkpoint(stop);
        return result;
    } catch(const EvaluationCancelled&) {
        return std::nullopt;
    }
}
}
