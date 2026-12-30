#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <span>
namespace comp1::learn {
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
    std::array<float,192000> samples;
    Token generation=0;
    std::size_t used=0;
    bool closed=false, failed=false;
public:
    explicit Capture(Epoch& session) : generation(session.invalidate()) {}
    void rearm(Token id) noexcept {generation=id;used=0;closed=failed=false;}
    Capture(const Capture&)=delete;
    Token version() const noexcept {return generation;}
    bool sealed() const noexcept {return closed&&!failed;}
    bool push(const Epoch& session,std::span<const float> block) noexcept {
        if(closed||failed||!session.current(generation)||block.size()>samples.size()-used){
            failed=true;return false;
        }
        std::copy(block.begin(),block.end(),samples.data()+used);
        used+=block.size();return true;
    }
    bool seal(const Epoch& session) noexcept {
        if(closed||failed||!session.current(generation)||used%960)return false;
        closed=true;return true;
    }
    std::span<const float> view(const Epoch& session) const noexcept {
        if(!closed||failed||!session.current(generation))return {};
        return {samples.data(),used};
    }
};
}
