#pragma once
#include "comp1/learn/Decision.h"
#include <future>
#include <chrono>
namespace comp1::learn {
// Message-thread methods only. Async captures only its immutable copy.
class PreviewJob {
    std::future<Decision> pending;
public:
    bool busy() const { return pending.valid(); }
    template<class Evaluate> void start(Audio x, Token t, Evaluate f) {
        pending=std::async(std::launch::async,[copy=std::vector<float>(x.begin(),x.end()),t,f] {
            return f(Audio(copy),t);
        });
    }
    template<class Current> std::optional<Decision> poll(Current valid) {
        if(!busy()||pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return {};
        auto d=pending.get();
        if(!valid(d.version))return {};
        return d;
    }
};
}
