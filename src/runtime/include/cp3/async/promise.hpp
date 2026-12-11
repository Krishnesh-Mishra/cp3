// =============================================================================
// cp3/async/promise.hpp - `Promise<T>`, the C++20-coroutine `await` bridge, and the
// async ABI surface. Implementation lives in cp3/async/promise_impl.hpp; the
// combinators live in cp3/async/promise_combinators.hpp. Including THIS header gives
// the whole async surface (both are included at the bottom).
//
// OWNERSHIP: runtime module. This is THE async ABI that codegen targets.
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT
// -----------------------------------------------------------------------------
//   cp3 `Promise<T>`            -> `::cp3::runtime::Promise<T>`
//   cp3 `Promise<void>`         -> `::cp3::runtime::Promise<void>`
//   `async function f(): R`     -> a C++20 coroutine whose promise type is
//                                  `Promise<R>::promise_type`; the body uses
//                                  `co_return` for `R` (or `co_return;` for
//                                  `Promise<void>`).
//   `await expr`                -> `co_await ::cp3::runtime::awaitValue(expr)`
//                                  ALWAYS wrap: `awaitValue` yields the value
//                                  itself for a non-Promise (DECISIONS D41) and
//                                  the awaited value for a Promise.
//   `p.then(f)`                 -> `p.then(f)`
//   `p.catch(f)`                -> `p.catchError(f)`  (`catch` is a C++ keyword)
//   `p.finally(f)`              -> `p.finally(f)`
//   `Promise.resolve(v)`        -> `::cp3::runtime::Promise<T>::resolve(v)`
//   `Promise.reject(v)`         -> `Promise<T>::reject(Thrown::makeError(v))`
//   `Promise.all/race/allSettled/any([...])`
//                               -> `::cp3::runtime::all|race|allSettled|any(vec)`
//                               (`all` and `allSettled` resolve with a cp3
//                               array - `Array<T>` - so the awaited value has
//                               the array surface)
//   `Promise.withResolvers()`   -> `::cp3::runtime::withResolvers<T>()`
//   `sleep(ms)`                 -> `::cp3::runtime::sleep(ms)` (Promise<void>)
//
// A rejection handler (`.catch`, `then`'s second argument) takes a
// `::cp3::runtime::Thrown` and unboxes the cp3-level thrown value itself.
//
// Generated `main()` must finish with `::cp3::runtime::runEventLoop();` so the
// loop drains before the process exits (spec §14 "Program exit"). Top-level
// `await` is supported by wrapping the entry unit's top-level statements in an
// async coroutine and then running the loop.
//
// The include set generated code needs (each header is self-sufficient):
//   cp3/core/runtime.hpp  cp3/core/value.hpp  cp3/core/error.hpp  cp3/async/eventloop.hpp
//   cp3/async/promise.hpp  cp3/parallel/worker.hpp cp3/parallel/parallel.hpp cp3/std/console.hpp
//
// -----------------------------------------------------------------------------
// SEMANTICS
// -----------------------------------------------------------------------------
//   * One loop per thread (cp3/async/eventloop.hpp); continuations are microtasks, so
//     JS ordering holds.
//   * `async` bodies are EAGER: calling one runs it synchronously up to its
//     first real suspension point, exactly like JS (spec §14's "async inlining"
//     note is then purely an optimisation).
//   * Chaining (DECISIONS D42): `then`/`catchError`/`finally` return a NEW
//     promise; a handler returning a Promise is FLATTENED (the derived promise
//     adopts the inner one) - JS semantics.
//   * Rejection reasons are `cp3::runtime::Thrown` (DECISIONS D39: any value can
//     be thrown). `await_resume` throws that `Thrown` as a C++ exception, so a
//     plain cp3 `try`/`catch` around `await` works unchanged, and a rejection
//     that escapes an async body rejects that body's promise.
//   * Unhandled rejection (DECISIONS D43): a rejected promise with no
//     `catchError`/`then(onRej)`/`await` observing it is reported when the loop
//     drains; the process exits with `kUnhandledRejectionExitCode` (nonzero).
// =============================================================================
#pragma once

#include <coroutine>
#include <cstddef>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <new>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "cp3/core/error.hpp"
#include "cp3/async/eventloop.hpp"
#include "cp3/core/runtime.hpp"
#include "cp3/core/value.hpp"

namespace cp3::runtime {

/// The exit code used when an unhandled rejection terminates the process.
/// DECISIONS D43 defers the exact value; this is the single place to change it.
inline constexpr int kUnhandledRejectionExitCode = kFailureExitCode;

template <class T>
class Promise;

template <class T>
struct PromiseAwaiter;

template <class T>
struct ReadyAwaiter;

template <class T>
struct PromiseCoroutine;

// =============================================================================
// detail - shared state, classification traits, declarations of the machinery
// =============================================================================
namespace detail {

/// A value slot that exists for every T except void.
template <class T>
struct ValueSlot {
    T value{};
};
template <>
struct ValueSlot<void> {};

enum class PromiseStatus { Pending, Fulfilled, Rejected };

/// What settlement a continuation observes.
enum class ContinuationKind : unsigned char {
    Fulfilled,
    Rejected,
    Both,
};

/// A FIFO of continuations with inline storage for the first few.
///
/// A promise state usually carries one continuation (a single `await`, or one
/// link of a `then`/`catch`/`finally` chain - each link registers on its own
/// derived promise), so a `std::vector` would allocate a heap block for nearly
/// every promise. Four inline slots cover that case plus fan-out on one pending
/// promise (`await` + `then` + `catch` + `finally` observing the same promise)
/// with no allocation; the fifth and later continuations spill to a vector.
/// The trade-off is 40 bytes per slot in every `PromiseState` (pooled, so idle
/// retention stays capped by the pool), in exchange for no heap block for the
/// three-to-four-observer shapes.
///
/// The two settlement paths share one list, each entry tagged with the kinds it
/// runs for. A single registration can observe both paths (an `await`, or a
/// `Promise.all` slot that copies on fulfilment and rejects on rejection), so
/// the common shapes need one entry instead of the former fulfil/reject pair.
/// Settling walks the list once and runs only the matching entries: FIFO order
/// within each path is unchanged, so the observable microtask order is
/// identical to separate fulfil and reject lists.
class ContinuationList {
public:
    ContinuationList() = default;
    ContinuationList(const ContinuationList&) = delete;
    ContinuationList& operator=(const ContinuationList&) = delete;

    // Moving leaves the source empty (unlike the defaulted move, which would
    // copy `size_` and leave a moved-from list reporting entries it no longer
    // holds). Settling relies on "moved out means empty".
    ContinuationList(ContinuationList&& other) noexcept { takeAll(other); }
    ContinuationList& operator=(ContinuationList&& other) noexcept {
        if (this != &other) {
            clear();
            takeAll(other);
        }
        return *this;
    }

    bool empty() const noexcept { return size_ == 0 && spill_.empty(); }
    std::size_t size() const noexcept { return size_ + spill_.size(); }

    /// True when a rejected settlement would have an observer (DECISIONS D43).
    bool hasRejectedObserver() const noexcept {
        for (std::size_t i = 0; i < size_; ++i) {
            if (inline_[i].kind != ContinuationKind::Fulfilled) {
                return true;
            }
        }
        for (const Continuation& entry : spill_) {
            if (entry.kind != ContinuationKind::Fulfilled) {
                return true;
            }
        }
        return false;
    }

    void push_back(Task fn, ContinuationKind kind) {
        if (size_ < kInline) {
            inline_[size_++] = Continuation{std::move(fn), kind};
            return;
        }
        spill_.push_back(Continuation{std::move(fn), kind});
    }

    /// Post every continuation that observes `fulfilled` to `loop` in FIFO
    /// order, then empty the list. Posting only queues (continuations are
    /// microtasks), so the list is empty before any of them runs - the same
    /// re-entrancy contract the previous "move the vector out first"
    /// implementation gave its callers. Entries for the other settlement never
    /// run; their tasks are released here, as the old per-path vectors did.
    void drainTo(EventLoop& loop, bool fulfilled) {
        for (std::size_t i = 0; i < size_; ++i) {
            drainEntry(loop, inline_[i], fulfilled);
        }
        for (Continuation& entry : spill_) {
            drainEntry(loop, entry, fulfilled);
        }
        size_ = 0;
        spill_.clear();
    }

    void clear() noexcept {
        for (std::size_t i = 0; i < size_; ++i) {
            inline_[i].task = nullptr;
        }
        size_ = 0;
        spill_.clear();
    }

private:
    struct Continuation {
        Task task;
        ContinuationKind kind = ContinuationKind::Fulfilled;
    };

    static constexpr std::size_t kInline = 4;
    Continuation inline_[kInline];
    std::size_t size_ = 0;
    std::vector<Continuation> spill_;

    static void drainEntry(EventLoop& loop, Continuation& entry, bool fulfilled) {
        const bool observes =
            fulfilled ? entry.kind != ContinuationKind::Rejected
                      : entry.kind != ContinuationKind::Fulfilled;
        if (observes) {
            loop.post(std::move(entry.task));
        } else {
            // Dropped: destroy the capture now instead of leaving it in the
            // abandoned inline slot until the state itself is destroyed.
            entry.task = nullptr;
        }
    }

    void takeAll(ContinuationList& other) noexcept {
        for (std::size_t i = 0; i < other.size_; ++i) {
            inline_[i] = std::move(other.inline_[i]);
        }
        size_ = other.size_;
        spill_ = std::move(other.spill_);
        other.size_ = 0;
        other.spill_.clear();
    }
};

/// The shared state behind a `Promise<T>` handle. Reference-counted; the promise
/// handle is just a `shared_ptr` to it. The boxed state outlives the coroutine
/// frame (which is why `final_suspend` may destroy the frame immediately).
template <class T>
struct PromiseState {
    PromiseStatus status = PromiseStatus::Pending;
    ValueSlot<T> slot;                 // valid iff Fulfilled
    Thrown reason;                     // valid iff Rejected
    ContinuationList continuations;    // both settlement paths, tagged

    // True while this (rejected, unobserved) promise is tracked as an
    // unhandled rejection; cleared as soon as a rejection handler observes
    // it. The flag lives in the state itself (no second allocation per
    // tracked rejection): the registry in promise.cpp keeps the whole
    // state alive until the loop drains, so the flag outlives dropped
    // promise handles exactly as the former separate `shared_ptr<bool>` did.
    bool unhandled = false;
};

/// True when `T` is a `Promise<...>` specialization.
template <class T>
struct is_promise : std::false_type {};
template <class T>
struct is_promise<Promise<T>> : std::true_type {};
template <class T>
inline constexpr bool is_promise_v = is_promise<std::remove_cvref_t<T>>::value;

/// The value type a handler's return unwraps to (Promise<U> -> U, else R).
template <class R>
struct unwrap {
    using type = std::remove_cvref_t<R>;
};
template <class U>
struct unwrap<Promise<U>> {
    using type = U;
};
template <class R>
using unwrap_t = typename unwrap<std::remove_cvref_t<R>>::type;

/// Invoke a promise handler with its contextual argument (the fulfilment value
/// for `then`, the rejection reason for a rejection handler). JS always hands
/// the argument over, but a handler may declare fewer parameters and ignore it
/// (`g().then(() => …)`, M2-PLAN bug 7): the nullary form below keeps that
/// compilable without knowing the handler's arity up front. Invocation and
/// `HandlerResult` below must agree, so both go through here.
template <class F, class A>
auto invokeHandler(F& f, const A& arg) {
    if constexpr (std::is_invocable_v<F&, const A&>) {
        return f(arg);
    } else {
        (void)arg;  // the handler ignores the value, exactly like JS
        return f();
    }
}

/// The result type of calling a then-handler for a promise of value type T.
template <class T, class F, bool IsVoid = std::is_void_v<T>>
struct HandlerResult {
    using type = decltype(
        invokeHandler(std::declval<F&>(), std::declval<const T&>()));
};
template <class T, class F>
struct HandlerResult<T, F, true> {
    using type = std::invoke_result_t<F>;
};
template <class T, class F>
using handler_result_t = typename HandlerResult<T, F>::type;

/// Value access that works for void.
template <class T>
struct ValueAccess {
    static const T& get(const PromiseState<T>& state) { return state.slot.value; }
};
template <>
struct ValueAccess<void> {
    static void get(const PromiseState<void>&) {}
};

// --- state transitions (defined in cp3/async/promise_impl.hpp) ------------------
template <class T>
void settleFulfilled(const std::shared_ptr<PromiseState<T>>& state);

template <class T, class V>
void settleFulfilled(const std::shared_ptr<PromiseState<T>>& state, V&& value);

template <class T>
void settleRejected(const std::shared_ptr<PromiseState<T>>& state, Thrown reason);

template <class T>
bool isSettled(const std::shared_ptr<PromiseState<T>>& state) noexcept {
    return state->status != PromiseStatus::Pending;
}
template <class T>
bool isFulfilled(const std::shared_ptr<PromiseState<T>>& state) noexcept {
    return state->status == PromiseStatus::Fulfilled;
}
template <class T>
bool isRejected(const std::shared_ptr<PromiseState<T>>& state) noexcept {
    return state->status == PromiseStatus::Rejected;
}

/// Box the exception currently being handled into a rejection on `state`.
template <class T>
void boxCurrentException(const std::shared_ptr<PromiseState<T>>& state) noexcept;

// --- continuation registration (defined in cp3/async/promise_impl.hpp) ----------
template <class T>
void addContinuation(const std::shared_ptr<PromiseState<T>>& state, Task fn,
                     ContinuationKind kind);
template <class T>
void addFulfilledContinuation(const std::shared_ptr<PromiseState<T>>& state, Task fn) {
    addContinuation(state, std::move(fn), ContinuationKind::Fulfilled);
}
template <class T>
void addRejectedContinuation(const std::shared_ptr<PromiseState<T>>& state, Task fn) {
    addContinuation(state, std::move(fn), ContinuationKind::Rejected);
}
template <class T>
void addSettledContinuation(const std::shared_ptr<PromiseState<T>>& state, Task fn) {
    addContinuation(state, std::move(fn), ContinuationKind::Both);
}

// --- unhandled-rejection tracking (defined in promise.cpp) ----------------
// The registry entry keeps `stateKeepAlive` (a type-erased handle to the
// promise state) so `unhandledFlag` - a pointer to the bool inside that
// state - stays valid even if every promise handle is dropped before the
// loop drains. `clearUnhandled` matches entries by that same pointer.
void trackUnhandled(const std::shared_ptr<void>& stateKeepAlive, bool* unhandledFlag,
                    const Thrown& reason);
void clearUnhandled(bool* unhandledFlag);
void installUnhandledRejectionHook(EventLoop& loop);

/// Track `state` as an unhandled rejection (DECISIONS D43). Called once, at
/// rejection time, when no rejection observer is registered.
template <class T>
void trackUnhandledState(const std::shared_ptr<PromiseState<T>>& state) {
    trackUnhandled(std::shared_ptr<void>(state), &state->unhandled, state->reason);
}

/// Record that `state` has been observed by a rejection handler / `await`, so
/// it must not be reported as an unhandled rejection (DECISIONS D43).
template <class T>
void markObserved(const std::shared_ptr<PromiseState<T>>& state) {
    if (state->unhandled) {
        state->unhandled = false;
        clearUnhandled(&state->unhandled);
    }
}

// --- chaining machinery (defined in cp3/async/promise_impl.hpp) -----------------
template <class T, class F>
auto thenImpl(const Promise<T>& self, F onFulfilled)
    -> Promise<unwrap_t<handler_result_t<T, F>>>;

template <class T, class F, class R>
auto thenImpl(const Promise<T>& self, F onFulfilled, R onRejected)
    -> Promise<unwrap_t<handler_result_t<T, F>>>;

template <class T, class R>
Promise<T> catchImpl(const Promise<T>& self, R onRejected);

template <class T, class F>
Promise<T> finallyImpl(const Promise<T>& self, F onFinally);

/// Resolve `derived` with `value`: flattens a returned Promise, else fulfils.
template <class D, class R>
void resolveWith(Promise<D> derived, R&& value);

template <class D>
void resolveVoid(Promise<D> derived);

template <class D>
void passThrough(const std::shared_ptr<PromiseState<D>>& state, Promise<D> derived);

template <class D>
void rejectWith(Promise<D> derived, const Thrown& reason);

/// Adopt `inner` into `derived` (same value type): forward both settlements.
template <class D>
void adopt(Promise<D> inner, Promise<D> derived);

template <class D>
void rejectFromCurrentException(Promise<D> derived) noexcept;

}  // namespace detail

// =============================================================================
// Promise<T>
// =============================================================================
template <class T>
class Promise {
public:
    using value_type = T;
    using state_type = detail::PromiseState<T>;
    using promise_type = PromiseCoroutine<T>;

    /// A pending promise with no producer. Prefer `resolve()`/`reject()` or a
    /// coroutine; a never-settled promise simply never resolves (the loop waits
    /// for pending *work*, never for promises - spec §14).
    Promise()
        : state_(std::allocate_shared<state_type>(
              ::cp3::runtime::RefPoolAllocator<state_type>{})) {}
    explicit Promise(std::shared_ptr<state_type> state) : state_(std::move(state)) {}

    static Promise pending() { return Promise(); }

    /// `Promise.resolve(v)` (DECISIONS D40). For `Promise<void>`, `resolve()`.
    template <class U = T, std::enable_if_t<!std::is_void_v<U>, int> = 0>
    static Promise resolve(U value) {
        Promise p;
        detail::settleFulfilled(p.state_, std::move(value));
        return p;
    }
    template <class U = T, std::enable_if_t<std::is_void_v<U>, int> = 0>
    static Promise resolve() {
        Promise p;
        detail::settleFulfilled(p.state_);
        return p;
    }

    /// `Promise.reject(reason)` (DECISIONS D40).
    static Promise reject(Thrown reason) {
        Promise p;
        detail::settleRejected(p.state_, std::move(reason));
        return p;
    }

    bool settled() const noexcept { return detail::isSettled(state_); }
    bool fulfilled() const noexcept { return detail::isFulfilled(state_); }
    bool rejected() const noexcept { return detail::isRejected(state_); }

    /// The rejection reason. Precondition: `rejected()`.
    const Thrown& reason() const { return state_->reason; }

    /// The fulfilment value. Precondition: `fulfilled()` and `!is_void_v<T>`.
    template <class U = T>
    const U& value() const {
        return detail::ValueAccess<U>::get(*state_);
    }

    /// Settle an existing promise (worker, chaining, codegen helpers).
    template <class U = T, std::enable_if_t<!std::is_void_v<U>, int> = 0>
    void fulfill(U value) {
        detail::settleFulfilled(state_, std::move(value));
    }
    template <class U = T, std::enable_if_t<std::is_void_v<U>, int> = 0>
    void fulfill() {
        detail::settleFulfilled(state_);
    }
    void rejectWith(Thrown reason) { detail::settleRejected(state_, std::move(reason)); }

    /// The shared state (used by the runtime's own machinery; internal).
    const std::shared_ptr<state_type>& sharedState() const noexcept { return state_; }

    // --- chaining (DECISIONS D42); defined in cp3/async/promise_impl.hpp ----------
    template <class F>
    auto then(F onFulfilled) const
        -> Promise<detail::unwrap_t<detail::handler_result_t<T, F>>>;

    template <class F, class R>
    auto then(F onFulfilled, R onRejected) const
        -> Promise<detail::unwrap_t<detail::handler_result_t<T, F>>>;

    /// cp3 `.catch(f)` - spelled `catchError` (`catch` is a C++ keyword).
    template <class R>
    Promise<T> catchError(R onRejected) const;

    template <class F>
    Promise<T> finally(F onFinally) const;

    /// The await bridge. Codegen always goes through `awaitValue` instead.
    PromiseAwaiter<T> operator co_await() const { return PromiseAwaiter<T>{*this}; }

private:
    std::shared_ptr<state_type> state_;
};

namespace detail {

/// Thread-local exact-size free list for coroutine-frame storage.
///
/// The frame type is compiler-generated, so its size varies between async
/// functions that share a `PromiseCoroutine<T>` (parameters and spilled
/// locals differ). The size requested from `operator new` is therefore the
/// cache key: a freed block is only reused for a request of exactly the
/// same size, never rounded into a size class that could alias a larger
/// frame. A small header in front of the returned block records that size,
/// so both the sized and unsized `operator delete` forms can return the
/// block to the right bucket; the header size is rounded up to the default
/// new alignment so the returned pointer keeps the alignment `::operator
/// new` would have given it.
///
/// At most `kMaxCachedBlocks` blocks (across at most `kMaxBuckets` distinct
/// sizes) are kept per thread and per `FrameOwner` instantiation; anything
/// beyond that goes straight back to the global operator delete. A block
/// is only ever pushed by the thread that frees a frame and only ever
/// popped by that same thread, so no locking or atomics are needed and a
/// frame that migrates (worker -> main) simply misses the cache on the
/// freeing thread's list and may be malloc'd afresh on the next allocation
/// elsewhere. Cached blocks are returned to the global allocator by the
/// thread-local cache's destructor when the thread exits; frames still
/// suspended at that point are never pooled, which is harmless.
template <class FrameOwner>
struct CoroutineFramePool {
private:
    struct Header {
        std::size_t frameSize;
        Header* next;  // valid only while the block is in the free list
    };

    static constexpr std::size_t kDefaultAlignment =
        __STDCPP_DEFAULT_NEW_ALIGNMENT__;
    static constexpr std::size_t kHeaderBytes =
        ((sizeof(Header) + kDefaultAlignment - 1) / kDefaultAlignment) *
        kDefaultAlignment;
    static constexpr std::size_t kMaxBuckets = 16;
    static constexpr std::size_t kMaxCachedBlocks = 64;
    static_assert(kHeaderBytes >= sizeof(Header));

    struct Bucket {
        std::size_t frameSize = 0;
        Header* head = nullptr;
    };

    struct Cache {
        Bucket buckets[kMaxBuckets]{};
        std::size_t bucketCount = 0;
        std::size_t total = 0;

        ~Cache() noexcept {
            for (std::size_t i = 0; i < bucketCount; ++i) {
                Header* header = buckets[i].head;
                while (header != nullptr) {
                    Header* next = header->next;
                    ::operator delete(static_cast<void*>(header));
                    header = next;
                }
            }
        }
    };

    static Cache& cache() {
        thread_local Cache value;
        return value;
    }

    static Bucket* findBucket(Cache& pool, std::size_t size) noexcept {
        for (std::size_t i = 0; i < pool.bucketCount; ++i) {
            if (pool.buckets[i].frameSize == size) {
                return &pool.buckets[i];
            }
        }
        return nullptr;
    }

    static void* userPointer(Header* header) noexcept {
        return static_cast<void*>(
            reinterpret_cast<char*>(header) + kHeaderBytes);
    }

    static Header* headerFor(void* ptr) noexcept {
        return reinterpret_cast<Header*>(static_cast<char*>(ptr) -
                                         kHeaderBytes);
    }

    static void cacheBlock(Header* header) noexcept {
        Cache& pool = cache();
        if (pool.total >= kMaxCachedBlocks) {
            ::operator delete(static_cast<void*>(header));
            return;
        }
        Bucket* bucket = findBucket(pool, header->frameSize);
        if (bucket == nullptr) {
            if (pool.bucketCount >= kMaxBuckets) {
                ::operator delete(static_cast<void*>(header));
                return;
            }
            bucket = &pool.buckets[pool.bucketCount++];
            bucket->frameSize = header->frameSize;
        }
        header->next = bucket->head;
        bucket->head = header;
        ++pool.total;
    }

public:
    // `FrameOwner` is an identity tag only: it gives each
    // `PromiseCoroutine<T>`/`<void>` instantiation its own thread-local
    // cache (the function-local `thread_local` in `cache()` below is
    // per-instantiation), so pools for distinct promise types never share
    // blocks even when their frame sizes happen to coincide.
    using frame_owner = FrameOwner;

    static void* allocate(std::size_t size) {
        if (size > std::numeric_limits<std::size_t>::max() - kHeaderBytes) {
            throw std::bad_alloc();
        }
        Cache& pool = cache();
        if (Bucket* bucket = findBucket(pool, size);
            bucket != nullptr && bucket->head != nullptr) {
            Header* header = bucket->head;
            bucket->head = header->next;
            header->next = nullptr;
            --pool.total;
            return userPointer(header);
        }
        void* base = ::operator new(size + kHeaderBytes);
        Header* header = new (base) Header{size, nullptr};
        return userPointer(header);
    }

    static void* allocate(std::size_t size, std::align_val_t alignment) {
        // Over-aligned frames bypass the pool (no header): they are handed
        // straight to/from the global aligned allocation functions, which
        // the matching aligned `operator delete` overloads below mirror.
        if (static_cast<std::size_t>(alignment) > kDefaultAlignment) {
            return ::operator new(size, alignment);
        }
        return allocate(size);
    }

    static void deallocate(void* ptr) noexcept {
        if (ptr != nullptr) {
            cacheBlock(headerFor(ptr));
        }
    }

    static void deallocate(void* ptr, std::size_t /*frameSize*/) noexcept {
        // The header is authoritative (it is the size originally
        // requested); the sized-delete argument, when the compiler
        // supplies it, is the same value.
        deallocate(ptr);
    }

    static void deallocate(void* ptr, std::align_val_t alignment) noexcept {
        if (ptr == nullptr) {
            return;
        }
        if (static_cast<std::size_t>(alignment) > kDefaultAlignment) {
            ::operator delete(ptr, alignment);
            return;
        }
        deallocate(ptr);
    }

    static void deallocate(void* ptr, std::size_t frameSize,
                           std::align_val_t alignment) noexcept {
        if (ptr == nullptr) {
            return;
        }
        if (static_cast<std::size_t>(alignment) > kDefaultAlignment) {
            // The size is only a deallocation hint; the unsized aligned
            // form is used so this does not depend on sized deallocation
            // being enabled in the TU.
            (void)frameSize;
            ::operator delete(ptr, alignment);
            return;
        }
        deallocate(ptr);
    }
};

}  // namespace detail

// =============================================================================
// Coroutine support (the `promise_type` of an `async function`)
// =============================================================================
template <class T>
struct PromiseCoroutine {
    std::shared_ptr<detail::PromiseState<T>> state =
        std::allocate_shared<detail::PromiseState<T>>(
            ::cp3::runtime::RefPoolAllocator<detail::PromiseState<T>>{});

    // Coroutine-frame storage, pooled thread-locally (exact-size reuse;
    // see `detail::CoroutineFramePool`). The compiler-generated frame is
    // allocated through these overloads and freed through the matching
    // `operator delete` overloads, whichever form it selects.
    static void* operator new(std::size_t size) {
        return detail::CoroutineFramePool<PromiseCoroutine<T>>::allocate(size);
    }
    static void* operator new(std::size_t size, std::align_val_t alignment) {
        return detail::CoroutineFramePool<PromiseCoroutine<T>>::allocate(size,
                                                                         alignment);
    }
    static void operator delete(void* ptr) noexcept {
        detail::CoroutineFramePool<PromiseCoroutine<T>>::deallocate(ptr);
    }
    static void operator delete(void* ptr, std::size_t size) noexcept {
        detail::CoroutineFramePool<PromiseCoroutine<T>>::deallocate(ptr, size);
    }
    static void operator delete(void* ptr, std::align_val_t alignment) noexcept {
        detail::CoroutineFramePool<PromiseCoroutine<T>>::deallocate(ptr, alignment);
    }
    static void operator delete(void* ptr, std::size_t size,
                                std::align_val_t alignment) noexcept {
        detail::CoroutineFramePool<PromiseCoroutine<T>>::deallocate(ptr, size,
                                                                    alignment);
    }

    Promise<T> get_return_object() noexcept;
    std::suspend_never initial_suspend() noexcept { return {}; }  // eager, like JS
    std::suspend_never final_suspend() noexcept { return {}; }    // state outlives frame
    void return_value(T value) { detail::settleFulfilled(state, std::move(value)); }
    void unhandled_exception() noexcept { detail::boxCurrentException(state); }
};

template <>
struct PromiseCoroutine<void> {
    std::shared_ptr<detail::PromiseState<void>> state =
        std::allocate_shared<detail::PromiseState<void>>(
            ::cp3::runtime::RefPoolAllocator<detail::PromiseState<void>>{});

    // See `PromiseCoroutine<T>` above: pooled coroutine-frame storage.
    static void* operator new(std::size_t size) {
        return detail::CoroutineFramePool<PromiseCoroutine<void>>::allocate(
            size);
    }
    static void* operator new(std::size_t size, std::align_val_t alignment) {
        return detail::CoroutineFramePool<PromiseCoroutine<void>>::allocate(
            size, alignment);
    }
    static void operator delete(void* ptr) noexcept {
        detail::CoroutineFramePool<PromiseCoroutine<void>>::deallocate(ptr);
    }
    static void operator delete(void* ptr, std::size_t size) noexcept {
        detail::CoroutineFramePool<PromiseCoroutine<void>>::deallocate(ptr,
                                                                       size);
    }
    static void operator delete(void* ptr, std::align_val_t alignment) noexcept {
        detail::CoroutineFramePool<PromiseCoroutine<void>>::deallocate(ptr,
                                                                       alignment);
    }
    static void operator delete(void* ptr, std::size_t size,
                                std::align_val_t alignment) noexcept {
        detail::CoroutineFramePool<PromiseCoroutine<void>>::deallocate(
            ptr, size, alignment);
    }

    Promise<void> get_return_object() noexcept;
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void return_void() { detail::settleFulfilled(state); }
    void unhandled_exception() noexcept { detail::boxCurrentException(state); }
};

// =============================================================================
// `sleep(ms)` - core builtin, `Promise<void>` (STDLIB docs §03)
// =============================================================================
Promise<void> sleep(double milliseconds);

}  // namespace cp3::runtime

// The machinery (state transitions, chaining) and the combinators. Included
// here so `#include "cp3/async/promise.hpp"` is the single codegen entry point.
#include "cp3/async/promise_impl.hpp"
#include "cp3/async/promise_combinators.hpp"
#include "cp3/async/awaiters.hpp"
