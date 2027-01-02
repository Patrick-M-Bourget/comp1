#pragma once
#include "comp1/learn/Capture.h"
#include <vector>
#include <comp1/Settings.h>
#include <functional>
#include <string>
#include <optional>
namespace comp1::learn {
using Audio=std::span<const float>;
using Meter=double(*)(const float*,int);
using Reasons=std::vector<std::string>;
using Numbers=std::vector<double>;
enum class Status {Incomplete,Insufficient,Invalid,Valid};
struct Frame {double relativeRms,peak,rms300;bool active;};
struct Observation {
    Status status=Status::Incomplete;
    double peak=0,anchor=0,range=0,activePeak=-150,p10=0,p90=0;
    int active=0,stable=0;
    std::optional<double> stableRms;
    Reasons reasons;
    std::vector<Frame> frames;
};
struct Measurement {
    double gr,p95,over1,over6,inPeak,outPeak,truePeak;
    std::optional<double> entry;
    Reasons issues;
    bool target()const{return gr>=3&&gr<=4;}
};
struct Later {
    bool outside;
    double peak,p95;
    std::string action="dry",reason;
    std::optional<Measurement> measured;
};
// Optional control-thread projection. Only the private final render uses
// these exact host-representable values. The search is unchanged.
using Projection = std::function<Settings(double)>;
struct Decision {
    std::optional<Settings> rendered;
    double requested = -18;
    Token version;
    Observation capture;
    Reasons reasons;
    double threshold=-18, stock=0;
    std::string method;
    std::optional<Measurement> measured;
    std::optional<Measurement> left, right; // linked preview channel checks
    std::optional<Later> later;
    bool preview()const{return measured&&reasons.empty();}
};
Observation observe(Audio);
Decision evaluate(Audio,Token,Meter);

// Private worker only. Unwind disposable buffers at checkpoints. Cancellation
// returns no decision, including no suitability or threshold recommendation.
using Stop = std::function<bool()>;
using CheckedMeter = std::function<double(const float*,int)>;
struct EvaluationCancelled {};
inline void checkpoint(const Stop& stop) {
    if (stop && stop()) throw EvaluationCancelled{};
}
std::optional<Decision> evaluateUntil(Audio,Token,const CheckedMeter&,const Stop&,int rate=48000,bool stereo=false,const Projection& = {});
}
