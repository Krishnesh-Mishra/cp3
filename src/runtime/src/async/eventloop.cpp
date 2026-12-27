// =============================================================================
// cp3/src/async/eventloop.cpp - the single-threaded, per-thread event loop.
// =============================================================================
#include "cp3/async/eventloop.hpp"

#include <concurrentqueue.h>  // vendored moodycamel; runtime-private include path

#include <algorithm>
#include <chrono>
#include <new>
#include <utility>
#include <vector>

#include "cp3/core/cycle.hpp"

namespace cp3::runtime {

// Flat open-addressing map from TimerId to its position in `timers_`.
// Power-of-two slot vector, linear probing, no tombstones: `erase` uses
// backward-shift deletion, so a long run of pops/cancels cannot leave
// tombstones behind to lengthen the probe chains every heap swap walks.
// Growth past 70% load keeps expected probes at ~1. The table is sized by
// the number of *live* heap timers, never by id value - ids are monotonic
// and unbounded over a long-running loop's life, so an id-indexed dense
// array would grow without bound. This replaces an
// `unordered_map<TimerId, size_t>`, whose per-entry node allocation and
// pointer chasing made every heap push/swap pay several cache misses.
//
// Invariants while installed (enforced by the call sites in eventloop.cpp):
//   * exactly one slot per entry in `timers_`, so `live == timers_.size()`;
//   * a slot's `position` is that entry's current heap index, rewritten by
//     `update` on every indexed sift shift and by the move-to-hole in
//     `heapErase`;
//   * ids are unique (monotonic from 1, see `nextTimerId_`), so
//     `insert`/`placeIn` may assume no duplicate is present.
// The map is auxiliary only: nothing here may influence heap order or
// firing order, and allocation failure is handled by discarding the whole
// index and falling back to linear scans (as the unordered_map did).
struct EventLoop::TimerIndex {
    struct Slot {
        // 0 marks an empty slot. Real ids start at 1 (`nextTimerId_` in
        // eventloop.hpp) and only increase, so 0 is never a live id.
        TimerId id = 0;
        std::size_t position = 0;
    };

    std::vector<Slot> slots;  // size 0, or a power of two
    std::size_t live = 0;     // occupied slots

    static constexpr std::size_t npos = static_cast<std::size_t>(-1);

    // MurmurHash3's fmix64 finalizer. TimerIds are sequential, so the raw
    // id must be avalanched before taking low bits as a slot index;
    // otherwise ids a capacity apart would systematically collide.
    static std::uint64_t hashId(TimerId id) noexcept {
        std::uint64_t h = id;
        h ^= h >> 33;
        h *= 0xff51afd7ed558ccdULL;
        h ^= h >> 33;
        h *= 0xc4ceb9fe1a85ec53ULL;
        h ^= h >> 33;
        return h;
    }

    // Requires: `slots` non-empty.
    std::size_t home(TimerId id) const noexcept {
        return static_cast<std::size_t>(hashId(id)) & (slots.size() - 1);
    }

    // Insert into `table` assuming it is non-empty, has no entry for `id`,
    // and has at least one empty slot.
    static void placeIn(std::vector<Slot>& table, TimerId id,
                        std::size_t position) noexcept {
        const std::size_t mask = table.size() - 1;
        std::size_t slot = static_cast<std::size_t>(hashId(id)) & mask;
        while (table[slot].id != 0) {
            slot = (slot + 1) & mask;
        }
        table[slot] = {id, position};
    }

    // Smallest power-of-two capacity (at least 64) holding `needed`
    // entries at no more than 70% load.
    static std::size_t capacityFor(std::size_t needed) noexcept {
        std::size_t capacity = 64;
        while (needed * 10 > capacity * 7) {
            capacity <<= 1;
        }
        return capacity;
    }

    std::size_t findSlot(TimerId id) const noexcept {
        if (slots.empty()) {
            return npos;
        }
        const std::size_t mask = slots.size() - 1;
        std::size_t slot = home(id);
        while (slots[slot].id != 0) {
            if (slots[slot].id == id) {
                return slot;
            }
            slot = (slot + 1) & mask;
        }
        return npos;
    }

    bool find(TimerId id, std::size_t& position) const noexcept {
        const std::size_t slot = findSlot(id);
        if (slot == npos) {
            return false;
        }
        position = slots[slot].position;
        return true;
    }

    // Rewrite an existing entry's position; the hot path of every indexed
    // sift shift. Never allocates, so the sift rotations stay noexcept. A missing
    // id would violate the invariant above (the unordered_map version
    // dereferenced `end()` there); probing to an empty slot and doing
    // nothing keeps that a wrong-but-contained cancellation miss rather
    // than undefined behaviour.
    void update(TimerId id, std::size_t position) noexcept {
        const std::size_t slot = findSlot(id);
        if (slot != npos) {
            slots[slot].position = position;
        }
    }

    // Backward-shift deletion (Knuth, TAOCP 6.4R): after clearing the
    // hole, scan the rest of its probe cluster; an entry belongs in the
    // hole iff probing from its home slot would have to cross the hole to
    // reach it, i.e. its home is cyclically *not* in `(hole, j]` where `j`
    // is its current slot. Moving exactly those entries (and repeating
    // from each new hole) leaves every remaining key reachable from its
    // home without passing an empty slot. Cost is O(cluster length), and
    // there are no tombstones to clean up later.
    void erase(TimerId id) noexcept {
        std::size_t hole = findSlot(id);
        if (hole == npos) {
            return;
        }
        const std::size_t mask = slots.size() - 1;
        slots[hole] = {};
        --live;
        std::size_t j = hole;
        for (;;) {
            j = (j + 1) & mask;
            if (slots[j].id == 0) {
                break;
            }
            const std::size_t homeSlot = home(slots[j].id);
            // Cyclic distances from the hole (unsigned wrap then mask is
            // exact modulo the power-of-two capacity). The home lies in
            // `(hole, j]` iff its distance is in `1..dist(hole, j)`.
            const std::size_t distToJ = (j - hole) & mask;
            const std::size_t distToHome = (homeSlot - hole) & mask;
            const bool homeInInterval =
                distToHome != 0 && distToHome <= distToJ;
            if (!homeInInterval) {
                slots[hole] = slots[j];
                slots[j] = {};
                hole = j;
            }
        }
    }

    // Ensure room for `needed` live entries at <= 70% load, rehashing into
    // a fresh slot vector when the current capacity is too small. Strong
    // guarantee: the new vector is built completely before it replaces
    // `slots`, and `placeIn` cannot throw, so bad_alloc leaves this index
    // untouched (callers then discard it anyway - see `heapPush`).
    void reserve(std::size_t needed) {
        if (needed == 0) {
            return;
        }
        const std::size_t newCapacity = capacityFor(needed);
        if (newCapacity <= slots.size()) {
            return;
        }
        std::vector<Slot> grown(newCapacity);
        for (const Slot& slot : slots) {
            if (slot.id != 0) {
                placeIn(grown, slot.id, slot.position);
            }
        }
        slots = std::move(grown);
    }

    // Insert a new id (the heapPush/build paths; ids are unique there).
    // Grows before the load would exceed 70%. May throw bad_alloc from
    // `reserve`; on throw, `live` and `slots` are unchanged.
    void insert(TimerId id, std::size_t position) {
        if ((live + 1) * 10 > slots.size() * 7) {
            reserve(live + 1);
        }
        placeIn(slots, id, position);
        ++live;
    }
};

struct EventLoop::IncomingQueue {
    // Zero pre-allocated blocks: storage grows on demand, so constructing
    // the loop (or a thread that only ever posts) allocates no queue blocks.
    moodycamel::ConcurrentQueue<Task> queue{0};
};

EventLoop::EventLoop() : incomingQueue_(std::make_unique<IncomingQueue>()) {}
EventLoop::~EventLoop() {
    for (const auto& binding : threadBindings_) {
        std::lock_guard<std::mutex> lock(binding->mutex_);
        binding->loop_ = nullptr;
    }
}

std::shared_ptr<EventLoop::ThreadBinding> EventLoop::bindThreadProducer() {
    std::erase_if(threadBindings_, [](const auto& binding) {
        return binding.use_count() == 1;
    });
    auto binding = std::make_shared<ThreadBinding>();
    threadBindings_.push_back(binding);
    binding->loop_ = this;
    retainExternal();
    return binding;
}

bool EventLoop::ThreadBinding::post(Task task) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (loop_ == nullptr || !retained_) return false;
    loop_->postFromThread(std::move(task));
    return true;
}

void EventLoop::ThreadBinding::release() noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!retained_) return;
    retained_ = false;
    if (loop_ != nullptr) loop_->releaseExternal();
}

// --- scheduling -------------------------------------------------------------

Task& EventLoop::postAtTail() {
    if (microtaskLive_ == microtasks_.size()) {
        // Ring full (live == capacity, including the first post at capacity
        // 0): grow by doubling. Live tasks are re-linearized to the front of
        // the new buffer in FIFO order; dead slots cost nothing to drop, they
        // are empty Tasks. Capacity is a power of two so slot arithmetic in
        // `post`/`drainMicrotasks` is a mask, and it never shrinks.
        const std::size_t newCapacity =
            microtasks_.empty() ? 64 : microtasks_.size() * 2;
        std::vector<Task> grown(newCapacity);
        if (microtaskLive_ != 0) {
            const std::size_t mask = microtasks_.size() - 1;
            for (std::size_t i = 0; i < microtaskLive_; ++i) {
                grown[i] = std::move(microtasks_[(microtaskHead_ + i) & mask]);
            }
        }
        microtasks_ = std::move(grown);
        microtaskHead_ = 0;
    }
    const std::size_t tail =
        (microtaskHead_ + microtaskLive_) & (microtasks_.size() - 1);
    ++microtaskLive_;
    return microtasks_[tail];
}

void EventLoop::post(Task task) { postAtTail() = std::move(task); }

void EventLoop::postResume(std::coroutine_handle<> handle) {
    postAtTail() = Task::fromResume(handle);
}

void EventLoop::postFromThread(Task task) {
    // Count before the element is linkable (see the header note): a
    // concurrent dequeue can therefore never drive the count below the
    // number of owned tasks, and `hasIncoming()` never misses a task whose
    // enqueue is still in flight.
    incomingCount_.fetch_add(1);
    bool linked = false;
    try {
        linked = incomingQueue_->queue.enqueue(std::move(task));
    } catch (...) {
        incomingCount_.fetch_sub(1);
        throw;
    }
    if (!linked) {
        incomingCount_.fetch_sub(1);
        // moodycamel reports allocation failure as `false`; the deque this
        // replaced threw `std::bad_alloc` from push_back, so raise the same
        // type rather than drop the task (collections' Queue does the same).
        throw std::bad_alloc();
    }
    // Coalesce wakeups: only the post that flips wakePending_ false -> true
    // wakes the loop; posts behind it know a wake is already on its way (or
    // the loop will see them via `hasIncoming()` before it blocks - see
    // takeIncoming). The notify fires under `mutex_`: the count was
    // published before this lock is taken, so a waiter either observes
    // `hasIncoming()` under the lock and does not block, or is already
    // blocked (releasing mutex_ atomically) when the notify fires. With a
    // lock-free predicate, notifying without the lock could be lost
    // between the predicate check and the block.
    if (!wakePending_.exchange(true)) {
        ExternalWake wake;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            wake = externalWake_;  // nudge libuv too, if a source is installed
            wakeCv_.notify_all();
        }
        if (wake) wake();  // one uv_async_send per burst, not per post
    }
}

void EventLoop::readyPush(TimerEntry entry) {
    if (readyLive_ == readyTimers_.size()) {
        // Ring full (live == capacity, including the first push at capacity
        // 0): grow by doubling, re-linearizing the live entries to the front
        // of the new buffer in FIFO order (dead slots outside the live range
        // hold empty Tasks and cost nothing to drop). Capacity is a power of
        // two so slot arithmetic in `readyPush`/`readyPopFront`/`cancelTimer`
        // is a mask, and it never shrinks - retained storage is bounded by
        // the peak live count, not by pushes during one pump episode.
        const std::size_t newCapacity =
            readyTimers_.empty() ? 64 : readyTimers_.size() * 2;
        std::vector<TimerEntry> grown(newCapacity);
        if (readyLive_ != 0) {
            const std::size_t mask = readyTimers_.size() - 1;
            for (std::size_t i = 0; i < readyLive_; ++i) {
                grown[i] = std::move(readyTimers_[(readyHead_ + i) & mask]);
            }
        }
        readyTimers_ = std::move(grown);
        readyHead_ = 0;
    }
    const std::size_t tail =
        (readyHead_ + readyLive_) & (readyTimers_.size() - 1);
    readyTimers_[tail] = std::move(entry);
    ++readyLive_;
}

EventLoop::TimerId EventLoop::addTimer(std::int64_t delayMs, Task task) {
    const TimerId id = nextTimerId_++;
    if (delayMs == 0) {
        // Due on the next turn. These deadlines are nondecreasing in insertion
        // order (the clock only moves forward) and every one is due at the next
        // pump, so FIFO order is exactly the (deadline, id) order of the heap.
        // The common `sleep(0)`/`setTimeout(_, 0)` path never touches the heap.
        readyPush(TimerEntry{nowMs(), id, std::move(task)});
        return id;
    }
    // A negative delay keeps its (past) deadline instead of collapsing to
    // "now": a repeating timer re-arms against a fixed schedule and its overdue
    // firings must sort ahead of later-deadlined timers by true deadline, the
    // way `uv__run_timers` heaps them (see `setInterval` below).
    const std::int64_t deadline = nowMs() + delayMs;
    heapPush(TimerEntry{deadline, id, std::move(task)});
    return id;
}

// The absolute-deadline counterpart of `addTimer` (see eventloop.hpp). No
// clock read: the stored deadline is exactly `deadlineMs`.
EventLoop::TimerId EventLoop::addTimerAt(std::int64_t deadlineMs, Task task) {
    const TimerId id = nextTimerId_++;
    heapPush(TimerEntry{deadlineMs, id, std::move(task)});
    return id;
}

bool EventLoop::cancelTimer(TimerId id) {
    if (readyLive_ != 0) {
        // Scan the live range only (dead slots hold empty, reset entries):
        // O(live), exactly as the vector scan was. Erasure is physical, not
        // a tombstone: successors in the live range shift one slot toward
        // the head - the same O(live - offset) moves `vector::erase` did -
        // and the vacated tail slot is reset. A tombstone would instead
        // split "slots spanned" from "timers live", forcing every front
        // peek (`nextDueIsReady`, const) and pop to skip dead slots while
        // keeping the count/capacity arithmetic separate, for no saving:
        // cancels are already O(live) by the scan. The cancelled closure is
        // destroyed by the first shift assignment (or the tail reset when
        // cancelling the last live entry), as `vector::erase` destroyed it.
        const std::size_t mask = readyTimers_.size() - 1;
        for (std::size_t offset = 0; offset < readyLive_; ++offset) {
            if (readyTimers_[(readyHead_ + offset) & mask].id != id) {
                continue;
            }
            for (std::size_t j = offset; j + 1 < readyLive_; ++j) {
                const std::size_t dst = (readyHead_ + j) & mask;
                const std::size_t src = (readyHead_ + j + 1) & mask;
                readyTimers_[dst] = std::move(readyTimers_[src]);
            }
            readyTimers_[(readyHead_ + readyLive_ - 1) & mask] = TimerEntry{};
            if (--readyLive_ == 0) {
                readyHead_ = 0;
            }
            return true;
        }
    }
    return cancelFromHeap(id);
}

// --- timer heap -------------------------------------------------------------

void EventLoop::heapPush(TimerEntry entry) {
    timers_.push_back(std::move(entry));
    if (timerIndex_) {
        // `insert` may allocate a grown slot vector; on bad_alloc drop the
        // whole index and revert to linear-scan cancellation. The heap
        // array itself is valid either way - the index is auxiliary - and
        // the sift dispatch below re-reads `timerIndex_`, so a failed
        // insert sifts unindexed, exactly as the unordered_map version did.
        try {
            timerIndex_->insert(timers_.back().id, timers_.size() - 1);
        } catch (const std::bad_alloc&) {
            timerIndex_.reset();
            largeTimerCancellations_ = 0;
        }
    }
    if (timerIndex_) {
        heapSiftUp<true>(timers_.size() - 1);
    } else {
        heapSiftUp<false>(timers_.size() - 1);
    }
}

// Hole-rotation sifting: the sifting entry is moved out of the heap once
// (one `Task::take`), each ancestor (up) / smaller descendant (down) on the
// sift path is shifted into the hole by a single move-assign (one take per
// level, for heap, inline and resume tasks alike - the swap sift this
// replaces paid three takes per level, or three whole-entry storage copies
// on its memcpy path), and the entry is placed into the final hole (one
// take). Comparisons and child selection are the swap sift's verbatim -
// `timerBefore` ((deadline, id) order) of the entry against each parent, or
// of the smaller child against the entry - evaluated against slots not yet
// shifted, so the sequence of decisions, the final heap, and therefore the
// firing order are identical. The pre-checks preserve the swap sift's
// zero-move no-op when the entry is already in place; without them such a
// sift would pay the extract/place pair for nothing.
//
// Index discipline mirrors the swap sift's two `update`s per level: every
// entry shifted into the hole is updated to its new position immediately
// after its move-assign, and the placed entry is updated once on placement
// (while the hole travels, the extracted entry has no heap slot and its
// index slot still names the origin). Every destination slot here holds an
// empty (moved-from) task - the origin after extraction, each vacated
// parent/child after its shift - so each move-assign's reset is a no-op and
// no unrelated closure is destroyed by a shift. Outside these functions the
// index is exact, as it was after each swap. This allocates nothing
// (`update` is noexcept and non-allocating), so `heapPush`'s bad_alloc
// index-drop and `<false>` re-dispatch are unchanged.
template <bool Indexed>
void EventLoop::heapSiftUp(std::size_t index) {
    if (index == 0) {
        return;
    }
    if (!timerBefore(timers_[index], timers_[(index - 1) / 2])) {
        return;  // not before its parent: already in place, move nothing
    }
    TimerEntry entry = std::move(timers_[index]);
    std::size_t hole = index;
    while (hole > 0) {
        const std::size_t parent = (hole - 1) / 2;
        if (!timerBefore(entry, timers_[parent])) {
            break;
        }
        timers_[hole] = std::move(timers_[parent]);
        if constexpr (Indexed) {
            timerIndex_->update(timers_[hole].id, hole);
        }
        hole = parent;
    }
    timers_[hole] = std::move(entry);
    if constexpr (Indexed) {
        timerIndex_->update(timers_[hole].id, hole);
    }
}

template <bool Indexed>
void EventLoop::heapSiftDown(std::size_t index) {
    const std::size_t size = timers_.size();
    // No-op pre-check, verbatim from the swap sift: the smaller child
    // (right iff it precedes left) against the entry at `index`.
    {
        const std::size_t left = 2 * index + 1;
        if (left >= size) {
            return;
        }
        std::size_t next = left;
        if (left + 1 < size && timerBefore(timers_[left + 1], timers_[left])) {
            next = left + 1;
        }
        if (!timerBefore(timers_[next], timers_[index])) {
            return;  // no child precedes it: already in place, move nothing
        }
    }
    TimerEntry entry = std::move(timers_[index]);
    std::size_t hole = index;
    while (true) {
        const std::size_t left = 2 * hole + 1;
        if (left >= size) {
            break;
        }
        std::size_t next = left;
        const std::size_t right = left + 1;
        if (right < size && timerBefore(timers_[right], timers_[left])) {
            next = right;
        }
        if (!timerBefore(timers_[next], entry)) {
            break;
        }
        timers_[hole] = std::move(timers_[next]);
        if constexpr (Indexed) {
            timerIndex_->update(timers_[hole].id, hole);
        }
        hole = next;
    }
    timers_[hole] = std::move(entry);
    if constexpr (Indexed) {
        timerIndex_->update(timers_[hole].id, hole);
    }
}

template <bool Indexed>
void EventLoop::heapErase(std::size_t index) {
    const std::size_t last = timers_.size() - 1;
    if constexpr (Indexed) timerIndex_->erase(timers_[index].id);
    if (index != last) {
        timers_[index] = std::move(timers_.back());
        if constexpr (Indexed) timerIndex_->update(timers_[index].id, index);
    }
    timers_.pop_back();
    if (timers_.empty()) {
        if constexpr (Indexed) timerIndex_.reset();
        largeTimerCancellations_ = 0;
    } else if (index != last) {
        if (index != 0 && timerBefore(timers_[index], timers_[(index - 1) / 2])) {
            heapSiftUp<Indexed>(index);
        } else {
            heapSiftDown<Indexed>(index);
        }
    }
}

bool EventLoop::cancelFromHeap(TimerId id) {
    // Avoid a hash table for normal small queues and for large queues that
    // mostly fire their timers. Build one after repeated large-queue scans.
    constexpr std::size_t kIndexThreshold = 128;
    constexpr unsigned kCancellationsBeforeIndex = 8;
    if (!timerIndex_ && timers_.size() >= kIndexThreshold &&
        largeTimerCancellations_ >= kCancellationsBeforeIndex) {
        try {
            auto index = std::make_unique<TimerIndex>();
            // Sizes the flat table for the whole heap at <= 70% load in one
            // allocation, so the inserts below never trigger a regrow.
            index->reserve(timers_.size());
            for (std::size_t i = 0; i < timers_.size(); ++i) {
                index->insert(timers_[i].id, i);
            }
            timerIndex_ = std::move(index);
        } catch (const std::bad_alloc&) {
            largeTimerCancellations_ = 0;
        }
    }
    if (timerIndex_) {
        std::size_t position = 0;
        if (!timerIndex_->find(id, position)) return false;
        heapErase<true>(position);
        return true;
    }
    if (timers_.size() >= kIndexThreshold) ++largeTimerCancellations_;
    for (std::size_t index = 0; index < timers_.size(); ++index) {
        if (timers_[index].id == id) {
            heapErase<false>(index);
            return true;
        }
    }
    return false;
}

bool EventLoop::nextDueIsReady(std::int64_t now) const noexcept {
    if (readyEmpty()) {
        return false;
    }
    if (timers_.empty() || timers_.front().deadline > now) {
        return true;
    }
    // Equal deadlines fire in insertion order across both containers.
    return timerBefore(readyTimers_[readyHead_], timers_.front());
}

bool EventLoop::popNextDue(std::int64_t now, Task& out) {
    if (nextDueIsReady(now)) {
        out = std::move(readyTimers_[readyHead_].task);
        readyPopFront();
        return true;
    }
    if (!timers_.empty() && timers_.front().deadline <= now) {
        out = std::move(timers_.front().task);
        if (timerIndex_) heapErase<true>(0);
        else heapErase<false>(0);
        return true;
    }
    return false;
}

void EventLoop::setDrainHook(std::function<void()> hook) { drainHook_ = std::move(hook); }

void EventLoop::retainExternal() noexcept {
    // Adding a producer cannot satisfy either wait predicate. Its first
    // post (or the final release without a post) wakes a sleeping loop.
    std::lock_guard<std::mutex> lock(mutex_);
    ++external_;
}

void EventLoop::releaseExternal() noexcept {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (external_ == 0 || --external_ != 0) return;
    }
    wakeCv_.notify_all();
}

bool EventLoop::hasExternalWork() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return external_ != 0;
}

void EventLoop::setExternalSource(ExternalPoll poll, ExternalWait waitTurn,
                                  ExternalWake wake) {
    std::lock_guard<std::mutex> lock(mutex_);
    externalPoll_ = std::move(poll);
    externalWait_ = std::move(waitTurn);
    externalWake_ = std::move(wake);
}

// --- driving ----------------------------------------------------------------

void EventLoop::takeIncoming(bool& any) {
    // Drain until the queue reports empty. A producer may be mid-enqueue
    // (counted, not yet linkable) when this observes empty; the reset below
    // plus the `hasIncoming()` predicate guards handle it: that producer
    // either flips wakePending_ itself and wakes us, or its count is
    // visible to the predicate before we block, or its task is picked up
    // by the next pumpReadyTasks pass. Per-producer FIFO order is kept.
    Task task;
    while (incomingQueue_->queue.try_dequeue(task)) {
        incomingCount_.fetch_sub(1);
        readyTasks_.push_back(std::move(task));
        any = true;
    }
    wakePending_.store(false);
}

std::size_t EventLoop::drainMicrotasks() {
    std::size_t drained = 0;
    while (microtaskLive_ != 0) {
        // Pop before invoking: the closure now lives in `task` (and is
        // destroyed with it after the call), its ring slot is an empty Task
        // ready for reuse, and no slot index or pointer is held across
        // `task()`. A task may therefore `post` (reusing/wrapping slots or
        // growing the ring) or even drain re-entrantly without disturbing
        // this loop, which re-reads head/live/capacity on every iteration.
        // FIFO order is unchanged: posts during the call go to the tail,
        // behind every task that was already pending. Resume entries are
        // covered too: the local task holds the copied handle, the sentinel
        // invoke copies it out before resume(), and the popped slot is
        // already an empty Task.
        const std::size_t mask = microtasks_.size() - 1;
        Task task = std::move(microtasks_[microtaskHead_]);
        microtaskHead_ = (microtaskHead_ + 1) & mask;
        --microtaskLive_;
        task();
        ++drained;
    }
    // Keep the storage at its peak-live capacity for reuse (see the header
    // note); resetting the head to 0 is only a normalization when empty.
    microtaskHead_ = 0;
    return drained;
}

bool EventLoop::runOnce() {
    bool didWork = false;

    if (drainMicrotasks() > 0) {
        didWork = true;
    }

    bool incoming = false;
    takeIncoming(incoming);
    if (incoming) {
        didWork = true;
    }

    if (readyTasks_.size() == 1) {
        Task task = std::move(readyTasks_.front());
        readyTasks_.pop_front();
        task();
        didWork = true;
    } else if (!readyTasks_.empty()) {
        std::deque<Task> batch;
        batch.swap(readyTasks_);
        while (!batch.empty()) {
            Task task = std::move(batch.front());
            batch.pop_front();
            task();
        }
        didWork = true;
    }

    const std::int64_t now = nowMs();
    std::vector<Task> due;
    Task task;
    while (popNextDue(now, task)) {
        due.push_back(std::move(task));
    }
    for (Task& ready : due) {
        ready();
        didWork = true;
    }

    if (drainMicrotasks() > 0) {
        didWork = true;
    }
    due.clear();
    CycleCollector::collectAtSafePoint();
    return didWork;
}

std::size_t EventLoop::pending() const noexcept {
    std::size_t queued = incomingCount_.load();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        queued += external_;
    }
    return microtaskLive_ + readyTasks_.size() + readyLive_ + timers_.size() +
           queued;
}

std::size_t EventLoop::microtaskCount() const noexcept {
    return microtaskLive_;
}

std::int64_t EventLoop::nowMs() noexcept {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void EventLoop::stop() noexcept {
    // Publish + notify under `mutex_` (like postFromThread) so the wake
    // cannot be lost between a waiter's predicate check and its block.
    std::lock_guard<std::mutex> lock(mutex_);
    stopped_.store(true);
    wakeCv_.notify_all();
}

bool EventLoop::pumpReadyTasks(CycleCollector* const& cycles) {
    bool incoming = false;
    takeIncoming(incoming);
    if (readyTasks_.empty()) {
        return false;
    }
    // A single cross-thread reply needs no temporary deque. Detach it
    // before invocation so nested pumps still see an empty ready queue.
    if (readyTasks_.size() == 1) {
        {
            Task task = std::move(readyTasks_.front());
            readyTasks_.pop_front();
            task();
            drainMicrotasks();
        }
        if (cycles) cycles->collect();
        return true;
    }
    std::deque<Task> batch;
    batch.swap(readyTasks_);
    while (!batch.empty()) {
        {
            Task task = std::move(batch.front());
            batch.pop_front();
            task();
            drainMicrotasks();
        }
        if (cycles) cycles->collect();
    }
    return true;
}

bool EventLoop::pumpDueTimers(CycleCollector* const& cycles) {
    bool didWork = false;
    if (readyEmpty() && timers_.empty()) {
        return false;  // popNextDue would fail under any reading; skip the read
    }
    // Re-check "due" after every fired timer, the shape of libuv's
    // `uv__run_timers`: a repeating timer re-armed on its fixed schedule can
    // still be overdue (the loop woke late), and its catch-up firing must
    // happen in this same phase, ahead of later-deadlined timers that are also
    // due (e.g. an `await sleep(...)` that expired while the loop was blocked).
    //
    // `now` is read once here and reused across pops instead of per pop.
    // steady_clock is non-decreasing, so cached <= any later fresh reading.
    // A cached reading selects the same entry as a fresh one whenever it
    // already decides the outcome: ready-only pops are unconditional, a heap
    // head with deadline <= now stays due (and ahead of a ready head it
    // sorts ahead of), and a ready head sorting ahead of the heap head wins
    // at any reading. The one outcome a stale reading could change is a heap
    // head past `now` that sorts ahead of the ready head (or has no ready
    // rival): elapsed time in a callback may have made it due, or made it
    // preempt that ready head, which the stale reading would miss/misorder.
    // So refresh after the callback, microtask drain, task destruction and
    // cycle collection (all of which may take time or mutate the queues;
    // the heads are re-read from the live containers at that point) exactly
    // in that state, and nowhere else. No timer state changes between that
    // check and the next pop: queues are loop-thread confined, and
    // cross-thread posts land in the incoming queue, not the timer queues.
    std::int64_t now = nowMs();
    for (;;) {
        {
            Task task;
            if (!popNextDue(now, task)) break;
            task();
            drainMicrotasks();
        }
        if (cycles) cycles->collect();
        didWork = true;
        if (!timers_.empty() && timers_.front().deadline > now &&
            (readyEmpty() ||
             timerBefore(timers_.front(), readyTimers_[readyHead_]))) {
            now = nowMs();
        }
    }
    return didWork;
}

bool EventLoop::waitForNext(CycleCollector* const& cycles) {
    if (!readyEmpty()) {
        return true;  // zero-delay timers are due now; pump them next turn
    }
    // The nearest runtime timer deadline (unset when there are no timers).
    std::int64_t timerWait = -1;
    if (!timers_.empty()) {
        timerWait = timers_.front().deadline - nowMs();
        if (timerWait <= 0) {
            return true;  // already due; pump it on the next turn
        }
    }

    ExternalPoll poll;
    ExternalWait waitTurn;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        poll = externalPoll_;
        waitTurn = externalWait_;
    }

    if (poll) {
        // A std/network event source is installed: one non-blocking libuv
        // turn. Its callbacks may queue microtasks/timers on this loop.
        poll();
        if (!microtasksEmpty() || !readyTasks_.empty()) {
            return true;  // work arrived: run it on the next turn
        }
        if (cycles) cycles->collect();
    }

    // A paused trial can progress at idle while still giving external
    // callbacks a chance to run on each nonblocking poll above.
    if (cycles && cycles->hasPendingWork()) return true;

    // Never block inside the external source with cross-thread work
    // unadopted: a post that linked after the last drain may have coalesced
    // its wake into an earlier send, so `uv_run` might not wake for it.
    // (`hasIncoming()` is counted before enqueue, so this also covers a
    // post still linking; the next turn's drain adopts it.) The cv waits
    // below need no such guard - their predicates check it under the lock.
    if (hasIncoming()) {
        return true;
    }

    if (waitTurn && hasExternalWork()) {
        // An in-flight fetch, a listening server or an open socket IS pending
        // work (spec §14): block inside the source for one turn, bounded by
        // the nearest runtime timer so a cp3 timer still fires on time.
        waitTurn(timerWait);
        return true;
    }

    if (timerWait >= 0) {
        // Wait for the deadline, or wake early on a cross-thread post.
        std::unique_lock<std::mutex> lock(mutex_);
        wakeCv_.wait_for(lock, std::chrono::milliseconds(timerWait),
                         [this] { return hasIncoming() || stopped_.load(); });
        return true;
    }
    if (hasExternalWork()) {
        // No local work, but a worker is still in flight: wait for it to post its
        // result (or for `stop`). Without this the process would exit before
        // concurrent work completed.
        std::unique_lock<std::mutex> lock(mutex_);
        wakeCv_.wait(lock, [this] {
            return hasIncoming() || stopped_.load() || external_ == 0;
        });
        return true;
    }
    return false;  // nothing queued, no timers, no producers: done
}

void EventLoop::run() {
    if (inRun_) {
        // A nested `run()` would be a codegen bug; just make progress.
        drainMicrotasks();
        return;
    }
    inRun_ = true;
    CycleCollector::Watch cycleWatch;
    CycleCollector* const& cycles = cycleWatch.get();

    while (true) {
        drainMicrotasks();
        if (cycles) cycles->collect();
        if (pumpReadyTasks(cycles)) {
            continue;
        }
        if (stopped_.load()) {
            break;
        }
        if (pumpDueTimers(cycles)) {
            continue;
        }
        if (waitForNext(cycles)) {
            continue;
        }
        break;
    }

    drainMicrotasks();
    inRun_ = false;

    if (drainHook_) {
        drainHook_();
    }
}

// --- the per-thread loop ----------------------------------------------------

EventLoop& currentLoop() {
    // The loop is intentionally leaked: it is process-lived, one per thread, and
    // a `thread_local` *destructor* here is unsafe. A detached `worker` thread is
    // still tearing down its own loop while the process/other threads run, and
    // MinGW's TLS-destructor path corrupts the heap in that window (reproduced:
    // a `thread_local EventLoop` with a non-trivial destructor crashes at thread
    // exit). A pointer `thread_local` has no destructor to run, so nothing is
    // torn down at exit; the bounded per-thread allocation is reclaimed when the
    // process (or thread) ends.
    static thread_local EventLoop* loop = new EventLoop();
    return *loop;
}

void runEventLoop() { currentLoop().run(); }

// The timer builtins (`setTimeout`/`setInterval`/`clearTimeout`/
// `clearInterval`) live in timers.cpp.

}  // namespace cp3::runtime

