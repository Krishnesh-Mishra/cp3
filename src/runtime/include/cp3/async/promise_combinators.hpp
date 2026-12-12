// =============================================================================
// cp3/async/promise_combinators.hpp - `Promise.all` / `.race` / `.allSettled`.
//
// OWNERSHIP: runtime module. Included by cp3/async/promise.hpp; generated code emits
// `::cp3::runtime::all|race|allSettled(...)` over a `std::vector<Promise<T>>`.
//
//   * `all`        - resolves with the values in input order; rejects as soon as
//                    any promise rejects. The result is a cp3 array
//                    (`Array<T>`), so the awaited value has the array surface
//                    (`.length`, `[i]`, `.join(",")`).
//   * `race`       - settles as soon as any promise settles (first wins).
//   * `allSettled` - always resolves, with each result tagged ok/error
//                    (`Settled<T>`), again as a cp3 array.
//
// All three leave every input promise observed, so combining promises can never
// itself produce an unhandled rejection.
// =============================================================================
#pragma once

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

#include <function2/function2.hpp>

#include "cp3/async/promise.hpp"

namespace cp3::runtime {

/// An `allSettled` result: `ok` plus either the value or the rejection reason.
template <class T>
struct Settled {
    bool ok = false;
    T value{};
    Thrown reason;

    static Settled fulfilled(T v) {
        Settled s;
        s.ok = true;
        s.value = std::move(v);
        return s;
    }
    static Settled rejected(Thrown r) {
        Settled s;
        s.ok = false;
        s.reason = std::move(r);
        return s;
    }
};

template <>
struct Settled<void> {
    bool ok = false;
    Thrown reason;

    static Settled fulfilled() {
        Settled s;
        s.ok = true;
        return s;
    }
    static Settled rejected(Thrown r) {
        Settled s;
        s.ok = false;
        s.reason = std::move(r);
        return s;
    }
};

namespace detail {

/// Placeholder slot type for combinators that retain no indexed results
/// (`race`, `all<void>`, `any<void>`): their `results` vector stays empty, so
/// this type is never actually stored.
struct NoStorage {};

/// One pooled allocation per combinator call, shared by every combinator:
/// the input handles, the indexed result slots, the countdown and the derived
/// promise live together, so each per-element continuation captures only this
/// state and its index (`[state, i]`, 24 bytes, inline in the continuation
/// task's small buffer) instead of the element state, the derived promise
/// and any separate countdown/results handles as well. `results` holds the
/// values for `all`, the `Settled` records for `allSettled`, and the rejection
/// reasons for `any<T>`; it stays empty for `race`/`all<void>`/`any<void>`.
/// `remaining` counts the continuations not yet run: every continuation
/// decrements it exactly once, on both settlement paths, under the
/// one-loop-per-thread contract (`promise.hpp`: one loop per thread,
/// continuations are microtasks; `eventloop.hpp`: `post()` is loop-thread
/// only), so a plain `size_t` is exact - the former `AllState`/`AnyState`
/// and the separate `size_t` countdowns already relied on this. `elements`
/// is never mutated after construction, and every not-yet-run continuation
/// task holds this state, so `elements[i]` stays readable in its own
/// continuation; the state (and with it the element handles) is released
/// when the last such task is destroyed by the loop after running.
template <class T, class D, class Storage>
struct CombinatorState {
    // The input handles, moved in (not copied) so the combinator does not pay
    // a refcount pair per element. They keep the element states alive.
    std::vector<Promise<T>> elements;
    std::vector<Storage> results;
    std::size_t remaining = 0;
    // For `all`/`allSettled` the derived promise resolves with a cp3 array, so
    // the awaited value has the array surface (`.length`, `[i]`, `.join(",")`).
    Promise<D> derived;

    CombinatorState(Promise<D> promise, std::vector<Promise<T>> inputs,
                    std::size_t slots)
        : elements(std::move(inputs)), results(slots),
          remaining(elements.size()), derived(std::move(promise)) {}
};

template <class T, std::enable_if_t<!std::is_void_v<T>, int> = 0>
Promise<Array<T>> allImpl(std::vector<Promise<T>> promises) {
    Promise<Array<T>> derived = Promise<Array<T>>::pending();
    const std::size_t count = promises.size();
    if (count == 0) {
        derived.fulfill(makeArray<T>(std::vector<T>{}));
        return derived;
    }
    auto state = makeRef<CombinatorState<T, Array<T>, T>>(
        derived, std::move(promises), count);
    for (std::size_t i = 0; i < count; ++i) {
        // One continuation per element observes both settlements: fulfilment
        // copies the value into input order, rejection settles the derived
        // promise with the first reason (later ones are no-ops). The element
        // handle is kept alive by `state->elements`, so the continuation
        // captures only this state and its index, and reads the element
        // through the handle accessors when it runs. Registration uses the
        // handle-taking overload: an inline-fulfilled element posts its
        // continuation without ever promoting to a state allocation, while
        // pending/rejected elements take the identical shared path as
        // before (the element they were registered on is this same retained
        // handle, so its slot/reason stay readable in the task).
        addSettledContinuation<T>(state->elements[i], [state, i]() {
            const Promise<T>& element = state->elements[i];
            --state->remaining;
            if (element.rejected()) {
                if (!state->derived.settled()) {
                    state->derived.rejectWith(element.reason());
                }
                return;
            }
            // A rejection already settled the derived promise: the result
            // slot is dead, so skip copying the value into it.
            if (state->derived.settled()) {
                return;
            }
            state->results[i] = element.value();
            if (state->remaining == 0) {
                std::vector<T> results = std::move(state->results);
                state->derived.fulfill(makeArray<T>(std::move(results)));
            }
        });
    }
    return derived;
}

inline Promise<void> allVoidImpl(std::vector<Promise<void>> promises) {
    Promise<void> derived = Promise<void>::pending();
    const std::size_t count = promises.size();
    if (count == 0) {
        derived.fulfill();
        return derived;
    }
    auto state = makeRef<CombinatorState<void, void, NoStorage>>(
        derived, std::move(promises), 0);
    for (std::size_t i = 0; i < count; ++i) {
        // One continuation observes both settlements (as in `allImpl`):
        // rejection settles the derived promise with the first reason,
        // fulfilment completes it once every element has fulfilled (the
        // countdown reaches zero on a fulfilment only while unsettled,
        // which implies no rejection has run).
        addSettledContinuation<void>(state->elements[i], [state, i]() {
            const Promise<void>& element = state->elements[i];
            --state->remaining;
            if (element.rejected()) {
                if (!state->derived.settled()) {
                    state->derived.rejectWith(element.reason());
                }
                return;
            }
            if (state->remaining == 0 && !state->derived.settled()) {
                state->derived.fulfill();
            }
        });
    }
    return derived;
}

template <class T, std::enable_if_t<!std::is_void_v<T>, int> = 0>
Promise<T> raceImpl(std::vector<Promise<T>> promises) {
    Promise<T> derived = Promise<T>::pending();
    if (promises.empty()) {
        // `Promise.race([])` never settles (JS parity), exactly as before.
        return derived;
    }
    auto state = makeRef<CombinatorState<T, T, NoStorage>>(
        derived, std::move(promises), 0);
    for (std::size_t i = 0; i < state->elements.size(); ++i) {
        // One continuation observes both settlements; first settlement wins.
        // Later continuations (losers settling late) are no-ops beyond the
        // countdown: they copy neither value nor reason.
        addSettledContinuation<T>(state->elements[i], [state, i]() {
            --state->remaining;
            if (state->derived.settled()) {
                return;
            }
            const Promise<T>& element = state->elements[i];
            if (element.rejected()) {
                state->derived.rejectWith(element.reason());
            } else {
                state->derived.fulfill(element.value());
            }
        });
    }
    return derived;
}

inline Promise<void> raceVoidImpl(std::vector<Promise<void>> promises) {
    Promise<void> derived = Promise<void>::pending();
    if (promises.empty()) {
        return derived;
    }
    auto state = makeRef<CombinatorState<void, void, NoStorage>>(
        derived, std::move(promises), 0);
    for (std::size_t i = 0; i < state->elements.size(); ++i) {
        // One continuation observes both settlements; first settlement wins.
        addSettledContinuation<void>(state->elements[i], [state, i]() {
            --state->remaining;
            if (state->derived.settled()) {
                return;
            }
            const Promise<void>& element = state->elements[i];
            if (element.rejected()) {
                state->derived.rejectWith(element.reason());
            } else {
                state->derived.fulfill();
            }
        });
    }
    return derived;
}

template <class T, std::enable_if_t<!std::is_void_v<T>, int> = 0>
Promise<Array<Settled<T>>> allSettledImpl(std::vector<Promise<T>> promises) {
    Promise<Array<Settled<T>>> derived =
        Promise<Array<Settled<T>>>::pending();
    const std::size_t count = promises.size();
    if (count == 0) {
        derived.fulfill(makeArray<Settled<T>>(std::vector<Settled<T>>{}));
        return derived;
    }
    auto state = makeRef<CombinatorState<T, Array<Settled<T>>, Settled<T>>>(
        derived, std::move(promises), count);
    for (std::size_t i = 0; i < count; ++i) {
        // One continuation observes both settlements and records the outcome
        // indexed by input position, so out-of-order completion still yields
        // input-order results, exactly as the former fulfil/reject pair did.
        // The derived promise cannot settle before the last continuation, so
        // the settled guard only fires if its handle was settled externally.
        addSettledContinuation<T>(state->elements[i], [state, i]() {
            const Promise<T>& element = state->elements[i];
            --state->remaining;
            if (!state->derived.settled()) {
                if (element.rejected()) {
                    state->results[i] = Settled<T>::rejected(element.reason());
                } else {
                    state->results[i] = Settled<T>::fulfilled(element.value());
                }
            }
            if (state->remaining == 0 && !state->derived.settled()) {
                state->derived.fulfill(
                    makeArray<Settled<T>>(std::move(state->results)));
            }
        });
    }
    return derived;
}

inline Promise<Array<Settled<void>>> allSettledVoidImpl(
    std::vector<Promise<void>> promises) {
    Promise<Array<Settled<void>>> derived =
        Promise<Array<Settled<void>>>::pending();
    const std::size_t count = promises.size();
    if (count == 0) {
        derived.fulfill(makeArray<Settled<void>>(std::vector<Settled<void>>{}));
        return derived;
    }
    auto state =
        makeRef<CombinatorState<void, Array<Settled<void>>, Settled<void>>>(
            derived, std::move(promises), count);
    for (std::size_t i = 0; i < count; ++i) {
        // One continuation observes both settlements (see allSettledImpl).
        addSettledContinuation<void>(state->elements[i], [state, i]() {
            const Promise<void>& element = state->elements[i];
            --state->remaining;
            if (!state->derived.settled()) {
                if (element.rejected()) {
                    state->results[i] = Settled<void>::rejected(element.reason());
                } else {
                    state->results[i] = Settled<void>::fulfilled();
                }
            }
            if (state->remaining == 0 && !state->derived.settled()) {
                state->derived.fulfill(
                    makeArray<Settled<void>>(std::move(state->results)));
            }
        });
    }
    return derived;
}

}  // namespace detail

/// `Promise.all([...])`. The result is a cp3 array of the values, in input
/// order, so the awaited value has the array surface (`.length`, `[i]`,
/// `.join(",")`).
template <class T, std::enable_if_t<!std::is_void_v<T>, int> = 0>
Promise<Array<T>> all(std::vector<Promise<T>> promises) {
    return detail::allImpl<T>(std::move(promises));
}
inline Promise<void> all(std::vector<Promise<void>> promises) {
    return detail::allVoidImpl(std::move(promises));
}

/// `Promise.race([...])`.
template <class T, std::enable_if_t<!std::is_void_v<T>, int> = 0>
Promise<T> race(std::vector<Promise<T>> promises) {
    return detail::raceImpl<T>(std::move(promises));
}
inline Promise<void> race(std::vector<Promise<void>> promises) {
    return detail::raceVoidImpl(std::move(promises));
}

/// `Promise.allSettled([...])`. The result is a cp3 array of settled records.
template <class T, std::enable_if_t<!std::is_void_v<T>, int> = 0>
Promise<Array<Settled<T>>> allSettled(std::vector<Promise<T>> promises) {
    return detail::allSettledImpl<T>(std::move(promises));
}
inline Promise<Array<Settled<void>>> allSettled(
    std::vector<Promise<void>> promises) {
    return detail::allSettledVoidImpl(std::move(promises));
}

/// `Promise.any([...])`.
///   * resolves as soon as any input fulfils, with that value;
///   * rejects with an `AggregateError` (message "All promises were rejected")
///     when every input rejected; an empty input rejects the same way.
namespace detail {

template <class T, std::enable_if_t<!std::is_void_v<T>, int> = 0>
Promise<T> anyImpl(std::vector<Promise<T>> promises) {
    Promise<T> derived = Promise<T>::pending();
    const std::size_t count = promises.size();
    if (count == 0) {
        derived.rejectWith(Thrown::makeError(makeRef<AggregateError>()));
        return derived;
    }
    // `results` is the indexed reasons storage for `any<T>`.
    auto state = makeRef<CombinatorState<T, T, Thrown>>(
        derived, std::move(promises), count);
    for (std::size_t i = 0; i < count; ++i) {
        // One continuation observes both settlements: fulfilment resolves
        // the derived promise, rejection counts down toward the aggregate.
        // The aggregate is built only when the last continuation runs and
        // every input rejected (any earlier fulfilment would have settled
        // the derived promise, which the guard then honours by skipping the
        // reason copy and the aggregate build entirely).
        addSettledContinuation<T>(state->elements[i], [state, i]() {
            const Promise<T>& element = state->elements[i];
            --state->remaining;
            if (element.rejected()) {
                if (state->derived.settled()) {
                    return;
                }
                state->results[i] = element.reason();
                if (state->remaining == 0) {
                    std::vector<Ref<Error>> errors;
                    errors.reserve(state->results.size());
                    for (const Thrown& reason : state->results) {
                        if (const Ref<Error>* boxed =
                                reason.get<Ref<Error>>()) {
                            errors.push_back(*boxed);
                        } else {
                            errors.push_back(
                                makeRef<Error>(reason.toString()));
                        }
                    }
                    auto aggregate = makeRef<AggregateError>(
                        makeArray<Ref<Error>>(std::move(errors)),
                        std::string("All promises were rejected"));
                    state->derived.rejectWith(
                        Thrown::makeError(std::move(aggregate)));
                }
                return;
            }
            if (!state->derived.settled()) {
                state->derived.fulfill(element.value());
            }
        });
    }
    return derived;
}

inline Promise<void> anyVoidImpl(std::vector<Promise<void>> promises) {
    Promise<void> derived = Promise<void>::pending();
    const std::size_t count = promises.size();
    if (count == 0) {
        derived.rejectWith(Thrown::makeError(makeRef<AggregateError>()));
        return derived;
    }
    // As before, the rejection reasons themselves are not retained: the
    // aggregate is the default-constructed `AggregateError` (empty error
    // list, message "All promises were rejected"), built only when the last
    // continuation runs and every input rejected.
    auto state = makeRef<CombinatorState<void, void, NoStorage>>(
        derived, std::move(promises), 0);
    for (std::size_t i = 0; i < count; ++i) {
        addSettledContinuation<void>(state->elements[i], [state, i]() {
            const Promise<void>& element = state->elements[i];
            --state->remaining;
            if (element.rejected()) {
                if (state->remaining == 0 && !state->derived.settled()) {
                    state->derived.rejectWith(
                        Thrown::makeError(makeRef<AggregateError>()));
                }
            } else if (!state->derived.settled()) {
                state->derived.fulfill();
            }
        });
    }
    return derived;
}

}  // namespace detail

/// The `Promise.withResolvers()` resolver pair. `resolve` adopts nothing:
/// it settles with the value it receives. The cp3 source spells the return
/// value as the `$withResolvers` marker (typed via
/// `Promise.withResolvers<T>()`); codegen emits this struct directly.
///
/// Each resolver is a plain callable holding one state handle — NOT a
/// type-erased `fu2::function`: resolvers are constructed, copied (every
/// call site copies the callable), assigned, and destroyed on hot paths
/// (a ping-pong round constructs and destroys a pair per direction), and
/// the type-erased copy/call/destroy traffic dominated that cost. A
/// `{shared_ptr<PromiseState<T>>}` struct copies with one atomic
/// increment and calls with a direct, inlinable `operator()`; stored into
/// a cp3 function-typed binding it converts to `fu2::function` through
/// the usual callable conversion, exactly as a lambda would.
template <class T>
struct PromiseResolver {
    std::shared_ptr<detail::PromiseState<T>> state;
    void operator()(T value) const {
        detail::settleFulfilled(state, std::move(value));
    }
};

template <class T>
struct PromiseRejecter {
    std::shared_ptr<detail::PromiseState<T>> state;
    void operator()(Ref<::cp3::Error> reason) const {
        if (!detail::isSettled(state)) {
            detail::settleRejected(state, Thrown::makeError(std::move(reason)));
        }
    }
};

template <>
struct PromiseResolver<void> {
    std::shared_ptr<detail::PromiseState<void>> state;
    void operator()() const { detail::settleFulfilled(state); }
};

template <>
struct PromiseRejecter<void> {
    std::shared_ptr<detail::PromiseState<void>> state;
    void operator()(Ref<::cp3::Error> reason) const {
        if (!detail::isSettled(state)) {
            detail::settleRejected(state, Thrown::makeError(std::move(reason)));
        }
    }
};

template <class T>
struct WithResolvers {
    WithResolvers() = default;

    Promise<T> promise = Promise<T>::pending();
    PromiseResolver<T> resolve{promise.sharedState()};
    PromiseRejecter<T> reject{promise.sharedState()};
};

template <>
struct WithResolvers<void> {
    WithResolvers() = default;

    Promise<void> promise = Promise<void>::pending();
    PromiseResolver<void> resolve{promise.sharedState()};
    PromiseRejecter<void> reject{promise.sharedState()};
};

/// `Promise.withResolvers()`.
template <class T>
WithResolvers<T> withResolvers() {
    return WithResolvers<T>{};
}

template <class T, std::enable_if_t<!std::is_void_v<T>, int> = 0>
Promise<T> any(std::vector<Promise<T>> promises) {
    return detail::anyImpl<T>(std::move(promises));
}
inline Promise<void> any(std::vector<Promise<void>> promises) {
    return detail::anyVoidImpl(std::move(promises));
}

}  // namespace cp3::runtime
