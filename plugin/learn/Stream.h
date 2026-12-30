#pragma once
#include "comp1/learn/Capture.h"
#include <memory>
namespace comp1::learn {
// Single audio producer. One serialized owner requests, reads only a completed
// generation, and makes a private copy before requesting the next one.
// No worker has access to the slot. Only the producer mutates its payload.
template<class Snapshot> class Stream {
    Epoch epoch;
    std::unique_ptr<Capture> slot=std::make_unique<Capture>(epoch);
    std::atomic<Token> requested{0}, completed{0}, progress{0};
    Snapshot first{}; // producer only
    Token producing=0;
    std::size_t count=0;
public:
    const Epoch& clock() const noexcept {return epoch;}
    void invalidate() noexcept {epoch.invalidate();}
    void reject(Token t) noexcept {
        if(t) epoch.value.compare_exchange_strong(t,t+1);
    }
    Token begin() noexcept {
        const auto t=epoch.invalidate();
        requested.store(t);
        return t;
    }
    Token request() const noexcept {return requested.load();}
    double fraction(Token t) const noexcept {
        auto v=progress.load();
        return (v>>18)==t ? double(v & 262143u)/192000. : 0.;
    }
    void push(Token t,const Snapshot& s,bool allowed,const float* x,int n) noexcept {
        if(!epoch.current(t))return;
        if(!allowed||n<0||(n&&!x)){reject(t);return;}
        if(t!=producing){
            producing=t;
            first=s;
            slot->rearm(t);
            count=0;
        }
        if(first!=s){reject(t);return;}
        if(count==192000||!n)return;
        auto k=std::min(std::size_t(n),192000-count);
        if(!slot->push(epoch,{x,k})){reject(t);return;}
        count+=k;
        progress.store((t<<18)|count);
        if(count==192000&&slot->seal(epoch))completed.store(t);
    }
    const Capture* end() const noexcept {
        const Token t=request();
        return completed.load()==t&&epoch.current(t)?slot.get():nullptr;
    }
};
}
