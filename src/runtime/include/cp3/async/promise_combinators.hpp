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

/// One allocation per `Promise.all` call: the input states, the result slots,
/// the countdown and the derived promise live together, so the per-element
/// continuation captures only this state and its index (which fits inline in
/// the continuation task's small buffer) instead of the element's own state
/// as well. The finished vector moves into the derived promise instead of
/// being copied.
template <class T>
struct AllState {
    // The input handles, moved in (not copied) so the combinator does not pay
    // a refcount pair per element. They keep the element states alive.
    std::vector<Promise<T>> elements;
    std::vector<T> results;
    std::size_t remaining = 0;
    // The derived promise resolves with a cp3 array, so the awaited value has
    // the array surface (`.length`, `[i]`, `.join(",")`).
    Promise<Array<T>> derived;

    AllState(Promise<Array<T>> promise, std::vector<Promise<T>> inputs)
        : elements(std::move(inputs)), results(elements.size()),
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
    auto all = std::make_shared<AllState<T>>(derived, std::move(promises));
    for (std::size_t i = 0; i < count; ++i) {
        // One continuation per element observes both settlements: fulfilment
        // copies the value into input order, rejection settles the derived
        // promise with the first reason (later ones are no-ops). The element
        // state is kept alive by `all->elements`, so the continuation captures
        // only this state and its index.
        const std::shared_ptr<PromiseState<T>> element = all->elements[i].sharedState();
        addSettledContinuation<T>(element, [all, i]() {
            const std::shared_ptr<PromiseState<T>>& st = all->elements[i].sharedState();
            if (st->status == PromiseStatus::Rejected) {
                if (!all->derived.settled()) {
                    all->derived.rejectWith(st->reason);
                }
                return;
            }
            all->results[i] = st->slot.value;
            if (--all->remaining == 0) {
                std::vector<T> results = std::move(all->results);
                all->derived.fulfill(makeArray<T>(std::move(results)));
            }
        });
    }
    return derived;
}

inline Promise<void> allVoidImpl(const std::vector<Promise<void>>& promises) {
    Promise<void> derived = Promise<void>::pending();
    const std::size_t count = promises.size();
    if (count == 0) {
        derived.fulfill();
        return derived;
    }
    auto remaining = std::make_shared<std::size_t>(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::shared_ptr<PromiseState<void>> st = promises[i].sharedState();
        // One continuation observes both settlements (as in `allImpl`):
        // rejection settles the derived promise with the first reason,
        // fulfilment counts down. The rejected path does not decrement,
        // exactly as the former separate pair behaved.
        addSettledContinuation<void>(st, [st, remaining, derived]() mutable {
            if (st->status == PromiseStatus::Rejected) {
                if (!derived.settled()) {
                    derived.rejectWith(st->reason);
                }
                return;
            }
            if (--*remaining == 0) {
                derived.fulfill();
            }
        });
    }
    return derived;
}

template <class T, std::enable_if_t<!std::is_void_v<T>, int> = 0>
Promise<T> raceImpl(const std::vector<Promise<T>>& promises) {
    Promise<T> derived = Promise<T>::pending();
    for (const Promise<T>& p : promises) {
        const std::shared_ptr<PromiseState<T>> st = p.sharedState();
        // One continuation observes both settlements; first settlement wins.
        addSettledContinuation<T>(st, [st, derived]() mutable {
            if (derived.settled()) {
                return;
            }
            if (st->status == PromiseStatus::Rejected) {
                derived.rejectWith(st->reason);
            } else {
                derived.fulfill(st->slot.value);
            }
        });
    }
    return derived;
}

inline Promise<void> raceVoidImpl(const std::vector<Promise<void>>& promises) {
    Promise<void> derived = Promise<void>::pending();
    for (const Promise<void>& p : promises) {
        const std::shared_ptr<PromiseState<void>> st = p.sharedState();
        // One continuation observes both settlements; first settlement wins.
        addSettledContinuation<void>(st, [st, derived]() mutable {
            if (derived.settled()) {
                return;
            }
            if (st->status == PromiseStatus::Rejected) {
                derived.rejectWith(st->reason);
            } else {
                derived.fulfill();
            }
        });
    }
    return derived;
}

template <class T, std::enable_if_t<!std::is_void_v<T>, int> = 0>
Promise<Array<Settled<T>>> allSettledImpl(const std::vector<Promise<T>>& promises) {
    Promise<Array<Settled<T>>> derived =
        Promise<Array<Settled<T>>>::pending();
    const std::size_t count = promises.size();
    if (count == 0) {
        derived.fulfill(makeArray<Settled<T>>(std::vector<Settled<T>>{}));
        return derived;
    }
    auto results = std::make_shared<std::vector<Settled<T>>>(count);
    auto remaining = std::make_shared<std::size_t>(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::shared_ptr<PromiseState<T>> st = promises[i].sharedState();
        // One continuation observes both settlements and records the outcome
        // in input order, exactly as the former fulfil/reject pair did.
        addSettledContinuation<T>(st, [st, results, remaining, derived, i]() mutable {
            if (st->status == PromiseStatus::Rejected) {
                (*results)[i] = Settled<T>::rejected(st->reason);
            } else {
                (*results)[i] = Settled<T>::fulfilled(st->slot.value);
            }
            if (--*remaining == 0) {
                derived.fulfill(makeArray<Settled<T>>(std::move(*results)));
            }
        });
    }
    return derived;
}

inline Promise<Array<Settled<void>>> allSettledVoidImpl(
    const std::vector<Promise<void>>& promises) {
    Promise<Array<Settled<void>>> derived =
        Promise<Array<Settled<void>>>::pending();
    const std::size_t count = promises.size();
    if (count == 0) {
        derived.fulfill(makeArray<Settled<void>>(std::vector<Settled<void>>{}));
        return derived;
    }
    auto results = std::make_shared<std::vector<Settled<void>>>(count);
    auto remaining = std::make_shared<std::size_t>(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::shared_ptr<PromiseState<void>> st = promises[i].sharedState();
        // One continuation observes both settlements (see allSettledImpl).
        addSettledContinuation<void>(st, [st, results, remaining, derived, i]() mutable {
            if (st->status == PromiseStatus::Rejected) {
                (*results)[i] = Settled<void>::rejected(st->reason);
            } else {
                (*results)[i] = Settled<void>::fulfilled();
            }
            if (--*remaining == 0) {
                derived.fulfill(makeArray<Settled<void>>(std::move(*results)));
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
inline Promise<void> all(const std::vector<Promise<void>>& promises) {
    return detail::allVoidImpl(promises);
}

/// `Promise.race([...])`.
template <class T, std::enable_if_t<!std::is_void_v<T>, int> = 0>
Promise<T> race(const std::vector<Promise<T>>& promises) {
    return detail::raceImpl<T>(promises);
}
inline Promise<void> race(const std::vector<Promise<void>>& promises) {
    return detail::raceVoidImpl(promises);
}

/// `Promise.allSettled([...])`. The result is a cp3 array of settled records.
template <class T, std::enable_if_t<!std::is_void_v<T>, int> = 0>
Promise<Array<Settled<T>>> allSettled(const std::vector<Promise<T>>& promises) {
    return detail::allSettledImpl<T>(promises);
}
inline Promise<Array<Settled<void>>> allSettled(
    const std::vector<Promise<void>>& promises) {
    return detail::allSettledVoidImpl(promises);
}

/// `Promise.any([...])`.
///   * resolves as soon as any input fulfils, with that value;
///   * rejects with an `AggregateError` (message "All promises were rejected")
///     when every input rejected; an empty input rejects the same way.
namespace detail {

template <class T>
struct AnyState {
    std::vector<Promise<T>> elements;
    std::vector<Thrown> reasons;
    std::size_t remaining = 0;
    Promise<T> derived;

    AnyState(Promise<T> promise, std::vector<Promise<T>> inputs)
        : elements(std::move(inputs)), reasons(elements.size()),
          remaining(elements.size()), derived(std::move(promise)) {}
};

template <class T, std::enable_if_t<!std::is_void_v<T>, int> = 0>
Promise<T> anyImpl(std::vector<Promise<T>> promises) {
    Promise<T> derived = Promise<T>::pending();
    const std::size_t count = promises.size();
    if (count == 0) {
        derived.rejectWith(Thrown::makeError(std::make_shared<AggregateError>()));
        return derived;
    }
    auto all = std::make_shared<AnyState<T>>(derived, std::move(promises));
    for (std::size_t i = 0; i < count; ++i) {
        const std::shared_ptr<PromiseState<T>> element = all->elements[i].sharedState();
        // One continuation observes both settlements: fulfilment resolves
        // the derived promise, rejection counts down toward the aggregate.
        addSettledContinuation<T>(element, [all, i]() {
            if (all->elements[i].sharedState()->status == PromiseStatus::Rejected) {
                all->reasons[i] = all->elements[i].sharedState()->reason;
                if (--all->remaining == 0) {
                    std::vector<Ref<Error>> errors;
                    errors.reserve(all->reasons.size());
                    for (const Thrown& reason : all->reasons) {
                        if (const Ref<Error>* boxed =
                                reason.get<Ref<Error>>()) {
                            errors.push_back(*boxed);
                        } else {
                            errors.push_back(
                                std::make_shared<Error>(reason.toString()));
                        }
                    }
                    auto aggregate = std::make_shared<AggregateError>(
                        makeArray<Ref<Error>>(std::move(errors)),
                        std::string("All promises were rejected"));
                    if (!all->derived.settled()) {
                        all->derived.rejectWith(
                            Thrown::makeError(std::move(aggregate)));
                    }
                }
                return;
            }
            if (!all->derived.settled()) {
                all->derived.fulfill(all->elements[i].sharedState()->slot.value);
            }
        });
    }
    return derived;
}

inline Promise<void> anyVoidImpl(const std::vector<Promise<void>>& promises) {
    Promise<void> derived = Promise<void>::pending();
    const std::size_t count = promises.size();
    if (count == 0) {
        derived.rejectWith(Thrown::makeError(std::make_shared<AggregateError>()));
        return derived;
    }
    // The countdown lives as long as the continuations need it (mirrors
    // allSettledVoidImpl); each continuation keeps its element state alive
    // itself, so the input handles need no second owning copy here.
    auto remaining = std::make_shared<std::size_t>(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::shared_ptr<PromiseState<void>> element =
            promises[i].sharedState();
        addSettledContinuation<void>(element, [element, derived, remaining]() mutable {
            if (element->status == PromiseStatus::Rejected) {
                if (--*remaining == 0 && !derived.settled()) {
                    derived.rejectWith(
                        Thrown::makeError(std::make_shared<AggregateError>()));
                }
            } else if (!derived.settled()) {
                derived.fulfill();
            }
        });
    }
    return derived;
}

}  // namespace detail

/// `Promise.withResolvers()` — the resolver pair exposed alongside the promise.
/// `resolve` adopts nothing: it settles with the value it receives. The cp3
/// source spells the return value as the `$withResolvers` marker (typed via
/// `Promise.withResolvers<T>()`); codegen emits this struct directly. Each
/// copyable resolver holds one state handle that fits in Function2's buffer.
template <class T>
struct WithResolvers {
    WithResolvers() = default;

    Promise<T> promise = Promise<T>::pending();
    fu2::function<void(T) const> resolve = [state = promise.sharedState()](T value) {
        detail::settleFulfilled(state, std::move(value));
    };
    fu2::function<void(Ref<::cp3::Error>) const> reject =
        [state = promise.sharedState()](Ref<::cp3::Error> reason) {
            if (!detail::isSettled(state)) {
                detail::settleRejected(state, Thrown::makeError(std::move(reason)));
            }
        };
};

template <>
struct WithResolvers<void> {
    WithResolvers() = default;

    Promise<void> promise = Promise<void>::pending();
    fu2::function<void() const> resolve = [state = promise.sharedState()] {
        detail::settleFulfilled(state);
    };
    fu2::function<void(Ref<::cp3::Error>) const> reject =
        [state = promise.sharedState()](Ref<::cp3::Error> reason) {
            if (!detail::isSettled(state)) {
                detail::settleRejected(state, Thrown::makeError(std::move(reason)));
            }
        };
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
inline Promise<void> any(const std::vector<Promise<void>>& promises) {
    return detail::anyVoidImpl(promises);
}

}  // namespace cp3::runtime
