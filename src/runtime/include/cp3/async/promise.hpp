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
#include <cstdint>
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

/// Storage of a `Promise<T>` handle (inline synchronously-settled results).
///
/// `Shared` (the default) is the pre-existing shape: the handle is a
/// `shared_ptr` to a heap `PromiseState`, so copies alias one cell and settle
/// together. It covers pending promises (default/`pending()`/`withResolvers`/
/// coroutine returns), rejected promises (always - see below), and fulfilled
/// promises of ineligible `T`.
///
/// `InlineFulfilled` carries the fulfilment value directly in the handle and
/// allocates no state. Copies are independent snapshots (the eligible `T` is
/// copied); because settled values are immutable this is unobservable except
/// through the identity of `T` itself, which a copy preserves at the pointee
/// level for handle types. Inline promises are never rejected, so their
/// fulfilment needs no state cell and the unhandled-rejection registry
/// (promise.cpp) is untouched: that registry keys entries by the address of
/// the `unhandled` flag inside a heap state kept alive by a type-erased
/// copy of its `shared_ptr`, and clearing an entry matches on that same
/// address. An inline rejection would have no stable heap flag, and
/// independent inline copies could not share the "observed" clearing, so
/// `reject`/`rejectWith` stay shared-only in v1.
///
/// Eligibility is deliberately narrow so the common heap-copying value types
/// pay nothing in layout or copies: `T` must be `void` (an empty slot) or fit
/// in 16 bytes with nothrow copy/move construction and nothrow copy
/// assignment (promotion copies the value into fresh state and must not
/// throw, where the old `sharedState()` was `noexcept`).
/// Ineligible types get an empty slot: their handle grows only by the
/// storage tag, and copies stay `shared_ptr` copies (no deep `T` copy).
template <class T, bool IsVoid = std::is_void_v<T>>
struct InlineEligibility;
template <class T>
struct InlineEligibility<T, true> {
    static constexpr bool value = true;
};
template <class T>
struct InlineEligibility<T, false> {
    static constexpr bool value =
        sizeof(T) <= 16 && std::is_nothrow_copy_constructible_v<T> &&
        std::is_nothrow_copy_assignable_v<T> &&
        std::is_nothrow_move_constructible_v<T>;
};
template <class T>
inline constexpr bool promise_inline_eligible_v = InlineEligibility<T>::value;

/// The inline value slot: present only for eligible non-void `T`.
template <class T, bool Eligible>
struct InlineValueSlot;
template <class T>
struct InlineValueSlot<T, true> {
    T value{};
};
template <class T>
struct InlineValueSlot<T, false> {};
template <>
struct InlineValueSlot<void, true> {};
template <>
struct InlineValueSlot<void, false> {};

enum class PromiseStorage : unsigned char { Shared, InlineFulfilled };

/// Tag for the private `Promise` constructors that build an inline-fulfilled
/// handle directly (used by `resolve` only).
struct InlineFulfilledTag {};

/// What settlement a continuation observes.
enum class ContinuationKind : unsigned char {
    Fulfilled,
    Rejected,
    Both,
};

/// A FIFO of continuations with inline storage for the first continuation.
///
/// A promise state usually carries exactly one continuation (a single
/// `await`, or one link of a `then`/`catch`/`finally` chain - each link
/// registers on its own derived promise), so a `std::vector` would allocate
/// a heap block for nearly every promise. One inline slot covers that common
/// case with no allocation; the second and later continuations spill to a
/// manually managed raw array (see the member notes below - a vector's
/// 24 bytes shrank to an 8-byte pointer plus packed length/capacity). The
/// trade-off is 40 bytes per slot (a 32-byte `Task` plus the
/// kind tag) in every `PromiseState`, and that cost is real for
/// simultaneously live states - a long pending chain holds one state per
/// link, each paying for its slot - and pool reuse of *freed* blocks does
/// not cap it (an earlier version of this comment claimed pooled retention
/// capped the cost; pooling only reuses blocks after a state dies, it never
/// shrinks a live chain). The slot count was cut from two to one on exactly
/// that basis: the second slot only bought spill-free two-continuation
/// fan-out (`then` + `catch` observing the same promise), while every state
/// paid 40 bytes for it unconditionally (144B -> 104B in the measured
/// `PromiseState` layout). Fan-outs with two or more continuations now pay
/// one spill-vector allocation instead - correct, just slower on that rarer
/// path - rather than every state carrying an unused slot. Four slots were
/// rejected for the same reason, magnified.
///
/// Measured-history note: widening `Task`'s inline storage from 24 to 40
/// bytes so promise steps (two `shared_ptr`s + handler) could inline inside
/// the slot was measured ~2.7x slower on promise chains (see
/// `eventloop.hpp`): inline moves/destroys go through indirect Ops calls on
/// every `Task` move, while heap closures steal by plain pointer memcpy.
/// Do not widen the slot (or `Task`) to chase inline steps; shrink the slot
/// count instead.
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

    // `clear()` destroys live entries but retains the spill allocation
    // (as `std::vector::clear()` retained its buffer); the buffer itself
    // is freed here - and on `takeAll` replacement - at list death.
    ~ContinuationList() {
        clear();
        delete[] spill_;
        spill_ = nullptr;
        spillCap_ = 0;
    }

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

    bool empty() const noexcept { return size_ == 0; }
    std::size_t size() const noexcept { return size_; }

    /// True when a rejected settlement would have an observer (DECISIONS D43).
    bool hasRejectedObserver() const noexcept {
        const std::size_t inlineCount = size_ < kInline ? size_ : kInline;
        for (std::size_t i = 0; i < inlineCount; ++i) {
            if (inline_[i].kind != ContinuationKind::Fulfilled) {
                return true;
            }
        }
        const std::size_t spillCount = spillSize();
        for (std::size_t i = 0; i < spillCount; ++i) {
            if (spill_[i].kind != ContinuationKind::Fulfilled) {
                return true;
            }
        }
        return false;
    }

    void push_back(Task fn, ContinuationKind kind) {
        if (size_ < kInline) {
            inline_[size_] = Continuation{std::move(fn), kind};
            ++size_;
            return;
        }
        // `size_` is the total live count (inline + spill), capped at
        // 2^32-1 continuations on one promise - far beyond any allocation
        // that could succeed first; fail as `bad_alloc`, as a vector
        // growth failure would, before mutating anything.
        if (size_ == std::numeric_limits<std::uint32_t>::max()) {
            throw std::bad_alloc();
        }
        const std::size_t spillIndex = size_ - kInline;
        if (spillIndex >= spillCap_) {
            growSpill();
        }
        spill_[spillIndex] = Continuation{std::move(fn), kind};
        ++size_;
    }

    /// Post every continuation that observes `fulfilled` to `loop` in FIFO
    /// order, then empty the list. Posting only queues (continuations are
    /// microtasks), so the list is empty before any of them runs - the same
    /// re-entrancy contract the previous "move the vector out first"
    /// implementation gave its callers. Entries for the other settlement never
    /// run; their tasks are released here, as the old per-path vectors did.
    void drainTo(EventLoop& loop, bool fulfilled) {
        // Snapshot the spill pointer/count: destroying a dropped entry's
        // task runs user destructors, which must not invalidate the walk.
        const std::size_t inlineCount = size_ < kInline ? size_ : kInline;
        for (std::size_t i = 0; i < inlineCount; ++i) {
            drainEntry(loop, inline_[i], fulfilled);
        }
        const std::size_t spillCount = spillSize();
        Continuation* spill = spill_;
        for (std::size_t i = 0; i < spillCount; ++i) {
            drainEntry(loop, spill[i], fulfilled);
        }
        size_ = 0;
    }

    void clear() noexcept {
        if (size_ == 0) {
            return;
        }
        const std::size_t inlineCount = size_ < kInline ? size_ : kInline;
        for (std::size_t i = 0; i < inlineCount; ++i) {
            inline_[i].task = nullptr;
        }
        const std::size_t spillCount = spillSize();
        Continuation* spill = spill_;
        for (std::size_t i = 0; i < spillCount; ++i) {
            spill[i].task = nullptr;
        }
        size_ = 0;
    }

private:
    struct Continuation {
        Task task;
        ContinuationKind kind = ContinuationKind::Fulfilled;
    };

    static constexpr std::size_t kInline = 1;
    Continuation inline_[kInline];
    // Raw spill storage, replacing a `std::vector<Continuation>` (24
    // bytes): an 8-byte pointer plus manual length/capacity. The length
    // is not stored separately - `size_` is the TOTAL live count, so the
    // spill length is `size_ - kInline` - and `size_`/`spillCap_` pack
    // into one word of two `uint32_t`s. The list is therefore
    // 40 + 8 + 4 + 4 = 56 bytes against the vector form's 72, saving
    // 16 bytes in every `PromiseState`. The array is allocated with
    // `new Continuation[cap]` (every slot a live, empty `Continuation`),
    // retained across `clear()`/`drainTo()` exactly as a cleared
    // vector's buffer was, and freed by the destructor/`takeAll`.
    Continuation* spill_ = nullptr;
    std::uint32_t size_ = 0;      // total live entries (inline + spill)
    std::uint32_t spillCap_ = 0;  // allocated spill slots

    std::size_t spillSize() const noexcept {
        return size_ > kInline ? static_cast<std::size_t>(size_ - kInline) : 0;
    }

    // Grow the spill array to hold one more entry. Allocation happens
    // before any mutation (and existing entries move by noexcept
    // `Task` steal), so a `bad_alloc` leaves the list unchanged and the
    // caller's by-value task is destroyed by unwinding, as before.
    void growSpill() {
        std::size_t newCap =
            spillCap_ == 0 ? 2 : static_cast<std::size_t>(spillCap_) * 2;
        const std::size_t needed = spillSize() + 1;
        while (newCap < needed) {
            newCap *= 2;
        }
        if (newCap > std::numeric_limits<std::uint32_t>::max()) {
            throw std::bad_alloc();
        }
        Continuation* fresh = new Continuation[newCap];
        const std::size_t oldCount = spillSize();
        for (std::size_t i = 0; i < oldCount; ++i) {
            fresh[i] = std::move(spill_[i]);
        }
        delete[] spill_;
        spill_ = fresh;
        spillCap_ = static_cast<std::uint32_t>(newCap);
    }

    static void drainEntry(EventLoop& loop, Continuation& entry, bool fulfilled) {
        const bool observes =
            fulfilled ? entry.kind != ContinuationKind::Rejected
                      : entry.kind != ContinuationKind::Fulfilled;
        if (observes) {
            // Assign straight into the reserved ring slot: one Task move
            // instead of parameter-then-slot (see EventLoop::postAtTail).
            loop.postAtTail() = std::move(entry.task);
        } else {
            // Dropped: destroy the capture now instead of leaving it in the
            // abandoned inline slot until the state itself is destroyed.
            entry.task = nullptr;
        }
    }

    void takeAll(ContinuationList& other) noexcept {
        // Precondition (both callers): this list is empty - freshly
        // constructed, or `clear()`ed by move-assignment. Its retained
        // spill buffer, if any, is freed before adopting `other`'s.
        const std::size_t inlineCount =
            other.size_ < kInline ? static_cast<std::size_t>(other.size_)
                                  : kInline;
        for (std::size_t i = 0; i < inlineCount; ++i) {
            inline_[i] = std::move(other.inline_[i]);
        }
        delete[] spill_;
        spill_ = other.spill_;
        spillCap_ = other.spillCap_;
        size_ = other.size_;
        other.size_ = 0;
        other.spill_ = nullptr;
        other.spillCap_ = 0;
    }
};

/// The shared state behind a `Promise<T>` handle. Reference-counted; the promise
/// handle is just a `shared_ptr` to it. The boxed state outlives the coroutine
/// frame (which is why `final_suspend` may destroy the frame immediately).
template <class T>
struct PromiseState {
    // Member order is the size layout: `unhandled` sits beside `status` so
    // the two small fields pack into the first word's tail padding instead
    // of stranding a byte (plus its trailing padding) after the large
    // members. No aggregate initialisation of this struct exists, so the
    // reorder is invisible except through `sizeof`.
    PromiseStatus status = PromiseStatus::Pending;

    // True while this (rejected, unobserved) promise is tracked as an
    // unhandled rejection; cleared as soon as a rejection handler observes
    // it. The flag lives in the state itself (no second allocation per
    // tracked rejection): the registry in promise.cpp keeps the whole
    // state alive until the loop drains, so the flag outlives dropped
    // promise handles exactly as the former separate `shared_ptr<bool>` did.
    bool unhandled = false;

    ValueSlot<T> slot;                 // valid iff Fulfilled
    // The rejection reason is side-boxed: most states never reject, and
    // an inline 48-byte Thrown in every state dominates the size of a
    // long pending chain (176B -> 144B). Allocated only by the rejecting
    // settle; read through reasonRef() (empty Thrown when unset).
    std::shared_ptr<Thrown> reasonBox;  // valid iff Rejected
    ContinuationList continuations;     // both settlement paths, tagged

    const Thrown& reasonRef() const {
        static const Thrown empty;
        return reasonBox ? *reasonBox : empty;
    }
    /// Install an already-allocated reason box. The allocation stays at the
    /// call site (`detail::settleRejected`) so it can happen BEFORE `status`
    /// flips to Rejected: if it throws there, the state stays Pending with
    /// its continuations intact instead of sitting Rejected with a null box
    /// (which `reasonRef()` would silently read as the empty reason). This
    /// assignment is `shared_ptr` move-assignment, hence noexcept, so the
    /// install itself cannot throw after the flip.
    void setReasonBox(std::shared_ptr<Thrown> box) noexcept {
        reasonBox = std::move(box);
    }
};

/// A fused then-step allocation: the derived promise's state (`dst`) and
/// one `then`/`catchError`/`finally` step's captures (source state plus
/// handler tuple) in ONE `allocate_shared` block, replacing the derived
/// state's allocation and the step closure's heap allocation. The block
/// is held by the step's `Task` (`Task::fromShared` in eventloop.hpp);
/// user handles to the derived promise alias `dst` inside the same
/// control block, so the unhandled-rejection registry's type-erased
/// keep-alive (`trackUnhandledState`) keeps the block - and the stable
/// address of `dst.unhandled` - alive exactly as it kept a standalone
/// state alive.
///
/// The captures are in MANUAL aligned storage, never typed members, and
/// that is load-bearing: a typed `src` member would be destroyed when
/// the block is freed (whenever the last derived handle drops, possibly
/// long after the step ran), and that destruction could drop the last
/// source reference, destroy the source state, and recurse into teardown
/// of the list that held this very step. Manual storage lets
/// `destroyStepStorage()` run the captures' destructors at STEP destroy
/// (when the step `Task` dies - the moment an unfused closure's captures
/// die) with `stepEngaged` cleared BEFORE either destructor runs, so a
/// nested teardown can never re-enter it; the block destructor below is
/// only a safety net for an engaged block that somehow reaches free
/// without its task. Handler before source, mirroring unfused closure
/// member destruction order. `engageStep` marks engagement only after
/// both captures are fully constructed, and cleans the source capture
/// up itself if the handler tuple's construction throws.
template <class T, class D, class HandlerTuple>
struct FusedBlock {
    using src_state_type = PromiseState<T>;
    using dst_state_type = PromiseState<D>;
    using handler_tuple_type = HandlerTuple;
    using src_shared_type = std::shared_ptr<src_state_type>;

    FusedBlock() = default;
    FusedBlock(const FusedBlock&) = delete;
    FusedBlock& operator=(const FusedBlock&) = delete;
    FusedBlock(FusedBlock&&) = delete;
    FusedBlock& operator=(FusedBlock&&) = delete;

    // Safety net: an engaged block freed without its task destroying the
    // step storage first still runs the capture destructors exactly once
    // (`destroyStepStorage` clears the flag before they run). On every
    // normal path the step task has already disengaged the block, and
    // this is a no-op; `dst` (declared first) is destroyed after this
    // body, as member destruction runs in reverse declaration order.
    ~FusedBlock() { destroyStepStorage(); }

    src_shared_type* sourcePtr() noexcept {
        return reinterpret_cast<src_shared_type*>(srcStorage_);
    }
    const src_shared_type* sourcePtr() const noexcept {
        return reinterpret_cast<const src_shared_type*>(srcStorage_);
    }
    handler_tuple_type* handlersPtr() noexcept {
        return reinterpret_cast<handler_tuple_type*>(handlerStorage_);
    }
    const handler_tuple_type* handlersPtr() const noexcept {
        return reinterpret_cast<const handler_tuple_type*>(handlerStorage_);
    }

    void engageStep(const src_shared_type& src, HandlerTuple&& handlers) {
        new (sourcePtr()) src_shared_type(src);
        try {
            new (handlersPtr()) HandlerTuple(std::move(handlers));
        } catch (...) {
            std::destroy_at(sourcePtr());
            throw;
        }
        stepEngaged = true;
    }

    void destroyStepStorage() noexcept {
        if (!stepEngaged) {
            return;
        }
        stepEngaged = false;
        std::destroy_at(handlersPtr());
        std::destroy_at(sourcePtr());
    }

    PromiseState<D> dst;

private:
    // Manual storage (see the type comment). Aligned to at least a word;
    // fused registration is gated on `alignof(HandlerTuple) <= 8`, so
    // this alignment always satisfies the handler tuple.
    alignas(alignof(src_shared_type) < alignof(void*) ? alignof(void*)
                                                      : alignof(src_shared_type))
        unsigned char srcStorage_[sizeof(src_shared_type)];
    alignas(alignof(HandlerTuple) < alignof(void*) ? alignof(void*)
                                                   : alignof(HandlerTuple))
        unsigned char handlerStorage_[sizeof(HandlerTuple) == 0
                                          ? 1
                                          : sizeof(HandlerTuple)];
    bool stepEngaged = false;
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

/// Handle-taking registration (defined in cp3/async/promise_impl.hpp). For an
/// inline-fulfilled promise this posts the continuation as a microtask
/// directly, exactly as the settled-shared path does, without promoting the
/// promise to shared state. For any shared promise it delegates to the
/// state-taking overload above, so pending pushes and rejected
/// mark-observed behave identically. The caller must keep `promise` alive
/// until the posted/pushed task has run (awaiters hold it in the coroutine
/// frame; combinators retain it in their state).
template <class T>
void addContinuation(Promise<T>& promise, Task fn, ContinuationKind kind);
template <class T>
void addFulfilledContinuation(Promise<T>& promise, Task fn) {
    addContinuation(promise, std::move(fn), ContinuationKind::Fulfilled);
}
template <class T>
void addRejectedContinuation(Promise<T>& promise, Task fn) {
    addContinuation(promise, std::move(fn), ContinuationKind::Rejected);
}
template <class T>
void addSettledContinuation(Promise<T>& promise, Task fn) {
    addContinuation(promise, std::move(fn), ContinuationKind::Both);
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
    trackUnhandled(std::shared_ptr<void>(state), &state->unhandled,
                   state->reasonRef());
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

/// Resolve the derived state `dst` with `value`: flattens a returned
/// Promise, else fulfils. The destination travels as its `shared_ptr`
/// state (16 bytes) rather than the `Promise<D>` handle (32 bytes for
/// `Promise<i64>`), shrinking step closures (they still heap-allocate:
/// steps exceed `Task`'s 24-byte inline capacity - measured faster that
/// way, see `eventloop.hpp`); callers pass `derived.sharedState()` from
/// a `pending()` derived, which is always shared already, so this never
/// promotes and the captured `shared_ptr` keeps the state alive exactly
/// as the old handle capture did.
template <class D, class R>
void resolveWith(const std::shared_ptr<PromiseState<D>>& dst, R&& value);

template <class D>
void resolveVoid(const std::shared_ptr<PromiseState<D>>& dst);

template <class D>
void passThrough(const std::shared_ptr<PromiseState<D>>& state,
                 const std::shared_ptr<PromiseState<D>>& dst);

template <class D>
void rejectWith(const std::shared_ptr<PromiseState<D>>& dst, const Thrown& reason);

/// Adopt `inner` into the derived state `dst` (same value type): forward
/// both settlements.
template <class D>
void adopt(Promise<D> inner, const std::shared_ptr<PromiseState<D>>& dst);

template <class D>
void rejectFromCurrentException(const std::shared_ptr<PromiseState<D>>& dst) noexcept;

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
              ::cp3::runtime::RefPoolAllocator<state_type>{})),
          inline_{},
          storage_(detail::PromiseStorage::Shared) {}
    explicit Promise(std::shared_ptr<state_type> state)
        : state_(std::move(state)),
          inline_{},
          storage_(detail::PromiseStorage::Shared) {}

    /// Copies alias one shared cell (settling one settles all). Copies of an
    /// inline-fulfilled promise are independent snapshots of the (immutable)
    /// settled value; promoting one copy does not promote the others.
    Promise(const Promise& other)
        : state_(other.state_), inline_(other.inline_), storage_(other.storage_) {}
    Promise& operator=(const Promise& other) {
        if (this != &other) {
            state_ = other.state_;
            inline_ = other.inline_;
            storage_ = other.storage_;
        }
        return *this;
    }

    /// Moving an inline promise copies its (small, nothrow-copyable) value
    /// instead of moving it, and resets the source to an empty shared handle
    /// - the same moved-from shape a moved `shared_ptr` state already had.
    /// Moving a shared promise moves the `shared_ptr` as before.
    Promise(Promise&& other) noexcept
        : state_(std::move(other.state_)),
          inline_(other.inline_),
          storage_(other.storage_) {
        if (storage_ == detail::PromiseStorage::InlineFulfilled) {
            other.storage_ = detail::PromiseStorage::Shared;
        }
    }
    Promise& operator=(Promise&& other) noexcept {
        if (this != &other) {
            storage_ = other.storage_;
            inline_ = other.inline_;
            state_ = std::move(other.state_);
            if (storage_ == detail::PromiseStorage::InlineFulfilled) {
                other.storage_ = detail::PromiseStorage::Shared;
            }
        }
        return *this;
    }

    static Promise pending() { return Promise(); }

    /// `Promise.resolve(v)` (DECISIONS D40). For `Promise<void>`, `resolve()`.
    /// Eligible `T` build an inline-fulfilled handle with no state allocation;
    /// everything else takes the original shared path.
    template <class U = T, std::enable_if_t<!std::is_void_v<U>, int> = 0>
    static Promise resolve(U value) {
        if constexpr (detail::promise_inline_eligible_v<T>) {
            return Promise(detail::InlineFulfilledTag{},
                           static_cast<T>(std::move(value)));
        } else {
            Promise p;
            detail::settleFulfilled(p.state_, std::move(value));
            return p;
        }
    }
    template <class U = T, std::enable_if_t<std::is_void_v<U>, int> = 0>
    static Promise resolve() {
        if constexpr (detail::promise_inline_eligible_v<T>) {
            return Promise(detail::InlineFulfilledTag{});
        } else {
            Promise p;
            detail::settleFulfilled(p.state_);
            return p;
        }
    }

    /// `Promise.reject(reason)` (DECISIONS D40).
    static Promise reject(Thrown reason) {
        Promise p;
        detail::settleRejected(p.state_, std::move(reason));
        return p;
    }

    /// True for a synchronously-settled promise built by `resolve()` that has
    /// not been promoted to shared state yet (internal machinery).
    bool inlineFulfilled() const noexcept {
        return storage_ == detail::PromiseStorage::InlineFulfilled;
    }

    bool settled() const noexcept {
        return inlineFulfilled() || detail::isSettled(state_);
    }
    bool fulfilled() const noexcept {
        return inlineFulfilled() || detail::isFulfilled(state_);
    }
    bool rejected() const noexcept {
        // Inline promises are fulfilled by construction, never rejected.
        return !inlineFulfilled() && detail::isRejected(state_);
    }

    /// The rejection reason. Precondition: `rejected()` (always shared).
    const Thrown& reason() const { return state_->reasonRef(); }

    /// The fulfilment value. Precondition: `fulfilled()` and `!is_void_v<T>`.
    /// Reads the inline slot without promoting, so `await`/`value()` on a
    /// `resolve()` result stay allocation-free.
    template <class U = T>
    const U& value() const {
        if constexpr (!std::is_void_v<U> && detail::promise_inline_eligible_v<T>) {
            if (inlineFulfilled()) {
                return inline_.value;
            }
        }
        return detail::ValueAccess<U>::get(*state_);
    }

    /// Settle an existing promise (worker, chaining, codegen helpers).
    /// Settle-once: an inline promise is already fulfilled, so `fulfill` and
    /// `rejectWith` on it are no-ops (exactly what the pending-check in
    /// `settleFulfilled`/`settleRejected` did for an already-settled shared
    /// promise) and do not even pay for promotion.
    template <class U = T, std::enable_if_t<!std::is_void_v<U>, int> = 0>
    void fulfill(U value) {
        if (inlineFulfilled()) {
            return;
        }
        detail::settleFulfilled(state_, std::move(value));
    }
    template <class U = T, std::enable_if_t<std::is_void_v<U>, int> = 0>
    void fulfill() {
        if (inlineFulfilled()) {
            return;
        }
        detail::settleFulfilled(state_);
    }
    void rejectWith(Thrown reason) {
        if (inlineFulfilled()) {
            return;
        }
        detail::settleRejected(state_, std::move(reason));
    }

    /// The shared state (used by the runtime's own machinery; internal).
    ///
    /// Promotion point: the first `sharedState()` call on an inline-fulfilled
    /// promise allocates a state, settles it fulfilled with the inline value
    /// and stores it back, so every existing consumer of the shared state
    /// (continuation lists, `then`/`catchError`/`finally` step captures,
    /// adopt, ...) works unchanged. Promotion is a *logical*-const operation
    /// - the storage members are `mutable`, so const handles
    /// (`thenImpl(const Promise<T>&)`, `Promise::then() const`, a `const`
    /// cleanup promise) keep compiling and observing the one behaviour
    /// change is that this call may now allocate (it was `noexcept` when it
    /// only returned the member). A shared promise never allocates here.
    /// The await path opts out of promotion entirely via the
    /// `detail::addContinuation(Promise<T>&, ...)` overload and `value()`.
    const std::shared_ptr<state_type>& sharedState() const {
        promoteToShared();
        return state_;
    }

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
    // Inline-fulfilled construction (`resolve` only). The value is stored by
    // copy/move into the slot; these are never instantiated for ineligible
    // `T` because `resolve` guards them with `if constexpr`.
    template <class U = T, std::enable_if_t<!std::is_void_v<U>, int> = 0>
    Promise(detail::InlineFulfilledTag, U value)
        : state_(),
          inline_{std::move(value)},
          storage_(detail::PromiseStorage::InlineFulfilled) {}
    template <class U = T, std::enable_if_t<std::is_void_v<U>, int> = 0>
    Promise(detail::InlineFulfilledTag)
        : state_(), inline_{}, storage_(detail::PromiseStorage::InlineFulfilled) {}

    /// Allocate shared state settled fulfilled with the inline value and
    /// publish it (see `sharedState()`). No continuations can exist yet - an
    /// inline promise has no list - and later registrations observe the
    /// fulfilled shared state and post immediately, preserving FIFO order.
    /// Publication happens only after the new state is fully built, and the
    /// eligible-copy gate makes the slot copy nothrow, so a failed promotion
    /// leaves this handle inline and unchanged. Promises are loop-thread
    /// confined like every other settlement path; no new thread-safety
    /// claim is made.
    void promoteToShared() const {
        if (storage_ != detail::PromiseStorage::InlineFulfilled) {
            return;
        }
        auto state = std::allocate_shared<state_type>(
            ::cp3::runtime::RefPoolAllocator<state_type>{});
        if constexpr (!std::is_void_v<T> && detail::promise_inline_eligible_v<T>) {
            state->slot.value = inline_.value;
        }
        state->status = detail::PromiseStatus::Fulfilled;
        state->unhandled = false;
        state_ = std::move(state);
        storage_ = detail::PromiseStorage::Shared;
        if constexpr (!std::is_void_v<T> && detail::promise_inline_eligible_v<T>) {
            // Release the duplicated handle/value now that the state owns it.
            inline_.value = T{};
        }
    }

    // Declaration order is the size layout: the `shared_ptr` first, then the
    // (usually empty) inline slot, then the tag. All three are `mutable` for
    // logical-const promotion in `sharedState()`. Invariant:
    // `storage_ == Shared` iff `state_` is the state cell (null only in a
    // moved-from handle, as before); `InlineFulfilled` iff `state_` is null
    // and the slot holds the settled value.
    mutable std::shared_ptr<state_type> state_;
    mutable detail::InlineValueSlot<T, detail::promise_inline_eligible_v<T>> inline_;
    mutable detail::PromiseStorage storage_ = detail::PromiseStorage::Shared;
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
    // Open-addressing index over the buckets: a power-of-two table at
    // twice `kMaxBuckets` keeps the load factor at or below 1/2, so a
    // lookup probes one or two slots instead of scanning every bucket.
    static constexpr std::size_t kBucketTableSize = 32;
    static_assert(kHeaderBytes >= sizeof(Header));
    static_assert(kBucketTableSize >= 2 * kMaxBuckets &&
                  (kBucketTableSize & (kBucketTableSize - 1)) == 0);

    struct Bucket {
        std::size_t frameSize = 0;
        Header* head = nullptr;
        // Distinct from `frameSize == 0` (empty slots are interleaved
        // with occupied ones) and covers a hypothetical zero-size frame.
        bool occupied = false;
    };

    struct Cache {
        Bucket buckets[kBucketTableSize]{};
        std::size_t bucketCount = 0;
        std::size_t total = 0;

        ~Cache() noexcept {
            for (std::size_t i = 0; i < kBucketTableSize; ++i) {
                if (!buckets[i].occupied) {
                    continue;
                }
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

    // Slot for `size` in the open-addressing index: the low bits of
    // alignment-multiple frame sizes carry no entropy, so fold the high
    // bits down and multiply by a Knuth constant before masking to the
    // table size. Hash quality only affects probe length, never
    // correctness: at most `kMaxBuckets` of `kBucketTableSize` slots are
    // ever occupied, so every probe sequence reaches an empty slot.
    static std::size_t bucketIndex(std::size_t size) noexcept {
        std::size_t hash = size >> 4;
        hash ^= hash >> 16;
        hash ^= hash >> 8;
        hash *= 2654435761u;
        hash ^= hash >> 16;
        return hash & (kBucketTableSize - 1);
    }

    static Bucket* findBucket(Cache& pool, std::size_t size) noexcept {
        std::size_t slot = bucketIndex(size);
        for (std::size_t probe = 0; probe < kBucketTableSize; ++probe) {
            Bucket& bucket = pool.buckets[slot];
            if (!bucket.occupied) {
                return nullptr;
            }
            if (bucket.frameSize == size) {
                return &bucket;
            }
            slot = (slot + 1) & (kBucketTableSize - 1);
        }
        return nullptr;
    }

    // Claims the first empty slot on `size`'s probe sequence. Callers
    // must have established (via `findBucket`) that no bucket for `size`
    // exists yet and that `bucketCount < kMaxBuckets`, which guarantees
    // an empty slot is reached (at most 16 of 32 slots are occupied).
    // Buckets are never removed, so no tombstones are needed.
    static Bucket* createBucket(Cache& pool, std::size_t size) noexcept {
        std::size_t slot = bucketIndex(size);
        while (pool.buckets[slot].occupied) {
            slot = (slot + 1) & (kBucketTableSize - 1);
        }
        Bucket& bucket = pool.buckets[slot];
        bucket.occupied = true;
        bucket.frameSize = size;
        bucket.head = nullptr;
        ++pool.bucketCount;
        return &bucket;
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
            bucket = createBucket(pool, header->frameSize);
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
