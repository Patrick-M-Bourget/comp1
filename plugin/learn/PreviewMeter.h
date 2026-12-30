#pragma once
#include <plugkit/TruePeak.h>
#include <cmath>
namespace comp1::learn {
inline double nativePeak(const float* x,int n){
    plugkit::truepeak::Meter m;
    m.prepare(1);
    m.process(&x,1,n);
    const float pad[plugkit::truepeak::Estimator::taps]{};
    const float* silence=pad;
    m.process(&silence,1,plugkit::truepeak::Estimator::taps);
    return 20*std::log10(std::max(m.take(),1.e-12));
}
}
