// =============================================================================
// cp3/async/eventloop.hpp - the single-threaded event loop that drives async.
//
// OWNERSHIP: runtime module. Part of the generated-code ABI.
//
// Model (docs/language-spec/14-async.md): one event loop per *thread*, not per
// process. The main thread has one; every `worker` (spec §13) runs on its own
// OS thread and therefore gets its own independent loop. `currentLoop()`
// returns the calling thread's loop, creating it on first use.
//
// Two kinds of work:
//   * microtasks - `post()`; drained completely, in FIFO order, between every
//     macrotask. Promise continuations are microtasks, so the JS ordering
//     ("all the `.then`s run before the next timer") holds.
//   * timers - `addTimer()`; run when due, ordered by (deadline, insertion).
//
// The loop is a drop-in stand-in for the "libuv single event loop" of the spec
// (§14): it keeps the same observable contract - a program exits when there is
// no pending work - without libuv. Timers are the only event source the M1
// runtime needs; file/process/network I/O would be added as more `addTimer`-like
// sources behind this same surface.
//
// EXIT RULE: `run()` returns when there is no pending work left. At that point
// a rejected, unhandled Promise terminates the process (DECISIONS D43); see
// cp3/async/promise.hpp.
// =============================================================================
#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <coroutine>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <new>
#include <type_traits>
#include <utility>
#include <vector>

namespace cp3::runtime {

class CycleCollector;

/// A move-only, small-buffer task: the loop-wide `std::function<void()>`.
///
/// `std::function` stores a closure inline only when it is trivially copyable
/// and at most 16 bytes, so every `shared_ptr` capture (the shape of almost
/// every async continuation and timer callback) costs a heap allocation. This
/// type stores callables up to 24 bytes inline and falls back to a heap
/// allocation for larger closures (a promise step is two `shared_ptr`s plus
/// a handler - over 24 bytes, so it heap-allocates; measured FASTER that way
/// because heap moves steal by plain pointer memcpy while inline moves go
/// through indirect Ops calls - see `kObjectSize` below).
///
/// Layout: the vtable pointer lives in the first word of the storage, so the
/// whole task is 32 bytes (the same role `std::function`'s pointer pair plays).
/// Semantics match `std::function<void()>` for the loop's uses: an empty task
/// is false, invoking an empty task is undefined (the loop never queues one).
class Task {
public:
    Task() noexcept = default;
    Task(std::nullptr_t) noexcept {}

    template <class F, std::enable_if_t<!std::is_same_v<std::decay_t<F>, Task>, int> = 0>
    Task(F&& fn) {
        emplace(std::forward<F>(fn));
    }

    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;

    Task(Task&& other) noexcept { take(other); }
    Task& operator=(Task&& other) noexcept {
        if (this != &other) {
            reset();
            take(other);
        }
        return *this;
    }
    Task& operator=(std::nullptr_t) noexcept {
        reset();
        return *this;
    }

    ~Task() { reset(); }

    explicit operator bool() const noexcept { return ops() != nullptr; }
    bool empty() const noexcept { return ops() == nullptr; }

    void operator()() {
        const Ops* table = ops();
        table->invoke(object());
    }

    /// A coroutine-resume entry: stores `handle` inline under the sentinel
    /// resume Ops table (see `resumeOps()`), so every move of this task is a
    /// plain storage memcpy with no indirect Ops calls. Precondition: the
    /// same as posting `[handle] { handle.resume(); }` - `handle` is a live
    /// suspended coroutine. The handle is not owned: destroying the task
    /// (or clearing it with `nullptr`) drops the resume without touching
    /// the coroutine frame, exactly as destroying that lambda task did.
    static Task fromResume(std::coroutine_handle<> handle) {
        Task task;
        task.emplaceResume(handle);
        return task;
    }

    /// The per-holder invoke table for `fromShared` entries (below). The
    /// invoke function receives the holder block itself and the aliasing
    /// `shared_ptr` to its `dst` state (fabricated by the Ops invoke from
    /// the stored holder, see `sharedOpsFor`), so the promise layer's step
    /// bodies are shared verbatim between fused and unfused registrations.
    template <class Holder>
    struct OpsTable {
        void (*invoke)(Holder&,
                       const std::shared_ptr<typename Holder::dst_state_type>&);
    };

    /// Inline object of a `fromShared` task: the owning `shared_ptr` to the
    /// holder block (16 bytes) plus its invoke table (8 bytes) - exactly
    /// the 24-byte inline object area. `Holder` must provide a public
    /// `dst_state_type`, a public `dst` member of that type, and a
    /// `destroyStepStorage()` that releases any step captures engaged in
    /// the block (the fused promise block in `cp3/async/promise.hpp`).
    template <class Holder>
    struct SharedHolder {
        std::shared_ptr<Holder> holder;
        OpsTable<Holder> ops;
    };

    /// A fused step entry: owns one `shared_ptr` to a holder block that
    /// combines a promise state with its step captures, so one allocation
    /// replaces the state's allocation plus the step closure's allocation.
    /// Destroying the task runs, in this order, the holder's
    /// `destroyStepStorage()` (handler/source captures die here, exactly
    /// when an unfused closure would die) and then releases the holder;
    /// the block itself - and the `dst` state inside it - dies only when
    /// the last aliasing handle (e.g. the derived `Promise` returned to
    /// user code) is released. A null holder destroys safely.
    template <class Holder>
    static Task fromShared(std::shared_ptr<Holder> holder, OpsTable<Holder> ops) {
        static_assert(sizeof(SharedHolder<Holder>) <= kObjectSize &&
                          alignof(SharedHolder<Holder>) <= alignof(void*),
                      "shared holders must fit the inline object storage");
        Task task;
        task.emplaceShared(std::move(holder), ops);
        return task;
    }

private:
    // 8 bytes of vtable pointer + 24 bytes of object. Raising this to 40
    // so promise steps (two `shared_ptr`s + handler) inline was measured
    // ~2.7x SLOWER on promise-chain (1892ms vs 693ms): the inline
    // move/destroy path goes through indirect Ops calls on every Task
    // move (~7/link), while heap closures steal by plain pointer memcpy.
    // Keep 24: steps heap-allocate (56B, mimalloc-fast) and moves stay
    // call-free.
    static constexpr std::size_t kObjectSize = 24;
    static constexpr std::size_t kStorageSize = 8 + kObjectSize;
    static_assert(sizeof(std::coroutine_handle<>) <= kObjectSize &&
                      alignof(std::coroutine_handle<>) <= 8,
                  "resume handles must fit the inline object storage");

    struct Ops {
        void (*invoke)(void*);
        void (*destroy)(void*);
        void (*move)(void* dst, void* src);
        bool heap;
    };

    template <class F>
    static constexpr bool kFitsInline =
        sizeof(F) <= kObjectSize && alignof(F) <= 8 &&
        std::is_nothrow_move_constructible_v<F>;

    template <class F>
    static const Ops* opsFor() {
        static const Ops table = {
            [](void* p) {
                if constexpr (kFitsInline<F>) {
                    (*static_cast<F*>(p))();
                } else {
                    (**static_cast<F**>(p))();
                }
            },
            [](void* p) {
                if constexpr (kFitsInline<F>) {
                    static_cast<F*>(p)->~F();
                } else {
                    delete *static_cast<F**>(p);
                }
            },
            [](void* dst, void* src) {
                if constexpr (kFitsInline<F>) {
                    new (dst) F(std::move(*static_cast<F*>(src)));
                } else {
                    *static_cast<F**>(dst) = *static_cast<F**>(src);
                }
            },
            !kFitsInline<F>,
        };
        return &table;
    }

    // Sentinel Ops table for coroutine-resume entries (see `fromResume`).
    // `heap` is true so `take()` steals the whole storage by plain memcpy -
    // the same branch heap closures take, and safe here because this table's
    // own destroy is a no-op: no code path reads the flag as "object is a
    // heap pointer" (the flag is private and only `take()` reads it), and
    // `reset()`/destruction must not destroy the trivially copyable handle
    // or treat it as a pointer. The move lambda is likewise a plain copy,
    // correct even if the steal branch is ever bypassed. Invoking copies
    // the handle out first, then resumes it.
    static const Ops* resumeOps() {
        static const Ops table = {
            [](void* p) {
                const std::coroutine_handle<> handle =
                    *static_cast<const std::coroutine_handle<>*>(p);
                handle.resume();
            },
            [](void*) {},
            [](void* dst, void* src) {
                std::memcpy(dst, src, sizeof(std::coroutine_handle<>));
            },
            true,
        };
        return &table;
    }

    void emplaceResume(std::coroutine_handle<> handle) {
        new (object()) std::coroutine_handle<>(handle);
        *static_cast<const Ops**>(static_cast<void*>(storage_)) = resumeOps();
    }

    // Ops table for `fromShared` entries (see `SharedHolder` above). The
    // table is `heap`-flagged like the resume sentinel's: the flag is only
    // read by `take()`, where stealing the whole storage by plain memcpy is
    // exact for this representation too - the inline object is a `shared_ptr`
    // plus a function pointer, byte-transferable, and the source is cleared
    // without destroy, so no count is disturbed. The move lambda is
    // nevertheless a correct placement move, in case a steal path is ever
    // bypassed. Destroy runs the holder's step-storage teardown FIRST
    // (handler/source destructors, at task destroy exactly as an unfused
    // closure's members would) and only then releases the holder; it is
    // safe on a null holder.
    template <class Holder>
    static const Ops* sharedOpsFor() {
        static const Ops table = {
            [](void* p) {
                auto* obj = static_cast<SharedHolder<Holder>*>(p);
                if (obj == nullptr || !obj->holder || obj->ops.invoke == nullptr) {
                    return;
                }
                Holder& block = *obj->holder;
                const std::shared_ptr<typename Holder::dst_state_type> dst(
                    obj->holder, &block.dst);
                obj->ops.invoke(block, dst);
            },
            [](void* p) {
                auto* obj = static_cast<SharedHolder<Holder>*>(p);
                if (obj != nullptr && obj->holder) {
                    obj->holder->destroyStepStorage();
                }
                if (obj != nullptr) {
                    obj->holder.reset();
                }
            },
            [](void* dst, void* src) {
                auto* srcObj = static_cast<SharedHolder<Holder>*>(src);
                new (dst) SharedHolder<Holder>{std::move(srcObj->holder),
                                               srcObj->ops};
            },
            true,
        };
        return &table;
    }

    template <class Holder>
    void emplaceShared(std::shared_ptr<Holder> holder, OpsTable<Holder> ops) {
        new (object()) SharedHolder<Holder>{std::move(holder), ops};
        *static_cast<const Ops**>(static_cast<void*>(storage_)) =
            sharedOpsFor<Holder>();
    }

    template <class F>
    void emplace(F&& fn) {
        using D = std::decay_t<F>;
        static_assert(std::is_invocable_v<D&>, "Task requires a nullary callable");
        static_assert(std::is_move_constructible_v<D>, "Task requires a movable callable");
        if constexpr (kFitsInline<D>) {
            new (object()) D(std::forward<F>(fn));
        } else {
            *static_cast<D**>(object()) = new D(std::forward<F>(fn));
        }
        const Ops* table = opsFor<D>();
        *static_cast<const Ops**>(static_cast<void*>(storage_)) = table;
    }

    void take(Task& other) noexcept {
        const Ops* table = other.ops();
        if (table == nullptr) {
            return;
        }
        if (table->heap) {
            // A heap closure lives behind one pointer; stealing the whole
            // (vtable, pointer) pair is a plain copy, no indirect call.
            std::memcpy(storage_, other.storage_, kStorageSize);
            other.clearWithoutDestroy();
            return;
        }
        table->move(object(), other.object());
        table->destroy(other.object());  // moved-from inline object
        *static_cast<const Ops**>(static_cast<void*>(storage_)) = table;
        other.clearWithoutDestroy();
    }

    void reset() noexcept {
        const Ops* table = ops();
        if (table != nullptr) {
            table->destroy(object());
            clearWithoutDestroy();
        }
    }

    void clearWithoutDestroy() noexcept {
        *static_cast<const Ops**>(static_cast<void*>(storage_)) = nullptr;
    }

    const Ops* ops() const noexcept {
        return *static_cast<const Ops* const*>(static_cast<const void*>(storage_));
    }
    void* object() noexcept { return storage_ + 8; }
    const void* object() const noexcept { return storage_ + 8; }

    alignas(8) unsigned char storage_[kStorageSize] = {};
};

class EventLoop {
public:
    using TimerId = std::uint64_t;

    EventLoop();
    ~EventLoop();

    EventLoop(const EventLoop&) = delete;
    EventLoop& operator=(const EventLoop&) = delete;

    // --- scheduling ---------------------------------------------------------

    // Queue a microtask on this loop. Safe from the loop's own thread only.
    // (Calling this from another thread is a data race; use `postFromThread`.)
    void post(Task task);

    // Reserve the ring slot the next post() would fill (growing exactly
    // like post) and return it for direct assignment, skipping the
    // by-value post parameter move. The slot is counted live on return,
    // so the caller MUST assign into it immediately and never hold the
    // reference across another post/postAtTail (a grow re-linearizes).
    Task& postAtTail();

    // Queue a coroutine resume as a microtask at the tail (FIFO, exactly
    // like posting `[handle] { handle.resume(); }` at the tail), but as a
    // typed `Task::fromResume` entry that moves by storage memcpy instead
    // of through indirect Ops calls. Loop-thread only, like `post()`;
    // cross-thread resume posts must go through `postFromThread` with a
    // `Task::fromResume(handle)` task.
    void postResume(std::coroutine_handle<> handle);

    // Queue a task from *any* thread. Thread-safe and lock-free on the
    // enqueue path; wakes the loop if it is blocked waiting for a timer,
    // with redundant wakes coalesced while a wake is already pending. This
    // is how a `worker` thread hands its result back to the loop that is
    // awaiting it.
    void postFromThread(Task task);

    // For endpoints that can outlive their recipient loop. A live binding
    // retains the loop until released; posting after loop teardown returns false.
    class ThreadBinding {
    public:
        bool post(Task task);
        void release() noexcept;

    private:
        friend class EventLoop;
        std::mutex mutex_;
        EventLoop* loop_ = nullptr;
        bool retained_ = true;
    };
    // Create on the loop's owning thread.
    std::shared_ptr<ThreadBinding> bindThreadProducer();

    // Run `task` once, when at least `delayMs` milliseconds have elapsed.
    // Returns a handle for `cancelTimer`. `delayMs <= 0` runs on the next turn;
    // a negative delay keeps its past deadline, so it orders ahead of
    // later-deadlined timers (repeating timers re-arm this way to catch up).
    TimerId addTimer(std::int64_t delayMs, Task task);

    // Queue `task` for the absolute `deadlineMs` (same epoch as `nowMs()`),
    // ordered by (deadline, insertion). Performs no clock read: the caller
    // supplies the deadline it already computed, so a repeating timer's
    // fixed schedule cannot drift by a second reading. Always takes the
    // heap path (unlike the zero-delay fast path of `addTimer`), so an
    // already-due deadline sorts by its true deadline, as an overdue
    // re-arm does today. Defined in timers.cpp, its only caller.
    TimerId addTimerAt(std::int64_t deadlineMs, Task task);

    // Cancel a pending timer. Returns true if it was still pending.
    bool cancelTimer(TimerId id);

    // --- driving ------------------------------------------------------------

    // Drain microtasks, then run macrotasks/timers until nothing is pending.
    // Returns when the loop is empty or `stop()` was called.
    void run();

    // Drain microtasks, then run at most one batch of due timers/tasks.
    // Returns true if any work was performed. Intended for tests.
    bool runOnce();

    // Drain every queued microtask now, in order. Returns the number drained.
    std::size_t drainMicrotasks();

    // Stop `run()` after the current turn.
    void stop() noexcept;
    bool stopped() const noexcept { return stopped_.load(); }

    // Install a callback invoked by `run()` exactly once, when the loop has
    // drained and is about to return because no work is left. Used by the
    // Promise layer to enforce DECISIONS D43 (an unhandled rejection terminates
    // the process). Not invoked by `runOnce()`.
    void setDrainHook(std::function<void()> hook);

    // --- external producers -------------------------------------------------
    //
    // `worker` (cp3/parallel/worker.hpp) computes on another thread and posts its result
    // back through `postFromThread`. `run()` must not return while such a
    // producer is still in flight, or the process would exit before the result
    // arrives ("a program exits once there is no pending work" - spec §14, and
    // an outstanding worker IS pending work). Each producer calls
    // `retainExternal()` before it starts and `releaseExternal()` once it has
    // posted; `run()` blocks while the count is non-zero. Both are thread-safe.
    void retainExternal() noexcept;
    void releaseExternal() noexcept;

    // --- external event sources ---------------------------------------------
    //
    // `std/network` (cp3/std/network.hpp) needs libuv driven from this loop. The
    // network module owns its libuv loop and installs three opaque callbacks
    // here; the loop itself never sees a libuv type (generated code must not
    // include uv.h), and a program that does not import std/network installs
    // nothing, so timers/promises keep their exact old behavior.
    //
    //   * `poll`     - one non-blocking turn (uv_run(UV_RUN_NOWAIT)); its result
    //                  is advisory (the loop's exit rule does not consult it -
    //                  libuv stays "alive" for its own unref'd uWS timers).
    //   * `waitTurn` - one blocking turn, bounded by `maxWaitMs` (-1 means no
    //                  runtime deadline: the source's own timeout applies). The
    //                  source arms its own wake timer so a runtime timer still
    //                  fires on time while the loop blocks in libuv.
    //   * `wake`     - nudges libuv out of a blocking turn (thread-safe). Called
    //                  by `postFromThread`, so a `worker` result is serviced
    //                  promptly even while the loop is inside libuv.
    //
    // `run()` stays alive while `external_` is non-zero (the network module
    // retains/releases per live server, socket or in-flight fetch), so the exit
    // rule ("no pending work") is unchanged: an open server IS pending work.
    using ExternalPoll = std::function<bool()>;
    using ExternalWait = std::function<void(std::int64_t maxWaitMs)>;
    using ExternalWake = std::function<void()>;
    void setExternalSource(ExternalPoll poll, ExternalWait waitTurn,
                           ExternalWake wake);

    // Pending timers + tasks currently queued (not counting microtasks).
    std::size_t pending() const noexcept;
    // Queued microtasks (for tests / diagnostics).
    std::size_t microtaskCount() const noexcept;

    // Monotonic milliseconds since an arbitrary epoch, used for deadlines.
    static std::int64_t nowMs() noexcept;

private:
    struct TimerEntry {
        std::int64_t deadline = 0;
        TimerId id = 0;
        Task task;
    };

    // (deadline, insertion) order: earlier deadline first, insertion order for
    // equal deadlines. This is the deterministic order the old ordered map's
    // iteration produced, kept because it is observable.
    static bool timerBefore(const TimerEntry& a, const TimerEntry& b) noexcept {
        return a.deadline < b.deadline ||
               (a.deadline == b.deadline && a.id < b.id);
    }

    bool pumpReadyTasks(CycleCollector* const& cycles);
    bool pumpDueTimers(CycleCollector* const& cycles);
    bool waitForNext(CycleCollector* const& cycles);
    bool hasExternalWork() const noexcept;

    // --- timer storage ------------------------------------------------------
    //
    // Two containers, one total order:
    //   * `readyTimers_` - timers added with delay 0 (`sleep(0)`,
    //     `setTimeout(_, 0)`), by far the common case. They are due on the next
    //     turn, and their deadlines are nondecreasing in insertion order (the
    //     clock only moves forward), so a plain FIFO queue is exactly the
    //     (deadline, id) order the heap below would produce. A growable
    //     circular buffer (ring, like `microtasks_` below) avoids the
    //     per-block allocations a deque pays for a burst of timers, and -
    //     unlike the vector-plus-head-index form it replaced - reuses
    //     consumed slots modulo the capacity. That form only reset when a
    //     pop transiently emptied the queue: enough for a lone
    //     self-rescheduling zero-delay timer (its pop cleared the vector
    //     before its callback ran), but an episode in which the queue never
    //     transiently empties - e.g. two zero-delay timers each
    //     rescheduling themselves, steady-state live == 2 - advanced the
    //     head and grew the vector by every firing in the episode, retaining
    //     capacity for the episode total. The ring bounds retained storage
    //     by the peak number of simultaneously live ready timers: its
    //     capacity (0, or a power of two; `readyTimers_.size()`) only grows
    //     by doubling in `readyPush` and never shrinks, and the live entries
    //     are slots `[readyHead_, readyHead_ + readyLive_)` modulo it.
    //   * `timers_` - a binary min-heap for every other timer (future delays
    //     and overdue repeating-timer catch-ups, whose past deadline must sort
    //     by true deadline). Contiguous storage: no per-timer tree node.
    // `popNextDue` merges the two heads in (deadline, id) order, so the
    // observable firing order is unchanged.
    std::vector<TimerEntry> readyTimers_;
    std::size_t readyHead_ = 0;
    std::size_t readyLive_ = 0;
    std::vector<TimerEntry> timers_;
    // Auxiliary TimerId -> `timers_` position index for cancellation,
    // defined in eventloop.cpp as a flat open-addressing hash table
    // (power-of-two slots, linear probing, backward-shift deletion, grows
    // past 70% load). Null while cancellation uses a linear scan: it is
    // built lazily only after repeated cancellations on a large heap (see
    // `cancelFromHeap`), dropped when that heap empties or an allocation
    // fails, and never affects heap order - pushes, swaps and erases keep
    // it in sync when present.
    struct TimerIndex;
    std::unique_ptr<TimerIndex> timerIndex_;
    unsigned largeTimerCancellations_ = 0;

    bool readyEmpty() const noexcept { return readyLive_ == 0; }
    void readyPush(TimerEntry entry);
    // The caller has already moved the front task out (`popNextDue`), so the
    // front slot holds no closure; clear it (no stale id/deadline can be
    // scanned) and advance the head modulo the power-of-two capacity.
    // Only called when the queue is non-empty, so the capacity is non-zero.
    void readyPopFront() noexcept {
        readyTimers_[readyHead_] = TimerEntry{};
        readyHead_ = (readyHead_ + 1) & (readyTimers_.size() - 1);
        if (--readyLive_ == 0) {
            readyHead_ = 0;
        }
    }

    void heapPush(TimerEntry entry);
    template <bool Indexed>
    void heapSiftUp(std::size_t index);
    template <bool Indexed>
    void heapSiftDown(std::size_t index);
    template <bool Indexed>
    void heapErase(std::size_t index);
    bool cancelFromHeap(TimerId id);
    bool nextDueIsReady(std::int64_t now) const noexcept;
    bool popNextDue(std::int64_t now, Task& out);

    TimerId nextTimerId_ = 1;

    // A growable circular buffer (ring) of Task slots, for the same reason as
    // the ready timers: promise continuations arrive in bursts, and reusing
    // consumed slots avoids allocation on every burst. `microtasks_.size()`
    // is the capacity (0, or a power of two); the `microtaskLive_` tasks are
    // slots `[microtaskHead_, microtaskHead_ + microtaskLive_)` modulo the
    // capacity, in FIFO order. Every other slot holds an empty Task: its
    // previous closure was moved out by the drain (and destroyed with the
    // drain's local), so the slot is ready to be reused by `post`. Capacity
    // only ever grows (doubling, see `post` in eventloop.cpp) and never
    // shrinks, so retained storage is bounded by the peak number of
    // *simultaneously pending* microtasks - not, as a vector-plus-head-index
    // queue that only resets when a drain empties it, by the total number
    // enqueued during one drain episode (a self-perpetuating chain has one
    // live task but enqueued unboundedly many).
    std::vector<Task> microtasks_;
    std::size_t microtaskHead_ = 0;
    std::size_t microtaskLive_ = 0;

    bool microtasksEmpty() const noexcept { return microtaskLive_ == 0; }
    // Cross-thread tasks that have been adopted by the loop thread.
    std::deque<Task> readyTasks_;

    // --- cross-thread post path ---------------------------------------------
    //
    // `incomingQueue_` is a lock-free MPSC queue (the vendored moodycamel
    // `ConcurrentQueue<Task>`; used with a single consumer - the loop
    // thread - producers keep per-producer FIFO order). It is hidden behind
    // a pointer declared here and defined in eventloop.cpp, like
    // `TimerIndex` above, so generated code never needs moodycamel's
    // include path. `postFromThread` enqueues without taking `mutex_`:
    // `incomingCount_` is incremented before the enqueue and decremented
    // per dequeue below, so the count is exact at quiescence and never
    // undercounts a task in flight (the pattern collections' Queue uses).
    // `wakePending_` coalesces wakeups: only the post that flips it from
    // false to true notifies `wakeCv_` and calls the external wake (libuv
    // `uv_async_send`); the loop thread clears it after draining the
    // queue, before it next waits (see eventloop.cpp for the lost-wakeup
    // argument).
    struct IncomingQueue;
    std::unique_ptr<IncomingQueue> incomingQueue_;
    std::vector<std::shared_ptr<ThreadBinding>> threadBindings_;
    std::atomic<std::size_t> incomingCount_{0};
    std::atomic<bool> wakePending_{false};

    bool hasIncoming() const noexcept { return incomingCount_.load() != 0; }
    // Move every cross-thread task into `readyTasks_` (loop thread only).
    void takeIncoming(bool& any);

    mutable std::mutex mutex_;                // guards external_, the external source, wakeCv_ waits
    mutable std::condition_variable wakeCv_;  // signalled by postFromThread / stop / retain-release
    std::size_t external_ = 0;                // in-flight external producers (under mutex_)

    // The installed external event source (see setExternalSource). Read under
    // `mutex_` so `postFromThread` may use `externalWake_` from any thread.
    ExternalPoll externalPoll_;
    ExternalWait externalWait_;
    ExternalWake externalWake_;

    std::atomic<bool> stopped_{false};  // set by stop() from any thread
    bool inRun_ = false;
    std::function<void()> drainHook_;
};

// The event loop of the calling thread (created on first use). Every `worker`
// thread gets its own, independent loop.
//
// LIFETIME: the loop lives until the process ends; it is deliberately never
// torn down (a `thread_local` destructor is unsafe for a detached `worker`
// thread - see the implementation note in src/eventloop.cpp). Callers must not
// hold a reference past process exit, which is the same rule as any static.
EventLoop& currentLoop();

// Run the calling thread's loop to completion. Generated `main()` ends with
// this call (the spec's "a program exits once the event loop has no pending
// work left", docs/language-spec/14-async.md §"Program exit").
void runEventLoop();

// --- timer builtins (core language, no import - STDLIB docs §03) ------------
//
// `setTimeout`/`setInterval`/`clearTimeout`/`clearInterval` are core builtins
// because they map directly onto the loop (spec §14). They are backed here;
// `sleep` (Promise<void>) lives in cp3/async/promise.hpp because it needs Promise.

using TimerHandle = std::uint64_t;

// Run `fn` after `delayMs`. Returns a handle for `clearTimeout`.
TimerHandle setTimeout(Task fn, double delayMs);

// Run `fn` every `intervalMs` until cleared. Returns a handle for
// `clearInterval`.
TimerHandle setInterval(Task fn, double intervalMs);

void clearTimeout(TimerHandle handle);
void clearInterval(TimerHandle handle);

// Scheduling primitives (core builtins, STDLIB §03): `queueMicrotask(cb)`
// and `process.nextTick(cb)` enqueue on the microtask queue (drained before
// timers); `setImmediate(cb)` runs on the next loop turn via a zero-delay
// timer. All keep the loop alive until the callback has run.
inline void queueMicrotask(Task fn) { currentLoop().post(std::move(fn)); }
inline void nextTick(Task fn) { currentLoop().post(std::move(fn)); }
inline void setImmediate(Task fn) { currentLoop().addTimer(0, std::move(fn)); }

}  // namespace cp3::runtime
