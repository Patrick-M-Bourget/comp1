#pragma once
#include "Stream.h"
#include <comp1/Settings.h>
namespace comp1::learn {
class Observe : public Stream<comp1::Settings> {
public:
    static bool supported(const comp1::Settings& s,int channels) noexcept {
        return channels==1 || (channels==2 && s.stereoPlacement==comp1::StereoPlacement::Stereo);
    }
    void before(Token t,const comp1::Settings& s,double rate,int channels,
                const float* main,int n,bool offline,const float* right=nullptr) noexcept {
        push(t,s,!s.globalBypass&&!s.detectionAudition&&
             s.detectionSource==comp1::DetectionSource::Internal&&
             !offline&&rate==sampleRate()&&supported(s,channels)&&
             (n==0 || (channels==2)==(right!=nullptr)),main,n,right);
    }
};
}
