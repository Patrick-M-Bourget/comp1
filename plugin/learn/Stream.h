#pragma once
#include "comp1/learn/Capture.h"
#include "PostCapture.h"
#include <memory>
namespace comp1::learn {
// Single audio producer. One serialized owner requests, reads only a completed
// generation, and makes a private copy before requesting the next one.
// No worker has access to the slot. Only the producer mutates its payload.
template<class Snapshot> class Stream {
    Epoch epoch;
    PostCapture post;
    // Allocate once on first supported prepare. Never replace a slot while the
    // editor may still hold its sealed view. Subsequent prepares retire tokens.
    std::unique_ptr<Capture> slot;
    std::atomic<int> prepared {0};
    static_assert(std::atomic<int>::is_always_lock_free);
    static_assert(captureSamples(96000)<(1u<<19));
    std::atomic<Token> requested{0}, completed{0}, progress{0};
    Snapshot first{}; // producer only
    Token producing=0;
    bool paired=false;
    std::size_t count=0;
public:
    void prepare(double hz) {
        prepared.store(0);
        invalidate();
        if(!supportedRate(hz))return;
        if(!slot)slot=std::make_unique<Capture>(epoch);
        prepared.store(static_cast<int>(hz));
    }
    int sampleRate() const noexcept {return prepared.load();}
    const Epoch& clock() const noexcept {return epoch;}
    void invalidate() noexcept {epoch.invalidate();}
    bool claim(Token t) noexcept {
        return t && epoch.value.compare_exchange_strong(t,t+1);
    }
    void reject(Token t) noexcept { (void)claim(t); }
    Token begin() noexcept {
        if(!sampleRate())return 0;
        const auto t=epoch.invalidate();
        post.discard();
        requested.store(t);
        return t;
    }
    Token request() const noexcept {return requested.load();}
    double fraction(Token t) const noexcept {
        auto v=progress.load();
        const int hz=sampleRate();
        return hz && epoch.current(t) && (v>>19)==t ? double(v & 524287u)/captureSamples(hz) : 0.;
    }
    void push(Token t,const Snapshot& s,bool allowed,const float* x,int n,const float* right=nullptr) noexcept {
        if(!epoch.current(t))return;
        const int hz=sampleRate();
        if(!hz||!allowed||n<0||(n&&!x)){reject(t);return;}
        if(!n){if(t==producing&&first!=s)reject(t);return;}
        if(t!=producing){
            post.restart(hz);
            producing=t;
            first=s;
            paired=right!=nullptr;
            slot->rearm(t,hz,paired);
            count=0;
        }
        if(first!=s||paired!=(right!=nullptr)){reject(t);return;}
        auto k=std::min(std::size_t(n),captureSamples(hz)-count);
        if(k){
            if(!slot->push(epoch,{x,k},right)){reject(t);return;}
            count+=k;
            progress.store((t<<19)|count);
        }
        if(k<std::size_t(n)&&!post.push(t,{x+k,std::size_t(n)-k},right?right+k:nullptr)){reject(t);return;}
        if(k&&count==captureSamples(hz)&&slot->seal(epoch))completed.store(t);
    }
    // Editor only. The producer resets the peak before publishing completion.
    bool readRange(Token t,ObservedRange& range) {
        if(!t||completed.load()!=t||!epoch.current(t))return false;
        range.read(post,t);
        return epoch.current(t);
    }
    const Capture* end() const noexcept {
        const Token t=request();
        return completed.load()==t&&epoch.current(t)?slot.get():nullptr;
    }
};
}
