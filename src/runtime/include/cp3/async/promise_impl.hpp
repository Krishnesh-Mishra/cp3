// =============================================================================
// cp3/async/promise_impl.hpp - the Promise machinery: state transitions, continuation
// registration, and the `then` / `catchError` / `finally` handlers.
//
// OWNERSHIP: runtime module. Included by cp3/async/promise.hpp (the public async ABI);
// generated code includes cp3/async/promise.hpp, never this file directly.
// =============================================================================
#pragma once

#include <exception>
#include <functional>
#include <memory>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "cp3/async/promise.hpp"

namespace cp3::runtime {
namespace detail {

// --- state transitions ------------------------------------------------------

template <class T>
void settleFulfilled(const std::shared_ptr<PromiseState<T>>& state) {
    static_assert(std::is_void_v<T>, "settleFulfilled(state) is for Promise<void>");
    if (state->status != PromiseStatus::Pending) {
        return;
    }
    state->status = PromiseStatus::Fulfilled;
    state->unhandled = false;
    // The rejected-only entries the promise can no longer run are dropped by
    // the drain, after the fulfilment entries have been posted.
    if (!state->continuations.empty()) {
        state->continuations.drainTo(currentLoop(), true);
    }
}

template <class T, class V>
void settleFulfilled(const std::shared_ptr<PromiseState<T>>& state, V&& value) {
    static_assert(!std::is_void_v<T>, "use settleFulfilled(state) for Promise<void>");
    if (state->status != PromiseStatus::Pending) {
        return;
    }
    // Assign the value BEFORE flipping `status`: `T`'s move/copy assignment
    // may throw (only inline-eligible `T` is nothrow-gated), and a throw must
    // leave the promise Pending -- never Fulfilled over a default or
    // half-assigned slot. Publishing the payload first is safe because
    // settlement is single-writer on the loop thread (promises are
    // loop-thread confined, as in `promoteToShared`): no reader observes the
    // slot until the continuations posted below run, after this returns.
    state->slot.value = std::forward<V>(value);
    state->status = PromiseStatus::Fulfilled;
    state->unhandled = false;
    if (!state->continuations.empty()) {
        state->continuations.drainTo(currentLoop(), true);
    }
}

template <class T>
void settleRejected(const std::shared_ptr<PromiseState<T>>& state, Thrown reason) {
    if (state->status != PromiseStatus::Pending) {
        return;
    }
    // Allocate the reason box BEFORE flipping `status` (see `setReasonBox`
    // in promise.hpp): `make_unique` is the only throwing step here --
    // `Thrown`'s move constructor is noexcept -- so a `bad_alloc` leaves the
    // promise Pending with its continuations and unhandled tracking
    // untouched, instead of Rejected with a null box silently reading as
    // the empty reason (and, from the noexcept `rejectFromCurrentException`,
    // an already-corrupted state at `std::terminate`).
    auto box = std::make_unique<Thrown>(std::move(reason));
    state->status = PromiseStatus::Rejected;
    state->setReasonBox(std::move(box));

    if (!state->continuations.hasRejectedObserver()) {
        // Fulfilment-only continuations can no longer run. Drop them now, as the
        // separate fulfilment list did, so a rejected promise does not keep
        // their captures (and the states they hold) alive.
        state->continuations.clear();
        // No observer: unhandled unless one arrives before the loop drains (D43).
        if (!state->unhandled) {
            state->unhandled = true;
            trackUnhandledState(state);
        }
        return;
    }
    state->unhandled = false;
    state->continuations.drainTo(currentLoop(), false);
}

template <class T>
void boxCurrentException(const std::shared_ptr<PromiseState<T>>& state) noexcept {
    try {
        throw;
    } catch (const Thrown& thrown) {
        settleRejected(state, thrown);
    } catch (const std::exception& ex) {
        settleRejected(state, Thrown::make(std::string(ex.what())));
    } catch (...) {
        settleRejected(state, Thrown::fromCurrentException());
    }
}

// --- continuation registration ---------------------------------------------

template <class T>
void addContinuation(const std::shared_ptr<PromiseState<T>>& state, Task fn,
                     ContinuationKind kind) {
    switch (state->status) {
        case PromiseStatus::Fulfilled:
            if (kind != ContinuationKind::Rejected) {
                currentLoop().postAtTail() = std::move(fn);
            }
            break;
        case PromiseStatus::Pending:
            state->continuations.push_back(std::move(fn), kind);
            break;
        case PromiseStatus::Rejected:
            if (kind != ContinuationKind::Fulfilled) {
                markObserved(state);
                currentLoop().postAtTail() = std::move(fn);
            }
            break;
    }
}

// Handle-taking registration: the no-promotion path for the `await` bridge
// (and, reusing the same overload, for combinator elements retained in
// `CombinatorState`). An inline-fulfilled promise posts exactly as the
// settled-shared branch above does - a microtask queued at registration
// time, behind everything queued earlier (FIFO) - except no state was ever
// allocated. Rejected-only observers of an inline promise drop the task,
// matching the fulfilled-shared branch. Every other shape delegates to the
// state overload unchanged (pending push, rejected mark-observed + post).
// `await_ready` stays false in `PromiseAwaiter`, so resumption is never
// inline even though no allocation happens either.
template <class T>
void addContinuation(Promise<T>& promise, Task fn, ContinuationKind kind) {
    if (promise.inlineFulfilled()) {
        if (kind != ContinuationKind::Rejected) {
            currentLoop().postAtTail() = std::move(fn);
        }
        return;
    }
    addContinuation(promise.sharedState(), std::move(fn), kind);
}

// --- settling a derived promise --------------------------------------------

template <class D>
void resolveVoid(const std::shared_ptr<PromiseState<D>>& dst) {
    static_assert(std::is_void_v<D>, "resolveVoid is for Promise<void>");
    settleFulfilled(dst);
}

template <class D>
void passThrough(const std::shared_ptr<PromiseState<D>>& state,
                 const std::shared_ptr<PromiseState<D>>& dst) {
    if constexpr (std::is_void_v<D>) {
        (void)state;
        settleFulfilled(dst);
    } else {
        settleFulfilled(dst, state->slot.value);
    }
}

template <class D, class R>
void resolveWith(const std::shared_ptr<PromiseState<D>>& dst, R&& value) {
    using Raw = std::remove_cvref_t<R>;
    if constexpr (is_promise_v<Raw>) {
        adopt<D>(static_cast<Promise<D>>(std::forward<R>(value)), dst);
    } else if constexpr (std::is_void_v<D>) {
        (void)value;
        settleFulfilled(dst);
    } else {
        settleFulfilled(dst, std::forward<R>(value));
    }
}

template <class D>
void rejectWith(const std::shared_ptr<PromiseState<D>>& dst, const Thrown& reason) {
    settleRejected(dst, reason);
}

template <class D>
void adopt(Promise<D> inner, const std::shared_ptr<PromiseState<D>>& dst) {
    const std::shared_ptr<PromiseState<D>> st = inner.sharedState();
    // One Both continuation instead of a fulfilled/rejected pair: the task
    // only ever runs after settlement, so it branches on the final status.
    // Two `shared_ptr` captures (32 bytes) instead of a `Promise<D>`
    // handle capture (48 bytes): smaller heap block either way (steps
    // exceed `Task`'s 24-byte inline capacity; see eventloop.hpp).
    addSettledContinuation<D>(st, [st, dst]() mutable {
        if (st->status == PromiseStatus::Fulfilled) {
            passThrough<D>(st, dst);
        } else {
            rejectWith<D>(dst, st->reasonRef());
        }
    });
}

template <class D>
void rejectFromCurrentException(const std::shared_ptr<PromiseState<D>>& dst) noexcept {
    try {
        throw;
    } catch (const Thrown& thrown) {
        settleRejected(dst, thrown);
    } catch (const std::exception& ex) {
        settleRejected(dst, Thrown::make(std::string(ex.what())));
    } catch (...) {
        settleRejected(dst, Thrown::fromCurrentException());
    }
}

// --- handler invocation ----------------------------------------------------

// `R` is the handler's (adapted) result type - see `detail::invokeHandler` and
// `detail::handler_result_t` in cp3/async/promise.hpp.

template <class T, class R, class D, class F>
void invokeFulfilled(const std::shared_ptr<PromiseState<T>>& st,
                     const std::shared_ptr<PromiseState<D>>& dst, F& onFulfilled) {
    if constexpr (std::is_void_v<T>) {
        if constexpr (std::is_void_v<R>) {
            onFulfilled();
            resolveVoid<D>(dst);
        } else {
            resolveWith<D>(dst, onFulfilled());
        }
    } else {
        if constexpr (std::is_void_v<R>) {
            (void)invokeHandler(onFulfilled, st->slot.value);
            resolveVoid<D>(dst);
        } else {
            resolveWith<D>(dst, invokeHandler(onFulfilled, st->slot.value));
        }
    }
}

template <class D, class F>
void invokeRejected(const std::shared_ptr<PromiseState<D>>& dst, const Thrown& reason,
                    F& onRejected) {
    using RR = handler_result_t<Thrown, F>;
    // A handler that yields no value (C++ `void`, or cp3 `Undefined` - the
    // spelling codegen gives an arrow with no return) fulfills the derived
    // promise. For a void derived that is a plain fulfilment; for a non-void
    // derived JS parity says "undefined", which cp3 approximates with a
    // value-initialised D.
    if constexpr (std::is_void_v<RR> ||
                  std::is_same_v<std::remove_cvref_t<RR>, Undefined>) {
        (void)invokeHandler(onRejected, reason);
        if constexpr (std::is_void_v<D>) {
            settleFulfilled(dst);
        } else {
            settleFulfilled(dst, D{});
        }
    } else if constexpr (is_promise_v<RR>) {
        resolveWith<D>(dst, invokeHandler(onRejected, reason));
    } else if constexpr (std::is_void_v<D>) {
        (void)invokeHandler(onRejected, reason);
        settleFulfilled(dst);
    } else {
        settleFulfilled(dst, invokeHandler(onRejected, reason));
    }
}

// Each step below is a single Both continuation for one then/catch/finally
// registration: it runs only after the source settles, so it branches on the
// source's final status instead of occupying one list slot (and one heap
// closure) per settlement path. Kind::Both counts as a rejected observer in
// ContinuationList::hasRejectedObserver, and addContinuation marks a rejected
// source observed for it exactly as it did for the old rejected entry, so
// unhandled-rejection tracking is unchanged. A settled source posts the one
// task (no dead counterpart is constructed), and a pending source holds one
// entry, keeping two registrations inside the list's inline slots.
// `self.sharedState()` below is the promotion point for an inline-fulfilled
// source: `then`/`catchError`/`finally` (and `adopt`) deliberately promote,
// paying the one state allocation the old `resolve()` paid eagerly, because
// their step tasks capture the shared state to read the settlement when they
// run. The allocation-free shapes are the never-observed `resolve()` and the
// direct-`await` path in awaiters.hpp, which bypasses these step tasks.
//
// Step closures capture both states as `shared_ptr`s (`st` + `dst`, 16 bytes
// each) rather than capturing the derived `Promise<D>` handle (32 bytes for
// `Promise<i64>`), shrinking the closure heap block (steps exceed `Task`'s
// 24-byte inline capacity and heap-allocate either way - measured faster
// than inlining them, see eventloop.hpp). The
// derived `shared_ptr` is `derived.sharedState()` taken from a `pending()`
// derived at registration time, so it keeps the state alive until the step
// runs precisely as the old handle capture did (and never promotes: a
// `pending()` derived is shared already).

// Step bodies, shared verbatim by the unfused closure steps below and
// the fused `FusedBlock` steps (`fused*Invoke`): the only difference
// between the paths is where the captures live (heap closure vs. fused
// block storage), never what runs or when the captures die.
template <class T, class R, class D, class F>
void runThenStep(const std::shared_ptr<PromiseState<T>>& st,
                 const std::shared_ptr<PromiseState<D>>& dst, F& onFulfilled) {
    if (st->status == PromiseStatus::Fulfilled) {
        try {
            invokeFulfilled<T, R, D, F>(st, dst, onFulfilled);
        } catch (...) {
            rejectFromCurrentException<D>(dst);
        }
    } else {
        rejectWith<D>(dst, st->reasonRef());
    }
}

template <class T, class R, class D, class F>
Task makeThenStep(const std::shared_ptr<PromiseState<T>>& st,
                  const std::shared_ptr<PromiseState<D>>& dst, F onFulfilled) {
    return [st, dst, onFulfilled = std::move(onFulfilled)]() mutable {
        runThenStep<T, R, D, F>(st, dst, onFulfilled);
    };
}

// Fused-step invoke for `Task::fromShared`: reads the captures out of
// the block's manual storage and runs the shared step body against the
// aliasing `dst` handle the Task Ops fabricated from the holder.
template <class T, class R, class D, class F>
void fusedThenInvoke(FusedBlock<T, D, std::tuple<std::decay_t<F>>>& block,
                     const std::shared_ptr<PromiseState<D>>& dst) {
    runThenStep<T, R, D, std::decay_t<F>>(*block.sourcePtr(), dst,
                                          std::get<0>(*block.handlersPtr()));
}

template <class T, class FR, class D, class F, class R>
void runThenBothStep(const std::shared_ptr<PromiseState<T>>& st,
                     const std::shared_ptr<PromiseState<D>>& dst, F& onFulfilled,
                     R& onRejected) {
    if (st->status == PromiseStatus::Fulfilled) {
        try {
            invokeFulfilled<T, FR, D, F>(st, dst, onFulfilled);
        } catch (...) {
            rejectFromCurrentException<D>(dst);
        }
    } else {
        try {
            invokeRejected<D, R>(dst, st->reasonRef(), onRejected);
        } catch (...) {
            rejectFromCurrentException<D>(dst);
        }
    }
}

template <class T, class FR, class D, class F, class R>
Task makeThenBothStep(const std::shared_ptr<PromiseState<T>>& st,
                      const std::shared_ptr<PromiseState<D>>& dst, F onFulfilled,
                      R onRejected) {
    return [st, dst, onFulfilled = std::move(onFulfilled),
            onRejected = std::move(onRejected)]() mutable {
        runThenBothStep<T, FR, D, F, R>(st, dst, onFulfilled, onRejected);
    };
}

template <class T, class FR, class D, class F, class R>
void fusedThenBothInvoke(
    FusedBlock<T, D, std::tuple<std::decay_t<F>, std::decay_t<R>>>& block,
    const std::shared_ptr<PromiseState<D>>& dst) {
    runThenBothStep<T, FR, D, std::decay_t<F>, std::decay_t<R>>(
        *block.sourcePtr(), dst, std::get<0>(*block.handlersPtr()),
        std::get<1>(*block.handlersPtr()));
}

template <class T, class R>
void runCatchStep(const std::shared_ptr<PromiseState<T>>& st,
                  const std::shared_ptr<PromiseState<T>>& dst, R& onRejected) {
    if (st->status == PromiseStatus::Fulfilled) {
        passThrough<T>(st, dst);
    } else {
        try {
            invokeRejected<T, R>(dst, st->reasonRef(), onRejected);
        } catch (...) {
            rejectFromCurrentException<T>(dst);
        }
    }
}

template <class T, class R>
Task makeCatchStep(const std::shared_ptr<PromiseState<T>>& st,
                   const std::shared_ptr<PromiseState<T>>& dst, R onRejected) {
    return [st, dst, onRejected = std::move(onRejected)]() mutable {
        runCatchStep<T, R>(st, dst, onRejected);
    };
}

template <class T, class R>
void fusedCatchInvoke(FusedBlock<T, T, std::tuple<std::decay_t<R>>>& block,
                      const std::shared_ptr<PromiseState<T>>& dst) {
    runCatchStep<T, std::decay_t<R>>(*block.sourcePtr(), dst,
                                     std::get<0>(*block.handlersPtr()));
}

// --- then / catch ----------------------------------------------------------

// Fused registration is gated on the handler tuple fitting the block's
// manual storage alignment/size bound; outside the gate the unfused
// path below runs byte-identically to the pre-fusion code. On the fused
// path the derived promise aliases `dst` inside the block (created
// BEFORE registration, so a registration throw unwinds the local derived
// handle only after the by-value task parameter's destructor has run
// `destroyStepStorage()` + holder release), and the block holder moves
// into the step task. `self.sharedState()` is the promotion point on
// both paths, exactly as before.
template <class T, class F>
auto thenImpl(const Promise<T>& self, F onFulfilled)
    -> Promise<unwrap_t<handler_result_t<T, F>>> {
    using R = handler_result_t<T, F>;
    using D = unwrap_t<R>;
    using HandlerTuple = std::tuple<std::decay_t<F>>;
    if constexpr (alignof(HandlerTuple) <= 8 && sizeof(HandlerTuple) <= 64) {
        using Block = FusedBlock<T, D, HandlerTuple>;
        const std::shared_ptr<PromiseState<T>> st = self.sharedState();
        auto block = std::allocate_shared<Block>(
            ::cp3::runtime::CappedRefPoolAllocator<Block>{});
        block->engageStep(st, HandlerTuple{std::move(onFulfilled)});
        Promise<D> derived(std::shared_ptr<PromiseState<D>>(block, &block->dst));
        addSettledContinuation<T>(
            st, Task::fromShared<Block>(
                    std::move(block),
                    Task::OpsTable<Block>{&fusedThenInvoke<T, R, D, F>}));
        return derived;
    } else {
        Promise<D> derived = Promise<D>::pending();
        const std::shared_ptr<PromiseState<T>> st = self.sharedState();
        addSettledContinuation<T>(
            st, makeThenStep<T, R, D, F>(st, derived.sharedState(),
                                         std::move(onFulfilled)));
        return derived;
    }
}

template <class T, class F, class R>
auto thenImpl(const Promise<T>& self, F onFulfilled, R onRejected)
    -> Promise<unwrap_t<handler_result_t<T, F>>> {
    using FR = handler_result_t<T, F>;
    using D = unwrap_t<FR>;
    using HandlerTuple = std::tuple<std::decay_t<F>, std::decay_t<R>>;
    if constexpr (alignof(HandlerTuple) <= 8 && sizeof(HandlerTuple) <= 64) {
        using Block = FusedBlock<T, D, HandlerTuple>;
        const std::shared_ptr<PromiseState<T>> st = self.sharedState();
        auto block = std::allocate_shared<Block>(
            ::cp3::runtime::CappedRefPoolAllocator<Block>{});
        block->engageStep(st, HandlerTuple{std::move(onFulfilled),
                                            std::move(onRejected)});
        Promise<D> derived(std::shared_ptr<PromiseState<D>>(block, &block->dst));
        addSettledContinuation<T>(
            st, Task::fromShared<Block>(
                    std::move(block),
                    Task::OpsTable<Block>{&fusedThenBothInvoke<T, FR, D, F, R>}));
        return derived;
    } else {
        Promise<D> derived = Promise<D>::pending();
        const std::shared_ptr<PromiseState<T>> st = self.sharedState();
        addSettledContinuation<T>(
            st, makeThenBothStep<T, FR, D, F, R>(st, derived.sharedState(),
                                                 std::move(onFulfilled),
                                                 std::move(onRejected)));
        return derived;
    }
}

template <class T, class R>
Promise<T> catchImpl(const Promise<T>& self, R onRejected) {
    using HandlerTuple = std::tuple<std::decay_t<R>>;
    if constexpr (alignof(HandlerTuple) <= 8 && sizeof(HandlerTuple) <= 64) {
        using Block = FusedBlock<T, T, HandlerTuple>;
        const std::shared_ptr<PromiseState<T>> st = self.sharedState();
        auto block = std::allocate_shared<Block>(
            ::cp3::runtime::CappedRefPoolAllocator<Block>{});
        block->engageStep(st, HandlerTuple{std::move(onRejected)});
        Promise<T> derived(std::shared_ptr<PromiseState<T>>(block, &block->dst));
        addSettledContinuation<T>(
            st, Task::fromShared<Block>(
                    std::move(block),
                    Task::OpsTable<Block>{&fusedCatchInvoke<T, R>}));
        return derived;
    } else {
        Promise<T> derived = Promise<T>::pending();
        const std::shared_ptr<PromiseState<T>> st = self.sharedState();
        addSettledContinuation<T>(
            st, makeCatchStep<T, R>(st, derived.sharedState(),
                                    std::move(onRejected)));
        return derived;
    }
}

// --- finally ---------------------------------------------------------------

template <class T, class F>
void runFinallyFulfilled(const std::shared_ptr<PromiseState<T>>& st,
                         const std::shared_ptr<PromiseState<T>>& dst, F& onFinally) {
    using RR = std::invoke_result_t<F>;
    if constexpr (is_promise_v<RR>) {
        using CU = unwrap_t<RR>;
        const Promise<CU> cleanup = onFinally();
        const std::shared_ptr<PromiseState<CU>> cst = cleanup.sharedState();
        // One Both continuation on the cleanup promise: cleanup fulfilled ->
        // the original value passes through; cleanup rejected -> its reason
        // replaces the outcome. Three state captures are 48 bytes and this
        // closure heap-allocates (a smaller block than the old handle
        // capture).
        addSettledContinuation<CU>(cst, [st, cst, dst]() mutable {
            if (cst->status == PromiseStatus::Fulfilled) {
                passThrough<T>(st, dst);
            } else {
                rejectWith<T>(dst, cst->reasonRef());
            }
        });
    } else {
        onFinally();
        passThrough<T>(st, dst);
    }
}

template <class T, class F>
void runFinallyRejected(const std::shared_ptr<PromiseState<T>>& st,
                        const std::shared_ptr<PromiseState<T>>& dst, F& onFinally) {
    using RR = std::invoke_result_t<F>;
    if constexpr (is_promise_v<RR>) {
        using CU = unwrap_t<RR>;
        const Promise<CU> cleanup = onFinally();
        const std::shared_ptr<PromiseState<CU>> cst = cleanup.sharedState();
        // One Both continuation on the cleanup promise: cleanup fulfilled ->
        // the original rejection stands; cleanup rejected -> its reason wins.
        // (48-byte capture: heap-allocated, as above.)
        addSettledContinuation<CU>(cst, [st, cst, dst]() mutable {
            if (cst->status == PromiseStatus::Fulfilled) {
                rejectWith<T>(dst, st->reasonRef());
            } else {
                rejectWith<T>(dst, cst->reasonRef());
            }
        });
    } else {
        onFinally();
        rejectWith<T>(dst, st->reasonRef());
    }
}

template <class T, class F>
void runFinallyStep(const std::shared_ptr<PromiseState<T>>& st,
                    const std::shared_ptr<PromiseState<T>>& dst, F& onFinally) {
    try {
        if (st->status == PromiseStatus::Fulfilled) {
            runFinallyFulfilled<T, F>(st, dst, onFinally);
        } else {
            runFinallyRejected<T, F>(st, dst, onFinally);
        }
    } catch (...) {
        rejectFromCurrentException<T>(dst);
    }
}

template <class T, class F>
Task makeFinallyStep(const std::shared_ptr<PromiseState<T>>& st,
                     const std::shared_ptr<PromiseState<T>>& dst, F onFinally) {
    return [st, dst, onFinally = std::move(onFinally)]() mutable {
        runFinallyStep<T, F>(st, dst, onFinally);
    };
}

template <class T, class F>
void fusedFinallyInvoke(FusedBlock<T, T, std::tuple<std::decay_t<F>>>& block,
                        const std::shared_ptr<PromiseState<T>>& dst) {
    runFinallyStep<T, std::decay_t<F>>(*block.sourcePtr(), dst,
                                       std::get<0>(*block.handlersPtr()));
}

template <class T, class F>
Promise<T> finallyImpl(const Promise<T>& self, F onFinally) {
    using HandlerTuple = std::tuple<std::decay_t<F>>;
    if constexpr (alignof(HandlerTuple) <= 8 && sizeof(HandlerTuple) <= 64) {
        using Block = FusedBlock<T, T, HandlerTuple>;
        const std::shared_ptr<PromiseState<T>> st = self.sharedState();
        auto block = std::allocate_shared<Block>(
            ::cp3::runtime::CappedRefPoolAllocator<Block>{});
        block->engageStep(st, HandlerTuple{std::move(onFinally)});
        Promise<T> derived(std::shared_ptr<PromiseState<T>>(block, &block->dst));
        addSettledContinuation<T>(
            st, Task::fromShared<Block>(
                    std::move(block),
                    Task::OpsTable<Block>{&fusedFinallyInvoke<T, F>}));
        return derived;
    } else {
        Promise<T> derived = Promise<T>::pending();
        const std::shared_ptr<PromiseState<T>> st = self.sharedState();
        addSettledContinuation<T>(st, makeFinallyStep<T, F>(
                                          st, derived.sharedState(),
                                          std::move(onFinally)));
        return derived;
    }
}

}  // namespace detail

// =============================================================================
// Coroutine glue (out-of-line: `Promise<T>` is complete here)
// =============================================================================
template <class T>
Promise<T> PromiseCoroutine<T>::get_return_object() noexcept {
    return Promise<T>(state);
}

inline Promise<void> PromiseCoroutine<void>::get_return_object() noexcept {
    return Promise<void>(state);
}

// =============================================================================
// Promise<T>::then / catchError / finally
// =============================================================================
template <class T>
template <class F>
auto Promise<T>::then(F onFulfilled) const
    -> Promise<detail::unwrap_t<detail::handler_result_t<T, F>>> {
    return detail::thenImpl<T, F>(*this, std::move(onFulfilled));
}

template <class T>
template <class F, class R>
auto Promise<T>::then(F onFulfilled, R onRejected) const
    -> Promise<detail::unwrap_t<detail::handler_result_t<T, F>>> {
    return detail::thenImpl<T, F, R>(*this, std::move(onFulfilled), std::move(onRejected));
}

template <class T>
template <class R>
Promise<T> Promise<T>::catchError(R onRejected) const {
    return detail::catchImpl<T, R>(*this, std::move(onRejected));
}

template <class T>
template <class F>
Promise<T> Promise<T>::finally(F onFinally) const {
    return detail::finallyImpl<T, F>(*this, std::move(onFinally));
}

}  // namespace cp3::runtime
