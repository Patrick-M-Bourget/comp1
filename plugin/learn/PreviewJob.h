#pragma once
#include "comp1/learn/Decision.h"
#include <future>
#include <chrono>
#include <memory>

namespace comp1::learn {
// One bounded slot per processor. Message-thread operations only. Closing the
// editor retires a token without destroying a future. Final teardown joins
// off the audio callback. No worker references a processor or editor.
class PreviewJob {
    Token owner = 0;
    std::shared_ptr<std::atomic<bool>> cancelled;
    std::future<Decision> pending;
public:
    ~PreviewJob() { cancel(owner); } // future is destroyed first
    bool busy() const { return pending.valid(); }
    bool owns(Token t) const { return t && owner==t && busy(); }
    void cancel(Token t) noexcept {
        if(owns(t)) { cancelled->store(true); owner=0; }
    }
    template<class Evaluate> void start(Audio x, Token t, Evaluate f) {
        if(busy()) return;
        cancelled=std::make_shared<std::atomic<bool>>(false);
        owner=t;
        pending=std::async(std::launch::async,[copy=std::vector<float>(x.begin(),x.end()),t,f,stop=cancelled] {
            if(stop->load())return Decision{};
            return f(Audio(copy),t,*stop);
        });
    }
    template<class Current> std::optional<Decision> poll(Current valid) {
        if(!busy()||pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return {};
        const auto token=owner;
        owner=0;
        if(!token || !valid(token)) {
            // Ignore even a failed old job. It cannot invalidate a new editor.
            try { (void)pending.get(); } catch (...) {}
            return {};
        }
        auto d=pending.get();
        if(d.version!=token || !valid(token))return {};
        return d;
    }
};
}
