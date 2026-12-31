#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <span>
namespace comp1::learn {
inline constexpr bool supportedRate(double hz) noexcept {
    return hz==44100 || hz==48000 || hz==96000;
}
inline constexpr unsigned windowSamples(int hz) noexcept { return unsigned(hz/50); }
inline constexpr unsigned captureSamples(int hz) noexcept { return unsigned(hz*4); }
using Token=std::uint64_t;
static_assert(std::atomic<Token>::is_always_lock_free);
struct Epoch {
    std::atomic<Token> value{0};
    Token invalidate() noexcept { return ++value; }
    bool current(Token token) const noexcept { return token && token==value.load(); }
};
// One producer owns an armed buffer. After sealing, hand off by external
// synchronized ownership transfer; never recycle until worker returns it.
// Only Epoch can be touched concurrently. No allocation or lock in push.
class Capture {
    // Two bounded contiguous planes. Progress counts frames, never floats.
    std::array<float,2*captureSamples(96000)> samples;
    unsigned stride=captureSamples(48000);
    bool paired=false;
    unsigned frameSize=windowSamples(48000);
    Token generation=0;
    std::size_t used=0;
    bool closed=false, failed=false;
public:
    explicit Capture(Epoch& session) : generation(session.invalidate()) {}
    void rearm(Token id,int hz=48000,bool two=false) noexcept {paired=two;stride=supportedRate(hz)?captureSamples(hz):0;frameSize=supportedRate(hz)?windowSamples(hz):0;generation=id;used=0;closed=failed=false;}
    Capture(const Capture&)=delete;
    Token version() const noexcept {return generation;}
    bool sealed() const noexcept {return closed&&!failed;}
    bool push(const Epoch& session,std::span<const float> block,const float* right=nullptr) noexcept {
        if(closed||failed||!session.current(generation)||paired!=(right!=nullptr)||block.size()>stride-used){
            failed=true;return false;
        }
        std::copy(block.begin(),block.end(),samples.data()+used);
        if(right)std::copy_n(right,block.size(),samples.data()+stride+used);
        used+=block.size();return true;
    }
    bool seal(const Epoch& session) noexcept {
        if(closed||failed||!session.current(generation)||!frameSize||used%frameSize||(paired&&used!=stride))return false;
        closed=true;return true;
    }
    std::span<const float> view(const Epoch& session) const noexcept {
        if(!closed||failed||!session.current(generation))return {};
        return {samples.data(),paired?used*2:used};
    }
};
}
