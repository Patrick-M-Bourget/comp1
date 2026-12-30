#include "comp1/learn/Decision.h"
#include <plugkit/OutputLevelTap.h>
#include <cmath>
#include <stdexcept>
namespace comp1::learn {
int replayTrace(float*,int,int,int,double,double,double*,double*);
constexpr int W=960,N=192000;
static double db(double v){return 20*std::log10(std::max(3.162277660168379e-8,v));}
static double peak(Audio a){double p=0;for(float x:a)p=std::max(p,std::abs(double(x)));return db(p);}
static double rms(Audio a){double e=0;for(float x:a)e+=double(x)*x;return db(std::sqrt(e/a.size()));}
static Numbers levels(Audio a){
    Numbers v;
    for(size_t i=0;i<a.size();i+=W)v.push_back(rms(a.subspan(i,W)));
    return v;
}
static double quant(Numbers x,double p){
    double z=(x.size()-1)*p;size_t i=size_t(z);
    std::sort(x.begin(),x.end());
    return std::lerp(x[i],x[std::min(i+1,x.size()-1)],z-i);
}
static int above(const Numbers& x){return std::count_if(x.begin(),x.end(),[](double v){return v>-60;});}
Observation observe(Audio x){
    Observation s;
    if(x.size()!=N){s.reasons={"incomplete_capture"};return s;}
    auto v=levels(x);
    s.peak=peak(x);s.anchor=quant(v,.95);s.range=s.anchor-quant(v,.1);
    Numbers active,stable;
    for(auto a:v)if(a>=s.anchor-18)active.push_back(a);
    if(s.peak>=0)s.reasons.push_back("rail");
    if(s.anchor< -50||above(v)<20)s.reasons.push_back("no signal");
    if(active.size()<20)s.reasons.push_back("sparse");
    if(s.range<6)s.reasons.push_back("no level contrast");
    if(!s.reasons.empty()){s.status=s.peak>=0?Status::Invalid:Status::Insufficient;return s;}
    s.status=Status::Valid;s.active=int(active.size());
    s.p10=quant(active,.1);s.p90=quant(active,.9);
    plugkit::OutputLevelTap tap;tap.prepare(48000);
    int count=0;
    for(size_t i=0;i<v.size();i++){
        tap.process(x.data()+i*W,W);auto level=tap.read();
        bool hit=v[i]>=s.anchor-18;
        s.frames.push_back({v[i]-s.anchor,level.peakDb,level.rmsDb,hit});
        count+=hit;if(i>=15)count-=s.frames[i-15].active;
        if(hit)s.activePeak=std::max(s.activePeak,double(level.peakDb));
        if(hit&&i>=14&&count>=10)stable.push_back(level.rmsDb);
    }
    s.stable=int(stable.size());if(s.stable)s.stableRms=quant(stable,.5);
    return s;
}
// Runs a new private engine for each measurement. The only settings changed
// are on this disposable instance. No live parameter or host reference.
struct Replay {
    std::vector<float> y;
    Numbers g;
    Replay(Audio x,double threshold):y(x.begin(),x.end()),g(x.size()){
        Numbers r(x.size()/16*6);
        int n=replayTrace(y.data(),int(x.size()),48000,0,threshold,4,g.data(),r.data());
        if(n!=int(x.size()/16))throw std::runtime_error("missing telemetry");
        for(int i=0;i<n;i++){
            auto b=g.begin()+16*i;
            if(std::abs(*std::max_element(b,b+16)-r[i*6+2])>=.001)
                throw std::runtime_error("detector mismatch");
        }
    }
    double maximum() const {return *std::max_element(g.begin(),g.end());}
};
static Measurement measure(Audio x,const Replay& r,double floor,int start,Meter meter){
    Audio w=Audio(r.y).subspan(start);auto u=x.subspan(start);
    Numbers g(r.g.begin()+start,r.g.end()),entry;
    auto v=levels(x);
    for(int i=std::max(2,start/W);i<int(v.size());i++)
        if(v[i]>=floor&&v[i-1]<floor&&v[i-2]<floor)
            entry.push_back(rms(x.subspan(i*W,480))-rms(Audio(r.y).subspan(i*W,480)));
    auto seconds=[&](double t){return std::count_if(g.begin(),g.end(),[t](double a){return a>t;})/48000.;};
    Measurement a{*std::max_element(g.begin(),g.end()),quant(g,.95),seconds(1),seconds(6),
        peak(u),peak(w),meter(w.data(),int(w.size())),{},{}};
    if(!std::isfinite(a.truePeak))throw std::runtime_error("meter failure");
    if(!entry.empty())a.entry=quant(entry,.95);
    if(a.entry&&*a.entry>1.5)a.issues.push_back("entry");
    if(a.gr>6)a.issues.push_back("cap");
    if(a.truePeak> -1)a.issues.push_back("headroom");
    for(size_t i=0;i<w.size();i++)if(!u[i]&&w[i]){a.issues.push_back("zero");break;}
    return a;
}
Decision evaluate(Audio x,Token token,Meter meter){
    if(!meter||x.size()>3*N||x.size()%W||!std::all_of(x.begin(),x.end(),[](float a){return std::isfinite(a);}))
        throw std::invalid_argument("audio");
    Decision d{};d.version=token;
    auto cap=x.first(std::min(x.size(),size_t(N)));
    auto& s=d.capture;s=observe(cap);d.reasons=s.reasons;
    if(s.status!=Status::Valid)return d;
    if(s.activePeak<=-18){d.reasons={"below_boundary"};return d;}
    auto maxAt=[&](double t){return Replay(cap,t).maximum();};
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
    d.measured=measure(cap,Replay(cap,d.threshold),s.anchor-18,0,meter);
    auto &a=*d.measured;d.reasons=a.issues;
    if(!a.target())d.reasons.push_back("amount");
    if(a.inPeak-a.outPeak<.5)d.reasons.push_back("peak_unchanged");
    if(!d.preview()||x.size()==N)return d;
    auto post=x.subspan(N);auto l=levels(post);double p=peak(post),q=quant(l,.95);
    d.later=Later{p>s.peak+1||q>s.anchor+1,p,q};
    auto& b=*d.later;
    if(p>=0)b.reason="rail";
    else if(above(l)<20)b.reason="insufficient";
    else {
        b.measured=measure(x,Replay(x,d.threshold),s.anchor-18,N,meter);
        if(!b.measured->issues.empty())b.reason="guard";
        else if(b.outside){b.reason="range";b.action="recapture";}
        else {b.reason="observed";b.action="preview_only";}
    }
    return d;
}
}
