#pragma once
#include <plugkit/TruePeak.h>
#include <cmath>
#include "comp1/learn/Decision.h"
namespace comp1::learn {
inline double peakUntil(const float* x,int n,const Stop& stop){
    plugkit::truepeak::Meter m;
    m.prepare(1);
    if(!stop)m.process(&x,1,n);
    else for(int offset=0;offset<n;offset+=256){
        checkpoint(stop);
        const auto* block=x+offset;
        m.process(&block,1,std::min(256,n-offset));
    }
    const float pad[plugkit::truepeak::Estimator::taps]{};
    const float* silence=pad;
    m.process(&silence,1,plugkit::truepeak::Estimator::taps);
    return 20*std::log10(std::max(m.take(),1.e-12));
}
inline double nativePeak(const float* x,int n){return peakUntil(x,n,{});}
}
