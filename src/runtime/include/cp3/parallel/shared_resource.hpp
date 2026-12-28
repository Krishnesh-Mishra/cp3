// =============================================================================
// cp3/parallel/shared_resource.hpp - SharedResourcePhase 0: the native runtime
// registry core.
//
// OWNERSHIP: runtime module. Part of the generated-code ABI for the later
// SharedResource compiler slice (sema/codegen/std registry land there; this
// header is the contract they code against and nothing here depends on them).
//
// -----------------------------------------------------------------------------
// MODEL
// -----------------------------------------------------------------------------
// A shared resource is a native value (a connection, a pool, a device
// handle, ...) that several callers - possibly on several threads/loops -
// must share as ONE instance, created exactly once per identity, and
// destroyed exactly once when the last user lets go.
//
//   * Identity is the triple (packageId, typeId, key). The caller supplies
//     all three (the compiler slice will derive package/type from the
//     declaring unit and the type; the key is the user string). The runtime
//     hashes the triple with SHA-256 (length-prefixed framing, see
//     sharedResourceDigest) and stores ONLY the 32-byte digest as the
//     registry map key. Plaintext triples - the key may carry credentials -
//     are never retained by the registry/entry and never logged: after
//     sharedResourceDigest() returns, this header/cpp keeps no copy of the
//     three strings (the caller's own string_view storage is the caller's).
//   * Different triples are independent entries even when the key strings
//     are equal. The same triple is the same entry: the factory runs exactly
//     once even under concurrent getOrCreate() calls from many threads.
//   * Every entry has a dedicated runtime OWNER THREAD. The factory runs
//     there, the destroyer runs there, and (later slice) native ops dispatch
//     there via postToOwner(). The owner thread owns a leaked EventLoop
//     (currentLoop()'s per-thread leaked pattern, eventloop.hpp) and runs it
//     for the entry's whole life; the entry posts work to it with
//     EventLoop::postFromThread(). The owner thread is detached and exits
//     after the destroy/failure task stops its loop.
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT (for the later compiler slice - exact signatures)
// -----------------------------------------------------------------------------
//   using T = the native value type of the shared resource. T must be
//   copyable (it travels through Promise<T> slots): cp3 handle types and
//   std::shared_ptr<U> are the expected shapes.
//
//   // Sync factory, default destroyer (T's destructor runs on the owner):
//   template <class T, class Factory>
//   ::cp3::runtime::Promise<::cp3::runtime::SharedResourceHandle<T>>
//   ::cp3::runtime::getOrCreate(std::string_view packageId,
//                               std::string_view typeId,
//                               std::string_view key, Factory&& factory);
//
//   // Sync or async factory, explicit destroyer:
//   template <class T, class Factory, class Destroyer>
//   ::cp3::runtime::Promise<::cp3::runtime::SharedResourceHandle<T>>
//   ::cp3::runtime::getOrCreate(std::string_view packageId,
//                               std::string_view typeId,
//                               std::string_view key, Factory&& factory,
//                               Destroyer&& destroyer);
//
//   Factory is a nullary callable invoked ONCE on the owner thread:
//     sync  -> returns T                 (T value = factory())
//     async -> returns Promise<T>        (Promise<T> p = factory())
//   An async factory's promise is driven on the owner loop: continuations
//   are attached there, so the factory's own awaits register on the owner
//   loop (they use currentLoop() at creation/await time there). A factory
//   that throws (or whose promise rejects) fails the entry: see below.
//
//   Destroyer takes T& or const T& and may return a Promise. It runs ONCE on
//   the owner thread when the entry is destroyed, just before the stored T
//   is released there. The owner loop waits for settlement, including rejection.
//   A cleanup failure still disposes the resource. Cleanup must eventually settle.
//
//   The returned Promise<SharedResourceHandle<T>> settles on the CALLER's
//   loop (captured at call time), never on the owner thread: the runtime
//   retainExternal()s the caller loop, postFromThread()s a settlement task
//   onto it, fulfils/rejects there (promise settlement is loop-confined,
//   promise_impl.hpp), then releaseExternal()s it. Callers attach handlers
//   as usual; a rejected promise nobody observes before its loop drains is
//   the runtime's standard unhandled-rejection termination (D43).
//
//   SharedResourceHandle<T> (copyable handle; copies alias one acquisition):
//     bool valid() const noexcept;              // acquired and not released
//     explicit operator bool() const noexcept;
//     const T& value() const;                   // precondition: valid()
//     void release() noexcept;                  // idempotent per acquisition
//     bool beginOp() noexcept;                  // pin against destroy
//     void endOp() noexcept;                    // unpin (clamped, no underflow)
//     OpGuard beginOpGuard();                   // RAII pin: guard.end()
//     SharedResourceDigest digest() const;
//     std::thread::id ownerThreadId() const;
//     EventLoop* ownerLoop() const noexcept;
//     bool postToOwner(Task task) const;        // later-slice op dispatch hook
//     const void* identity() const noexcept;    // per-acquisition cell id
//     bool sharesOwnershipWith(const SharedResourceHandle&) const noexcept;
//   Copying a handle aliases the SAME acquisition (the same one reference);
//   destroying the last copy releases it if release() was never called, so
//   both explicit release and scope exit are safe, and double-release of any
//   copies is a no-op. Distinct getOrCreate() calls are distinct handle
//   objects/cells referencing the one entry (identity() differs, the stored
//   T and the digest are the same).
//
//   OpGuard (nested, move-only RAII): end() / destructor unpins exactly
//   once; ownerLoop()/postToOwner() forward for op dispatch while active.
//
// -----------------------------------------------------------------------------
// LIFETIME / REFCOUNTING
// -----------------------------------------------------------------------------
//   * Each getOrCreate() claim increments the entry reference count before
//     the factory runs; on success that reference becomes the delivered
//     handle's. release() (or last-copy destruction) decrements it once.
//   * beginOp()/OpGuard increment a separate in-flight-op count. Destroy
//     runs exactly once when refs == 0 && ops == 0: the transition is taken
//     under the entry mutex, the entry is evicted from the registry first
//     (the next getOrCreate for the triple creates a fresh entry on a fresh
//     owner thread - even while the old destroy task is still queued), the
//     destroyer + T release run as a task on the owner thread, and the
//     owner loop is then stopped and its thread exits.
//   * Factory failure: the entry is evicted, ALL current waiters are
//     rejected with the failure (each on its own loop), their pending
//     references are rolled back, the owner thread exits, and the next
//     getOrCreate retries the factory fresh. No destroyer runs (nothing
//     was created).
//   * The registry mutex is never held while a factory runs (the
//     buffer-pins rule): creation claims under the registry lock, then the
//     factory is posted to the owner thread lock-free. A factory that
//     re-enters getOrCreate() for a DIFFERENT triple from the owner thread
//     works (it becomes an ordinary waiter on that other entry; an async
//     factory may await it - the await suspends on the owner loop). A
//     factory that re-enters for the SAME triple on the owner thread while
//     the entry is still Creating is detected cheaply (caller thread id ==
//     owner thread id) and that inner call is rejected immediately - it can
//     never deadlock waiting for itself. A same-triple call from any other
//     thread is an ordinary waiter. A same-digest call asking for a
//     different C++ T than the creator's is likewise rejected (defense in
//     depth; the compiler-supplied typeId already separates them).
//
// -----------------------------------------------------------------------------
// LOOP DEATH - what exists, what is deferred, and why
// -----------------------------------------------------------------------------
// There is NO general loop-death hook in this runtime: EventLoop has no
// thread-exit notification (worker.hpp's workerExiting()/terminate() is
// WorkerChannel-private wiring for a worker thread's own channel, not a
// loop registry), and currentLoop() is deliberately a leaked per-thread
// loop with no thread_local destructor (see eventloop.cpp: a TLS
// destructor there is unsafe on MinGW). Adding a hook in this slice would
// mean a new thread-exit registry keyed by loop plus TLS teardown in the
// hottest header - not justifiable here, so handle/loop-death is handled
// as follows, precisely:
//
//   * Posting a completion to a caller loop whose thread has exited is
//     MEMORY-SAFE: the loop object is leaked (never freed), its incoming
//     lock-free queue stays valid, and postFromThread() simply enqueues a
//     task nobody will ever run. The promise then never settles and the
//     retainExternal() count on that dead loop is never released - both
//     harmless because the loop (and its queues) are process-lived leaks.
//   * A waiter whose loop dies before settlement therefore loses its
//     promise (it never settles); its pending reference is rolled back only
//     when the entry itself settles (publish releases the waiter into a
//     posted task on the dead loop). A Ready entry is never destroyed by a
//     dead waiter's handle: the handle is delivered to the dead loop's
//     queue and sits there, keeping the reference - the resource lives
//     until process exit unless some live copy is released.
//   * A holder that drops its handle copies (scope exit on a live thread)
//     releases normally from any thread. A holder whose THREAD exits
//     without dropping/releasing its handles leaks those references until
//     process exit: nothing in the runtime can distinguish "thread exited
//     still holding" from "handle stored for later use on another thread"
//     (handles legitimately migrate across threads), so auto-release on
//     thread exit is deferred to a future loop-death mechanism. This is
//     the documented limitation; the later compiler slice must arrange
//     cp3-level handle release on scope exit (as RAII escaping handles
//     already do elsewhere), not rely on thread exit.
// =============================================================================
#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <typeindex>
#include <utility>
#include <vector>

#include "cp3/async/eventloop.hpp"
#include "cp3/async/promise.hpp"
#include "cp3/core/error.hpp"

namespace cp3::runtime {

// -----------------------------------------------------------------------------
// SharedResourceDigest - the only identity the registry retains.
// -----------------------------------------------------------------------------
struct SharedResourceDigest {
    std::array<std::uint8_t, 32> bytes{};

    bool operator==(const SharedResourceDigest&) const noexcept = default;
    bool operator!=(const SharedResourceDigest&) const noexcept = default;
};

struct SharedResourceDigestHash {
    std::size_t operator()(const SharedResourceDigest& digest) const noexcept {
        // FNV-1a style fold over the digest bytes: map quality only, never
        // correctness (equality is the full 32-byte compare).
        std::uint64_t h = 14695981039346656037ull;
        for (std::uint8_t b : digest.bytes) {
            h ^= b;
            h *= 1099511628211ull;
        }
        return static_cast<std::size_t>(h ^ (h >> 32));
    }
};

// SHA-256 over a domain separator plus the three fields, each length-prefixed
// (8-byte little-endian length + raw bytes), so ("ab","c","") style boundary
// collisions cannot occur. Stores nothing: the result is the only output.
SharedResourceDigest sharedResourceDigest(std::string_view packageId,
                                          std::string_view typeId,
                                          std::string_view key);

namespace detail {

// Raw one-shot SHA-256 (defined in shared_resource.cpp, no external crypto
// dependency - std/crypto's libsodium path stays out of the core runtime).
// Exposed for the framing above and so tests can pin the FIPS 180-4 vectors.
std::array<std::uint8_t, 32> sharedResourceSha256(std::string_view data);

// The framed triple hash behind ::cp3::runtime::sharedResourceDigest.
SharedResourceDigest sharedResourceDigestFromParts(std::string_view packageId,
                                                   std::string_view typeId,
                                                   std::string_view key);

// -----------------------------------------------------------------------------
// SharedResourceEntry - one registry entry (detail; handles and the template
// layer below are the public surface). All state transitions are spelled out
// in the header comment above; the implementation is shared_resource.cpp.
// Locking: registry mutex -> entry mutex is the only nest order, and neither
// is held while posting settlements, running factories, or running
// destroyers.
// -----------------------------------------------------------------------------
struct SharedResourceClaim;

using OwnerCleanup = std::function<void(std::function<void()>)>;

class SharedResourceEntry : public std::enable_shared_from_this<SharedResourceEntry> {
public:
    enum class State { Creating, Ready, Failed, Destroying, Destroyed };

    // A pending getOrCreate() claim. `settle` runs ONLY on `loop`'s thread,
    // inside a task posted with postFromThread (see postSharedResourceSettlement).
    using SettleFn =
        std::function<void(bool ok, const std::shared_ptr<void>& valueBox,
                           const Thrown& reason)>;
    struct Waiter {
        EventLoop* loop = nullptr;
        SettleFn settle;
    };

    SharedResourceEntry(SharedResourceDigest digest, std::type_index type);
    ~SharedResourceEntry();

    SharedResourceEntry(const SharedResourceEntry&) = delete;
    SharedResourceEntry& operator=(const SharedResourceEntry&) = delete;

    const SharedResourceDigest& digest() const noexcept { return digest_; }
    std::type_index type() const noexcept { return type_; }
    State state() const noexcept { return state_.load(std::memory_order_acquire); }
    EventLoop* ownerLoop() const noexcept {
        return ownerLoop_.load(std::memory_order_acquire);
    }
    std::thread::id ownerThreadId() const {
        std::lock_guard<std::mutex> lock(mu_);
        return ownerThreadId_;
    }
    std::uint64_t referenceCount() const noexcept {
        std::lock_guard<std::mutex> lock(mu_);
        return refs_;
    }
    std::uint64_t inFlightOpCount() const noexcept {
        std::lock_guard<std::mutex> lock(mu_);
        return ops_;
    }

    // Owner-thread lifecycle (detail-internal; shared_resource.cpp drives):
    void runOwnerLoop();  // runs on the owner thread: publish loop, run, exit
    void runDestroyOnOwner() noexcept;
    void shutdownOwnerLoop() noexcept;
    void waitForOwnerStarted();

private:
    friend SharedResourceClaim claimSharedResource(const SharedResourceDigest&,
                                                   std::type_index, EventLoop*,
                                                   Waiter);
    friend void publishSharedResourceSuccess(const std::shared_ptr<SharedResourceEntry>&,
                                             std::shared_ptr<void>,
                                             OwnerCleanup) noexcept;
    friend void publishSharedResourceFailure(const std::shared_ptr<SharedResourceEntry>&,
                                             Thrown) noexcept;
    friend void spawnSharedResourceOwner(const std::shared_ptr<SharedResourceEntry>&);
    friend void releaseSharedResourceHandle(const std::shared_ptr<SharedResourceEntry>&) noexcept;
    friend bool beginSharedResourceOp(const std::shared_ptr<SharedResourceEntry>&) noexcept;
    friend void endSharedResourceOp(const std::shared_ptr<SharedResourceEntry>&) noexcept;

    // Precondition: mu_ held. Marks Destroying exactly once when the entry
    // is Ready with no references and no in-flight ops left.
    bool tryMarkDestroyingLocked() noexcept;

    SharedResourceDigest digest_;
    std::type_index type_;

    mutable std::mutex mu_;
    std::atomic<State> state_{State::Creating};
    std::uint64_t refs_ = 0;  // pending + live handle acquisitions (under mu_)
    std::uint64_t ops_ = 0;   // in-flight op pins (under mu_)
    std::vector<Waiter> waiters_;  // while Creating (under mu_)
    // Erased shared_ptr<T>-in-a-heap-box (see publishTypedSuccess in this
    // header) and the owner-thread destroy closure; both are set under mu_
    // at publish and moved out under mu_ by the destroy task.
    std::shared_ptr<void> erasedValue_;
    OwnerCleanup destroyer_;
    bool destroyScheduled_ = false;  // under mu_

    std::atomic<EventLoop*> ownerLoop_{nullptr};
    std::thread::id ownerThreadId_{};  // under mu_
    bool ownerStarted_ = false;        // under mu_
    std::condition_variable ownerStartedCv_;
    bool ownerShutdownDone_ = false;  // under mu_
};

struct SharedResourceClaim {
    enum class Outcome { Creator, JoinedCreating, JoinedReady, Rejected };
    Outcome outcome = Outcome::Rejected;
    std::shared_ptr<SharedResourceEntry> entry;
    std::shared_ptr<void> readyValue;  // JoinedReady only
    Thrown rejectReason;               // Rejected only
};

// Claim one reference on the entry for `digest` (creating it if absent) and,
// for Creator/JoinedCreating, register `waiter` atomically with the claim so
// a concurrent publish cannot lose it. `waiter.loop` must already be retained
// by the caller (retainExternal); settlement - whenever it happens - is the
// retain's release point. Throws only on allocation failure (registry/entry
// construction); the caller then releases its retain.
SharedResourceClaim claimSharedResource(const SharedResourceDigest& digest,
                                        std::type_index type, EventLoop* callerLoop,
                                        SharedResourceEntry::Waiter waiter);

// Post `settle` onto `loop` (postFromThread): the settle runs there, then the
// loop's external retain is released. Never settles from a foreign thread.
// noexcept: a failed post (bad_alloc) releases the retain and drops the
// settlement rather than throwing into a publisher's fan-out.
void postSharedResourceSettlement(EventLoop* loop, SharedResourceEntry::SettleFn settle,
                                  bool ok, std::shared_ptr<void> valueBox,
                                  Thrown reason) noexcept;

// Publish a created value (owner thread): Creating -> Ready, fan out to all
// waiters. A second publish is a no-op.
void publishSharedResourceSuccess(const std::shared_ptr<SharedResourceEntry>& entry,
                                  std::shared_ptr<void> erasedValue,
                                  OwnerCleanup destroyer) noexcept;

// Publish a factory failure (owner thread): Creating -> Failed, evict, fan
// out rejections, roll waiter references back, shut the owner loop down.
// No-op unless still Creating.
void publishSharedResourceFailure(const std::shared_ptr<SharedResourceEntry>& entry,
                                  Thrown reason) noexcept;

// Spawn the detached owner thread and block until it has published its loop
// and thread id. Throws if std::thread creation fails (caller publishes the
// failure; waiters are then rejected through the normal fan-out).
void spawnSharedResourceOwner(const std::shared_ptr<SharedResourceEntry>& entry);

// Queue `task` on the owner loop. False when there is no owner loop (cannot
// happen after a successful spawn) or the post failed.
bool postToSharedResourceOwner(const std::shared_ptr<SharedResourceEntry>& entry,
                               Task task) noexcept;

// One handle reference returned; schedules owner-thread destroy at zero.
void releaseSharedResourceHandle(const std::shared_ptr<SharedResourceEntry>& entry) noexcept;

// In-flight op pin/unpin. begin fails (false) unless Ready; end clamps at 0
// and schedules destroy when the last pin meets zero references.
bool beginSharedResourceOp(const std::shared_ptr<SharedResourceEntry>& entry) noexcept;
void endSharedResourceOp(const std::shared_ptr<SharedResourceEntry>& entry) noexcept;

// Live registry entries (diagnostics/tests).
std::size_t sharedResourceRegistrySize() noexcept;

}  // namespace detail

// -----------------------------------------------------------------------------
// SharedResourceHandle<T> - the per-caller handle returned by getOrCreate().
// -----------------------------------------------------------------------------
template <class T>
class SharedResourceHandle {
    struct Cell {
        Cell(std::shared_ptr<detail::SharedResourceEntry> entry,
             std::shared_ptr<T> value)
            : entry_(std::move(entry)), value_(std::move(value)) {}
        ~Cell() { releaseOnce(); }

        Cell(const Cell&) = delete;
        Cell& operator=(const Cell&) = delete;

        // Exactly-once release of this acquisition's one reference, from
        // whichever thread drops/releases it; the entry core then runs the
        // destroy on the owner thread. Safe to call concurrently.
        void releaseOnce() noexcept {
            if (released_.exchange(true, std::memory_order_acq_rel)) {
                return;
            }
            std::shared_ptr<detail::SharedResourceEntry> entry;
            {
                std::lock_guard<std::mutex> lock(mu_);
                entry = std::move(entry_);
                value_.reset();
            }
            if (entry) {
                detail::releaseSharedResourceHandle(entry);
            }
        }

        mutable std::mutex mu_;
        std::shared_ptr<detail::SharedResourceEntry> entry_;  // under mu_
        std::shared_ptr<T> value_;                            // under mu_
        std::atomic<bool> released_{false};
    };

public:
    // Move-only RAII in-flight-op pin (see beginOpGuard()).
    class OpGuard {
    public:
        OpGuard() noexcept = default;
        explicit OpGuard(std::shared_ptr<detail::SharedResourceEntry> entry) noexcept
            : entry_(std::move(entry)), active_(entry_ != nullptr) {}

        ~OpGuard() { end(); }

        OpGuard(const OpGuard&) = delete;
        OpGuard& operator=(const OpGuard&) = delete;
        OpGuard(OpGuard&& other) noexcept
            : entry_(std::move(other.entry_)), active_(other.active_) {
            other.active_ = false;
        }
        OpGuard& operator=(OpGuard&& other) noexcept {
            if (this != &other) {
                end();
                entry_ = std::move(other.entry_);
                active_ = other.active_;
                other.active_ = false;
            }
            return *this;
        }

        void end() noexcept {
            if (!active_) {
                return;
            }
            active_ = false;
            auto entry = std::move(entry_);
            entry_.reset();
            if (entry) {
                detail::endSharedResourceOp(entry);
            }
        }
        bool active() const noexcept { return active_; }
        explicit operator bool() const noexcept { return active_; }

        EventLoop* ownerLoop() const noexcept {
            return entry_ ? entry_->ownerLoop() : nullptr;
        }
        bool postToOwner(Task task) const noexcept {
            return entry_ && detail::postToSharedResourceOwner(entry_, std::move(task));
        }

    private:
        std::shared_ptr<detail::SharedResourceEntry> entry_;
        bool active_ = false;
    };

    SharedResourceHandle() noexcept = default;
    // Runtime construction (getOrCreate's settlement); user code receives
    // handles, it does not mint them.
    SharedResourceHandle(std::shared_ptr<detail::SharedResourceEntry> entry,
                         std::shared_ptr<T> value)
        : cell_(entry && value
                    ? std::make_shared<Cell>(std::move(entry), std::move(value))
                    : nullptr) {}

    // Copies alias the one acquisition (see header comment). Destroying the
    // last copy releases the acquisition if release() was never called.
    SharedResourceHandle(const SharedResourceHandle&) = default;
    SharedResourceHandle& operator=(const SharedResourceHandle&) = default;
    SharedResourceHandle(SharedResourceHandle&&) noexcept = default;
    SharedResourceHandle& operator=(SharedResourceHandle&&) noexcept = default;
    ~SharedResourceHandle() = default;

    bool valid() const noexcept {
        return cell_ && !cell_->released_.load(std::memory_order_acquire);
    }
    explicit operator bool() const noexcept { return valid(); }

    void release() noexcept {
        if (cell_) {
            cell_->releaseOnce();
        }
    }

    // The shared value. Precondition: valid(). The reference stays valid
    // while the entry lives (the entry holds its own copy of the value);
    // releasing this handle concurrently with reading through a previously
    // obtained reference is a caller bug, as with any handle type here.
    const T& value() const {
        valueOrThrow();
        std::lock_guard<std::mutex> lock(cell_->mu_);
        if (cell_->released_.load(std::memory_order_acquire) || !cell_->value_) {
            throw std::logic_error("cp3 shared_resource: value() on released handle");
        }
        return *cell_->value_;
    }

    bool beginOp() noexcept {
        auto entry = entrySnapshot();
        return entry && detail::beginSharedResourceOp(entry);
    }
    void endOp() noexcept {
        auto entry = entrySnapshot();
        if (entry) {
            detail::endSharedResourceOp(entry);
        }
    }
    OpGuard beginOpGuard() {
        auto entry = entrySnapshot();
        if (!entry || !detail::beginSharedResourceOp(entry)) {
            return OpGuard{};
        }
        return OpGuard(std::move(entry));
    }

    // Generated calls take one coherent snapshot. The box keeps the value
    // alive even if another alias releases this cell while we pin the entry.
    // Never take the entry mutex or run user code under the cell mutex.
    std::pair<std::shared_ptr<const T>, OpGuard> beginDispatch() const {
        valueOrThrow();
        std::shared_ptr<detail::SharedResourceEntry> entry;
        std::shared_ptr<const T> box;
        {
            std::lock_guard<std::mutex> lock(cell_->mu_);
            if (cell_->released_.load(std::memory_order_acquire) || !cell_->value_) {
                throw std::logic_error("cp3 shared_resource: value() on released handle");
            }
            entry = cell_->entry_;
            box = cell_->value_;
        }
        if (!entry || !detail::beginSharedResourceOp(entry)) {
            throw std::logic_error("cp3 shared_resource: method call on a released handle");
        }
        return {std::move(box), OpGuard(std::move(entry))};
    }

    // The task owns the guard that pins this owner. Argument evaluation can
    // release an alias, so check again just before posting. Construct the task
    // before retaining the caller: a throwing capture must not strand a loop.
    bool postPinnedCall(EventLoop* owner, EventLoop& caller, Task task) const noexcept {
        if (!owner || !valid()) return false;
        caller.retainExternal();
        try {
            owner->postFromThread(std::move(task));
            return true;
        } catch (...) {
            caller.releaseExternal();
            return false;
        }
    }

    SharedResourceDigest digest() const {
        auto entry = entryOrThrow();
        return entry->digest();
    }
    std::thread::id ownerThreadId() const {
        auto entry = entryOrThrow();
        return entry->ownerThreadId();
    }
    EventLoop* ownerLoop() const noexcept {
        auto entry = entrySnapshot();
        return entry ? entry->ownerLoop() : nullptr;
    }
    bool postToOwner(Task task) const noexcept {
        auto entry = entrySnapshot();
        return entry && detail::postToSharedResourceOwner(entry, std::move(task));
    }

    const void* identity() const noexcept { return cell_.get(); }
    bool sharesOwnershipWith(const SharedResourceHandle& other) const noexcept {
        return cell_ && cell_ == other.cell_;
    }

private:
    void valueOrThrow() const {
        if (!valid()) {
            throw std::logic_error("cp3 shared_resource: value() on invalid handle");
        }
    }
    std::shared_ptr<detail::SharedResourceEntry> entrySnapshot() const noexcept {
        if (!cell_ || cell_->released_.load(std::memory_order_acquire)) {
            return nullptr;
        }
        std::lock_guard<std::mutex> lock(cell_->mu_);
        return cell_->entry_;
    }
    std::shared_ptr<detail::SharedResourceEntry> entryOrThrow() const {
        auto entry = entrySnapshot();
        if (!entry) {
            throw std::logic_error("cp3 shared_resource: use of released handle");
        }
        return entry;
    }

    std::shared_ptr<Cell> cell_;
};

namespace detail {

// Observe the owner's promise exactly once. Keeping the operation guard in
// the continuation pins the resource until either outcome has been posted.
// Only the value or rejection crosses threads, never the owner's promise.
template <class T, class U, class Guard>
void forwardSharedResourceResult(Promise<T> source, Promise<U> reply,
                                 EventLoop* caller, Guard guard) {
    addSettledContinuation(source, [source, reply = std::move(reply), caller,
                                    guard = std::move(guard)]() mutable {
        if (source.rejected()) {
            caller->postFromThread([reply = std::move(reply), caller,
                                    reason = source.reason()]() mutable {
                reply.rejectWith(std::move(reason));
                caller->releaseExternal();
            });
        } else if constexpr (std::is_void_v<U> || std::is_same_v<U, Undefined>) {
            caller->postFromThread([reply = std::move(reply), caller]() mutable {
                if constexpr (std::is_void_v<U>) reply.fulfill();
                else reply.fulfill(undefined);
                caller->releaseExternal();
            });
        } else {
            caller->postFromThread([reply = std::move(reply), caller,
                                    value = source.value()]() mutable {
                reply.fulfill(std::move(value));
                caller->releaseExternal();
            });
        }
    });
}

// Wrap a typed value + destroyer into the core publish call. The erased box
// holds a shared_ptr<T> heap object; the destroy closure captures another
// copy of that same shared_ptr<T>, so T's release happens on the owner
// thread (inside the destroyer call, or when the entry's box is reset).
template <class T, class Destroyer>
void publishTypedSuccess(const std::shared_ptr<SharedResourceEntry>& entry, T value,
                         Destroyer&& destroyer) {
    auto typed = std::make_shared<T>(std::move(value));
    auto erasedBox = std::make_shared<std::shared_ptr<T>>(typed);
    std::shared_ptr<void> erased = erasedBox;
    OwnerCleanup destroyFn =
        [typed, destroyer = std::forward<Destroyer>(destroyer)](std::function<void()> done) mutable {
            using Result = std::decay_t<decltype(destroyer(*typed))>;
            if constexpr (is_promise_v<Result>) {
                auto cleanup = destroyer(*typed);
                cleanup.then([done](const auto&...) { done(); },
                             [done](const Thrown&) { done(); });
            } else {
                destroyer(*typed);
                done();
            }
        };
    publishSharedResourceSuccess(entry, std::move(erased), std::move(destroyFn));
}

// Run the user factory on the owner thread and publish the outcome. Sync
// factories return T; async factories return Promise<T> whose continuation
// is attached here - i.e. on the owner loop, while currentLoop() is the
// owner loop - and publishes when that promise settles there.
template <class T, class Factory, class Destroyer>
void runSharedResourceFactory(const std::shared_ptr<SharedResourceEntry>& entry,
                              Factory&& factory, Destroyer&& destroyer) {
    try {
        auto result = factory();
        using RawResult = std::decay_t<decltype(result)>;
        if constexpr (is_promise_v<RawResult>) {
            static_assert(
                std::is_same_v<std::remove_cvref_t<typename RawResult::value_type>,
                               std::remove_cvref_t<T>>,
                "shared_resource async factory must return Promise<T> for the "
                "getOrCreate<T> value type");
            result.then(
                [entry, destroyer = std::move(destroyer)](const T& v) mutable {
                    try {
                        publishTypedSuccess<T>(entry, v, std::move(destroyer));
                    } catch (...) {
                        publishSharedResourceFailure(
                            entry, Thrown::fromCurrentException());
                    }
                },
                [entry](const Thrown& reason) {
                    publishSharedResourceFailure(entry, reason);
                });
        } else {
            static_assert(std::is_convertible_v<RawResult, T>,
                          "shared_resource sync factory must return T (or a "
                          "type convertible to T) for getOrCreate<T>");
            publishTypedSuccess<T>(entry, T(std::move(result)),
                                   std::move(destroyer));
        }
    } catch (...) {
        publishSharedResourceFailure(entry, Thrown::fromCurrentException());
    }
}

}  // namespace detail

// -----------------------------------------------------------------------------
// getOrCreate - see the CODEGEN CONTRACT in the header comment for the exact
// factory/destroyer shapes. Never blocks the caller loop: the factory runs
// on the new/existing entry's owner thread and settlement is posted back.
// -----------------------------------------------------------------------------
template <class T, class Factory, class Destroyer>
Promise<SharedResourceHandle<T>> getOrCreate(std::string_view packageId,
                                             std::string_view typeId,
                                             std::string_view key, Factory&& factory,
                                             Destroyer&& destroyer) {
    static_assert(!std::is_void_v<T>,
                  "shared_resource value type must not be void");
    using Handle = SharedResourceHandle<T>;
    using Entry = detail::SharedResourceEntry;

    Promise<Handle> result = Promise<Handle>::pending();
    EventLoop& callerLoop = currentLoop();
    const SharedResourceDigest digest =
        sharedResourceDigest(packageId, typeId, key);

    struct SettleState {
        Promise<Handle> promise;
        std::shared_ptr<Entry> entry;
    };
    auto state = std::make_shared<SettleState>();
    state->promise = result;
    // Runs only on the caller loop (core guarantee): fulfil/reject there.
    const typename Entry::SettleFn settle =
        [state](bool ok, const std::shared_ptr<void>& box, const Thrown& reason) {
            if (!ok) {
                state->promise.rejectWith(reason);
                return;
            }
            auto typedBox = std::static_pointer_cast<std::shared_ptr<T>>(box);
            if (!typedBox || !state->entry) {
                state->promise.rejectWith(Thrown::make(
                    std::string("cp3 shared_resource: internal publish error")));
                return;
            }
            Handle handle(state->entry, *typedBox);
            state->promise.fulfill(std::move(handle));
        };

    callerLoop.retainExternal();
    detail::SharedResourceClaim claim;
    try {
        claim = detail::claimSharedResource(
            digest, std::type_index(typeid(T)), &callerLoop,
            typename Entry::Waiter{&callerLoop, settle});
    } catch (...) {
        callerLoop.releaseExternal();
        throw;
    }
    // Safe before any settlement can run on this loop: settlement tasks run
    // on the caller loop thread, which is this thread's own synchronous
    // stack here (or a later run() on this same thread).
    state->entry = claim.entry;

    using Outcome = detail::SharedResourceClaim::Outcome;
    switch (claim.outcome) {
        case Outcome::Rejected:
            detail::postSharedResourceSettlement(&callerLoop, settle, false, nullptr,
                                                  claim.rejectReason);
            return result;
        case Outcome::JoinedReady:
            detail::postSharedResourceSettlement(&callerLoop, settle, true,
                                                  claim.readyValue, Thrown{});
            return result;
        case Outcome::JoinedCreating:
            return result;
        case Outcome::Creator:
            break;
    }

    // Creator: spawn the owner outside every registry/entry lock, then post
    // the factory task to the owner loop. The creator's waiter is already
    // registered (claim), so no publish can be missed.
    try {
        detail::spawnSharedResourceOwner(claim.entry);
    } catch (...) {
        detail::publishSharedResourceFailure(claim.entry,
                                             Thrown::fromCurrentException());
        return result;
    }
    Task factoryTask([entry = claim.entry, factory = std::forward<Factory>(factory),
                      destroyer = std::forward<Destroyer>(destroyer)]() mutable {
        try {
            detail::runSharedResourceFactory<T>(entry, std::move(factory),
                                                std::move(destroyer));
        } catch (...) {
            detail::publishSharedResourceFailure(entry,
                                                 Thrown::fromCurrentException());
        }
    });
    if (!detail::postToSharedResourceOwner(claim.entry, std::move(factoryTask))) {
        detail::publishSharedResourceFailure(
            claim.entry,
            Thrown::make(std::string(
                "cp3 shared_resource: owner loop unavailable")));
    }
    return result;
}

template <class T, class Factory>
Promise<SharedResourceHandle<T>> getOrCreate(std::string_view packageId,
                                             std::string_view typeId,
                                             std::string_view key,
                                             Factory&& factory) {
    // Default destroyer: no explicit close; the stored T is released on the
    // owner thread (its destructor/refcount drop happens there).
    return getOrCreate<T>(packageId, typeId, key, std::forward<Factory>(factory),
                          [](T&) {});
}

}  // namespace cp3::runtime
