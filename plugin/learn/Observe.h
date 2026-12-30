#pragma once
#include "Stream.h"
#include <comp1/Settings.h>
namespace comp1::learn {
class Observe : public Stream<comp1::Settings> {
public:
    void before(Token t,const comp1::Settings& s,double rate,int channels,
                const float* main,int n,bool offline) noexcept {
        push(t,s,!s.globalBypass&&!s.detectionAudition&&
             s.detectionSource==comp1::DetectionSource::Internal&&
             !offline&&rate==48000&&channels==1,main,n);
    }
};
}
