// =============================================================================
// cp3/src/async/timers.cpp - the timer builtins of cp3/async/eventloop.hpp.
//
// OWNERSHIP: runtime module. `setTimeout`/`setInterval`/`clearTimeout`/
// `clearInterval` are core builtins because they map directly onto the loop
// (docs/language-spec/14-async.md). The loop itself lives in eventloop.cpp;
// this TU is the builtin surface, including the repeating-timer bookkeeping.
// =============================================================================
#include <map>
#include <memory>
#include <mutex>
#include <utility>

#include "cp3/async/eventloop.hpp"

namespace cp3::runtime {

TimerHandle setTimeout(Task fn, double delayMs) {
    return currentLoop().addTimer(static_cast<std::int64_t>(delayMs < 0 ? 0 : delayMs),
                                  std::move(fn));
}

void clearTimeout(TimerHandle handle) { currentLoop().cancelTimer(handle); }

namespace {

struct IntervalState {
    EventLoop* loop = nullptr;
    Task fn;
    std::int64_t periodMs = 1;
    std::int64_t nextDeadline = 0;
    EventLoop::TimerId current = 0;
    bool active = true;
};

void armInterval(const std::shared_ptr<IntervalState>& state) {
    // Pass the absolute next deadline through: advancing from the previous
    // deadline keeps late wake-ups from shifting the interval, and no clock
    // reading is taken here or in `addTimerAt` to drift it. Only the
    // pending timer and the registry own the state.
    state->current = state->loop->addTimerAt(state->nextDeadline, [state]() {
        if (!state->active) return;
        state->nextDeadline += state->periodMs;
        state->fn();
        if (state->active) armInterval(state);
    });
}

// Lazy function-local statics, not namespace-scope objects: a namespace-scope
// std::mutex/std::map forces a static initializer (and destructor registration)
// into every program that links this TU, which keeps the winpthread and
// Rb-tree machinery alive even when no interval ever runs. A program that never
// calls setInterval must not pay for them at startup or in binary size.
std::mutex& intervalMutex() {
    static std::mutex mutex;
    return mutex;
}
std::map<TimerHandle, std::shared_ptr<IntervalState>>& intervals() {
    static std::map<TimerHandle, std::shared_ptr<IntervalState>> registry;
    return registry;
}
TimerHandle nextInterval = 1;

}  // namespace

TimerHandle setInterval(Task fn, double intervalMs) {
    EventLoop& loop = currentLoop();
    auto state = std::make_shared<IntervalState>();
    state->loop = &loop;
    state->fn = std::move(fn);
    // libuv/Node clamp a timer's period to at least 1 ms; a zero period would
    // re-arm on a never-advancing deadline and spin without yielding.
    state->periodMs = static_cast<std::int64_t>(intervalMs) < 1
                          ? 1
                          : static_cast<std::int64_t>(intervalMs);
    state->nextDeadline = EventLoop::nowMs() + state->periodMs;
    std::lock_guard<std::mutex> lock(intervalMutex());
    const TimerHandle handle = nextInterval++;
    intervals().emplace(handle, state);
    try {
        armInterval(state);
    } catch (...) {
        intervals().erase(handle);
        throw;
    }
    return handle;
}

void clearInterval(TimerHandle handle) {
    std::shared_ptr<IntervalState> state;
    {
        std::lock_guard<std::mutex> lock(intervalMutex());
        auto it = intervals().find(handle);
        if (it == intervals().end()) {
            return;
        }
        state = it->second;
        intervals().erase(it);
    }
    state->active = false;
    if (state->current != 0) {
        state->loop->cancelTimer(state->current);
    }
}

}  // namespace cp3::runtime
