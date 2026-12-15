// =============================================================================
// src/runtime/include/cp3/core/cycle.hpp - automatic cycle reclamation.
//
// A cycle-capable value is a reference whose target can hold a reference back
// to it. Plain reference counting cannot reclaim such an island: the objects
// keep each other alive and their counts never reach zero.
//
// This runtime reclaims them with Bacon-Rajan's trial deletion. An object
// whose count drops but does not reach zero becomes a suspect. At a loop safe
// point the collector walks the suspects' reachable set and *trials* the
// internal edges away. External owners preserve the objects they can reach.
// The remaining candidates are reclaimed.
//
// This is NOT a tracing collector. There is no whole-heap scan, no
// stop-the-world pause and no background thread: only the suspects are
// visited, only at loop safe points, and only within a per-tick budget.
//
// Acyclic values keep plain reference counting: their control block, their
// layout and their generated code are unchanged. Only a type the compiler
// classified as cycle-capable uses `CycleRef`.
// =============================================================================
#ifndef CP3_CORE_CYCLE_HPP
#define CP3_CORE_CYCLE_HPP

#include <cstddef>
#include <cstdint>
#include <new>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace cp3::runtime {

// The color of a cycle-capable object in the trial-deletion algorithm.
enum class CycleColor : std::uint8_t {
    White = 0,   // not a suspect: plain reference counting
    Gray = 1,    // the trial deletion reached it
    Purple = 2,  // a suspect, buffered on the suspects list
    Black = 3,   // garbage: the collector owns it and frees it
    Live = 4,    // preserved by an external owner or another live object
};

class CycleCollector;
template <class T>
class CycleRef;
template <class T>
class CycleWeakRef;

// Thread-local collector state, declared inline here (one instance per thread
// program-wide) so the hot paths in `CycleRef::release` and
// `collectAtSafePoint` can reach the suspects list without an extern call
// into cycle.cpp. `activeCollector`/`activeWatch` are the loop-activation
// pair (see `CycleCollector::Watch`); `currentCollector` caches `&current()`
// (set by `current()` on first use, cleared by `~CycleCollector`) so the
// inline suspect path provably links onto the same collector `suspect()`
// would use.
namespace detail {
inline thread_local CycleCollector* activeCollector = nullptr;
inline thread_local CycleCollector** activeWatch = nullptr;
inline thread_local CycleCollector* currentCollector = nullptr;
}  // namespace detail

// The type-erased control block of a cycle-capable object. It lives in the
// same allocation as the object, so one allocation carries the value and its
// bookkeeping.
struct CycleControl {
    std::size_t owners = 1;       // the strong references
    std::size_t trial = 0;        // the trial-deletion count
    std::size_t weak = 0;         // the weak observers
    CycleColor color = CycleColor::White;
    bool buffered = false;        // linked on the suspects list
    bool expired = false;         // the object was collected
    bool valueDestroyed = false;  // the object is gone, the block remains
    // Use the padding before the intrusive links for the runtime type stamp.
    std::uint32_t typeId = 0;
    CycleControl* next = nullptr; // the intrusive suspects link
    CycleControl** previousLink = nullptr;
    virtual ~CycleControl() = default;

    // The strong edges of the object, for the trial deletion. The generated
    // class implements this through its cp3_cycle_visit method.
    virtual void visitChildren(CycleCollector& collector) = 0;

    // Destroys the object but keeps the block: a weak observer may still
    // hold it, and its read must answer `undefined`.
    virtual void destroyValue() = 0;

    // Destroys the block (the contained object if still present, then the
    // block itself) and returns its storage to the per-type pool. This is
    // the pooled spelling of `delete` on a control block: every release
    // path goes through here so the concrete type's pool is reused.
    virtual void destroyAndRelease() noexcept = 0;
};

// The block already dispatches visitChildren and destroyValue to the exact
// T. Generated objects need only a back-link for self references. Keep the
// virtual base below for existing runtime clients with overriding visitors.
struct CycleInstance {
    CycleControl* cp3_cycle_control_ = nullptr;
};

class CycleObject {
public:
    // The runtime type stamp (`instanceof` compares it with the ids of the
    // target class and its known descendants).
    std::uint32_t cp3_type_id = 0;
    // The back-link to this object's control block. Set by the generated
    // struct's control block at construction time; null only for objects
    // already collected.
    CycleControl* cp3_cycle_control_ = nullptr;

    virtual ~CycleObject() = default;
    virtual void cp3_cycle_visit(CycleCollector& collector) = 0;
};

// The per-loop collector state. One collector per event loop: the state is
// thread-local, and the loop that owns the thread owns the collector. There
// are no locks and no atomics in the collector.
class CycleCollector {
public:
    ~CycleCollector();

    // The budget of one tick: at most this many objects are visited.
    static constexpr std::size_t kMaxVisitedPerTick = 4096;
    // The suspects list grows past this before a tick is triggered.
    static constexpr std::size_t kSuspectThreshold = 1024;
    // The time budget of one tick, in microseconds.
    static constexpr std::size_t kMaxMicrosPerTick = 200;

    // The collector of the current thread (the current event loop).
    static CycleCollector& current();

    // Inline early-out: with no active collector, or no pending suspects and
    // no paused trial, there is nothing to do. This mirrors the
    // `hasPendingWork()` check `collectBatch()` performed first; only real
    // work pays the out-of-line `collect()` call.
    static void collectAtSafePoint() {
        CycleCollector* collector = detail::activeCollector;
        if (!collector || !collector->hasPendingWork()) return;
        collector->collect();
    }

    // One run of the event loop caches this thread's collector in its stack
    // frame. First use during a callback updates that frame lazily.
    class Watch {
    public:
        Watch() noexcept;
        ~Watch();
        Watch(const Watch&) = delete;
        Watch& operator=(const Watch&) = delete;

        CycleCollector* const& get() const noexcept { return collector_; }

    private:
        CycleCollector* collector_;
        CycleCollector** previous_;
    };

    // Buffers an object whose count dropped but did not reach zero. The
    // object becomes a suspect (purple) and is linked on the suspects list.
    void suspect(CycleControl* control);

    // Inline fast path for `suspect()`: links `control` on `current()`'s
    // suspects list exactly as `suspect()` would (same activation, same
    // head-insertion order), without the extern call. Returns false when
    // `current()` has not been initialized on this thread yet; the caller
    // then falls back to `current().suspect(control)`. An already-buffered
    // control is a no-op in both paths. Keep in sync with `suspect()`.
    static bool trySuspectInline(CycleControl* control) noexcept {
        if (control->buffered) return true;
        CycleCollector* collector = detail::currentCollector;
        if (!collector) return false;
        if (!collector->suspects_ && !collector->trialActive_) {
            detail::activeCollector = collector;
            if (detail::activeWatch) *detail::activeWatch = collector;
        }
        control->buffered = true;
        control->next = collector->suspects_;
        control->previousLink = &collector->suspects_;
        if (collector->suspects_) collector->suspects_->previousLink = &control->next;
        collector->suspects_ = control;
        ++collector->suspectCount_;
        return true;
    }

    void forgetExpired(CycleControl* control) noexcept;
    void invalidateTrial() noexcept;

    // One bounded collection pass. Returns the number of objects freed.
    // The pass is resumable: when the budget runs out, the next call
    // continues where this one stopped.
    std::size_t collect();

    // Drains the suspects list completely (the loop exit).
    std::size_t drain();

    // The number of objects this collector freed.
    std::size_t freedCount() const { return freed_; }
    // The number of suspects waiting for a pass.
    std::size_t suspectCount() const { return suspectCount_; }
    bool hasPendingWork() const { return trialActive_ || suspects_ != nullptr; }

    // The budget of one tick. The runtime test driver lowers it to prove
    // that a budgeted collection resumes where it stopped.
    void setBudget(std::size_t visited, std::size_t micros) {
        maxVisited_ = visited == 0 ? 1 : visited;
        maxMicros_ = micros;
    }

    // One strong edge of an object, visited by the trial deletion. In the
    // marking phase it is a trial decrement; the collector decides what the
    // edge means, so the generated visitor has a single shape.
    template <class T>
    void visitEdge(CycleRef<T>& edge);

private:
    enum class VisitMode : std::uint8_t { Trial, Preserve, Abort };

    // The gray set of the trial in progress.
    void markGray(CycleControl* control);
    void markLive(CycleControl* control);
    void restore();
    void preserveLive();
    std::size_t collectGarbage();
    template <bool Budgeted>
    std::size_t collectBatch();

    CycleControl* suspects_ = nullptr;
    std::size_t suspectCount_ = 0;
    // The trial in progress.
    bool trialActive_ = false;
    VisitMode visitMode_ = VisitMode::Trial;
    std::size_t grayIndex_ = 0;
    std::vector<CycleControl*> gray_;    // the island
    std::vector<CycleControl*> touched_;  // every object with a trial count
    std::size_t visited_ = 0;
    std::size_t freed_ = 0;
    // The budget of one tick.
    std::size_t maxVisited_ = kMaxVisitedPerTick;
    std::size_t maxMicros_ = kMaxMicrosPerTick;
};

namespace detail {

// Pooled storage for control blocks, mirroring RefPoolAllocator in value.hpp:
// each Block specialization owns a bounded thread-local free list, so repeated
// allocate/destroy cycles reuse storage without a global lock. A block freed
// on a thread is cached by that thread (deallocation may run on a different
// thread than allocation), and the cache is keyed by the exact Block type, so
// reuse is always size- and alignment-exact. Blocks beyond the bound are
// returned to the OS. The pool reuses raw memory only: construction is a
// placement new on take and the destructor runs on return, exactly as
// `new`/`delete` did today.
template <class Block>
struct CycleControlPool {
    struct FreeNode { FreeNode* next; };
    static constexpr std::size_t kMaxCachedBytes = 2 * 1024 * 1024;
    static constexpr std::size_t kMaxCachedBlocks =
        sizeof(Block) >= kMaxCachedBytes ? 1 : kMaxCachedBytes / sizeof(Block);

    struct Cache {
        FreeNode* head = nullptr;
        std::size_t size = 0;

        ~Cache() {
            while (head) {
                FreeNode* node = head;
                head = head->next;
                releaseStorage(node);
            }
        }
    };

    static constexpr bool poolable =
        sizeof(Block) >= sizeof(FreeNode) && alignof(Block) >= alignof(FreeNode);

    static Cache& cache() {
        thread_local Cache value;
        return value;
    }

    static void* acquireStorage() {
        if constexpr (alignof(Block) > __STDCPP_DEFAULT_NEW_ALIGNMENT__) {
            return ::operator new(sizeof(Block), std::align_val_t{alignof(Block)});
        } else {
            return ::operator new(sizeof(Block));
        }
    }

    static void releaseStorage(void* ptr) noexcept {
        if constexpr (alignof(Block) > __STDCPP_DEFAULT_NEW_ALIGNMENT__) {
            ::operator delete(ptr, std::align_val_t{alignof(Block)});
        } else {
            ::operator delete(ptr);
        }
    }

public:
    // Raw storage for one Block: a recycled block when the pool is warm,
    // otherwise a fresh aligned allocation. Throws on exhaustion like `new`.
    static void* allocate() {
        if constexpr (poolable) {
            Cache& local = cache();
            if (local.head) {
                FreeNode* node = local.head;
                local.head = node->next;
                --local.size;
                return static_cast<void*>(node);
            }
        }
        return acquireStorage();
    }

    // Returns raw storage (the Block destructor has already run) to the
    // freeing thread's cache, or to the OS once the bound is reached.
    static void deallocate(void* ptr) noexcept {
        if (!ptr) return;
        if constexpr (poolable) {
            Cache& local = cache();
            if (local.size < kMaxCachedBlocks) {
                auto* node = ::new (static_cast<void*>(ptr)) FreeNode{local.head};
                local.head = node;
                ++local.size;
                return;
            }
        }
        releaseStorage(ptr);
    }

    // The pooled `new Block(args...)`: placement-constructs in pooled
    // storage and returns the storage to the pool if construction throws.
    template <class... Args>
    static Block* create(Args&&... args) {
        void* storage = allocate();
        try {
            return ::new (storage) Block(std::forward<Args>(args)...);
        } catch (...) {
            deallocate(storage);
            throw;
        }
    }

    // The pooled `delete`: runs the Block destructor, then recycles the
    // storage on the current thread.
    static void destroyAndRelease(Block* ptr) noexcept {
        if (!ptr) return;
        ptr->~Block();
        deallocate(static_cast<void*>(ptr));
    }
};

}  // namespace detail

// The control block of a cycle-capable object, with the object inside it.
// The object lives in raw inline storage guarded by `valueDestroyed` (in the
// base, beside the counts) instead of an `optional` engagement byte: the
// collector can destroy it while the block survives for a weak observer, and
// the flag is set before `~T` runs, so a re-entrant `destroyValue()` (from
// `~CycleControlOf`, which runs after an explicit `destroyValue()`) cannot
// destroy it twice - `storage_` itself is plain bytes and its teardown
// destroys nothing.
template <class T>
struct CycleControlOf final : CycleControl {
    alignas(alignof(T)) std::byte storage_[sizeof(T)];

    template <class... Args>
    explicit CycleControlOf(std::uint32_t stamp, Args&&... args) {
        T* object = ::new (static_cast<void*>(storage_)) T(
            std::forward<Args>(args)...);
        if constexpr (std::is_base_of_v<CycleInstance, T>) {
            typeId = stamp;
        } else {
            object->cp3_type_id = stamp;
        }
        object->cp3_cycle_control_ = this;
    }

    // The contained object. Callers gate on `valueDestroyed` first: once the
    // flag is set the storage holds no live object.
    T* valuePtr() noexcept {
        return std::launder(reinterpret_cast<T*>(storage_));
    }
    const T* valuePtr() const noexcept {
        return std::launder(reinterpret_cast<const T*>(storage_));
    }

    void visitChildren(CycleCollector& collector) override {
        if (!valueDestroyed) valuePtr()->cp3_cycle_visit(collector);
    }

    void destroyValue() override {
        if (valueDestroyed) return;
        valueDestroyed = true;
        valuePtr()->~T();
    }

    void destroyAndRelease() noexcept override {
        detail::CycleControlPool<CycleControlOf>::destroyAndRelease(this);
    }

    ~CycleControlOf() override { destroyValue(); }
};

// A reference to a cycle-capable object. The handle is a counted pointer
// with the cycle bookkeeping; the object itself is reached through the
// control block.
template <class T>
class CycleRef {
public:
    using element_type = T;

    friend class CycleWeakRef<T>;

    CycleRef() noexcept = default;
    // The control block knows the object lives inside it; generated code
    // builds the handle from the back-pointer on `this`. (Public because
    // generated inline code builds it, not ordinary user code.)
    explicit CycleRef(CycleControl* control) noexcept : control_(control) {
        if (control_) ++control_->owners;
    }

    CycleRef(std::nullptr_t) noexcept {}

    template <class... Args>
    static CycleRef make(std::uint32_t typeId, Args&&... args) {
        CycleRef ref;
        ref.control_ = detail::CycleControlPool<CycleControlOf<T>>::create(
            typeId, std::forward<Args>(args)...);
        return ref;
    }

    CycleRef(const CycleRef& other) noexcept : control_(other.control_) {
        retain();
    }
    CycleRef(CycleRef&& other) noexcept
        : control_(take(other)) {}
    ~CycleRef() { release(); }

    CycleRef& operator=(const CycleRef& other) noexcept {
        if (this == &other) return *this;
        CycleControl* next = other.control_;
        if (next) ++next->owners;
        release();
        control_ = next;
        return *this;
    }
    CycleRef& operator=(CycleRef&& other) noexcept {
        if (this == &other) return *this;
        CycleControl* next = take(other);
        release();
        control_ = next;
        return *this;
    }
    CycleRef& operator=(std::nullptr_t) noexcept {
        release();
        return *this;
    }

    T* get() noexcept {
        if (control_ == nullptr || control_->valueDestroyed) return nullptr;
        return static_cast<CycleControlOf<T>*>(control_)->valuePtr();
    }
    T* get() const noexcept {
        if (control_ == nullptr || control_->valueDestroyed) return nullptr;
        // A const handle does not lock the pointee (shared_ptr semantics):
        // the control block may mark it destroyed, so read it as const here.
        return const_cast<T*>(
            static_cast<const CycleControlOf<T>*>(control_)->valuePtr());
    }
    T& operator*() noexcept { return *get(); }
    T& operator*() const noexcept { return *get(); }
    T* operator->() noexcept { return get(); }
    T* operator->() const noexcept { return get(); }
    explicit operator bool() const noexcept { return control_ != nullptr; }
    std::size_t use_count() const noexcept {
        return control_ ? control_->owners : 0;
    }
    void reset() noexcept { release(); }

    friend bool operator==(const CycleRef& a, std::nullptr_t) noexcept {
        return a.control_ == nullptr;
    }
    friend bool operator==(std::nullptr_t, const CycleRef& b) noexcept {
        return b.control_ == nullptr;
    }
    friend bool operator!=(const CycleRef& a, std::nullptr_t) noexcept {
        return a.control_ != nullptr;
    }
    friend bool operator!=(std::nullptr_t, const CycleRef& b) noexcept {
        return b.control_ != nullptr;
    }
    friend bool operator==(const CycleRef& a, const CycleRef& b) noexcept {
        return a.control_ == b.control_;
    }
    friend bool operator!=(const CycleRef& a, const CycleRef& b) noexcept {
        return a.control_ != b.control_;
    }

    // The control block, for the collector and the weak link.
    CycleControl* control() const noexcept { return control_; }

private:
    static CycleControl* take(CycleRef& from) noexcept {
        CycleControl* control = std::exchange(from.control_, nullptr);
        if (control && control->trial != 0 && control->color != CycleColor::Black) {
            CycleCollector::current().invalidateTrial();
        }
        return control;
    }

    void retain() noexcept {
        if (control_) ++control_->owners;
    }
    void release() noexcept {
        CycleControl* c = control_;
        if (!c) return;
        control_ = nullptr;
        --c->owners;
        // A live suspect is already queued. Only a pending trial needs
        // notification when the count changes without reaching zero.
        if (c->owners != 0 && c->color == CycleColor::Purple && c->trial == 0)
            return;
        finishRelease(c);
    }

    static void finishRelease(CycleControl* c) noexcept {
        // The collector owns black controls until the destruction sweep ends.
        if (c->color == CycleColor::Black) return;
        const bool inTrial = c->color == CycleColor::Gray || c->trial != 0;
        if (inTrial) CycleCollector::current().invalidateTrial();
        if (c->owners == 0) {
            c->destroyValue();
            c->expired = true;
            if (inTrial) {
                // A paused trial still holds pointers to this control. The
                // next pass clears those pointers before freeing it.
                if (!CycleCollector::trySuspectInline(c)) {
                    CycleCollector::current().suspect(c);
                }
                return;
            }
            if (c->buffered) CycleCollector::current().forgetExpired(c);
            if (c->weak == 0 && !c->buffered) {
                c->destroyAndRelease();
            }
            // A budgeted trial can defer unlinking until the next collection.
            return;
        }
        // The object survives the release: it may be part of a cycle.
        if (c->color == CycleColor::White) {
            c->color = CycleColor::Purple;
            if (!CycleCollector::trySuspectInline(c)) {
                CycleCollector::current().suspect(c);
            }
        }
    }

    CycleControl* control_ = nullptr;
};

template <class T>
void CycleCollector::visitEdge(CycleRef<T>& edge) {
    CycleControl* child = edge.control();
    if (child == nullptr) return;
    if (visitMode_ != VisitMode::Trial) {
        if (visitMode_ == VisitMode::Preserve && child->color == CycleColor::Gray)
            markLive(child);
        return;
    }
    if (child->trial == 0) touched_.push_back(child);
    ++child->trial;
    if (child->trial > child->owners) {
        // The counts no longer describe a single graph snapshot.
        visitMode_ = VisitMode::Abort;
        return;
    }
    if (child->trial == child->owners && child->color == CycleColor::White) {
        // Every reference to the child is internal: it is part of the island.
        child->color = CycleColor::Gray;
        markGray(child);
    }
}

// A published handle already points at the control. No object load needed.
template <class T>
    requires std::is_base_of_v<CycleInstance, T>
std::uint32_t classTypeId(const CycleRef<T>& ref) noexcept {
    const auto* control = ref.control();
    return control ? control->typeId : 0;
}

// An instanceof check on 'this' uses a raw pointer. The stamp is still
// zero inside the constructor, before the block installs its back-link.
template <class T>
    requires std::is_base_of_v<CycleInstance, T>
std::uint32_t classTypeId(T* object) noexcept {
    const auto* control = object->cp3_cycle_control_;
    return control ? control->typeId : 0;
}

// A strong self handle from a raw `this` pointer. Generated code uses it to
// return `this` from a method of a cycle-capable class: the raw object knows
// its control block through the back-pointer installed by CycleControlOf<T>.
template <class T>
CycleRef<T> cp3_cycle_self(T& object) {
    return CycleRef<T>{object.cp3_cycle_control_};
}

// A strong read of a cycle-aware weak link: `CycleRef<T>`, or `undefined`
// (nullopt) when the target was collected.
template <class T>
using MaybeCycleRef = std::optional<CycleRef<T>>;

// The cycle-aware allocation: the control block carries the trial-deletion
// bookkeeping, so the object and its count live in one allocation.
template <class T, class... Args>
CycleRef<T> makeCycleRef(std::uint32_t typeId, Args&&... args) {
    return CycleRef<T>::make(typeId, std::forward<Args>(args)...);
}

// A weak link to a cycle-capable object. It does not keep its target alive;
// a read of a collected target answers `undefined`.
template <class T>
class CycleWeakRef {
public:
    CycleWeakRef() noexcept = default;
    CycleWeakRef(std::nullptr_t) noexcept {}
    CycleWeakRef(const CycleRef<T>& strong) noexcept : control_(strong.control_) {
        if (control_) ++control_->weak;
    }

    // The live target, or a null handle when the island was collected.
    CycleRef<T> lock() const noexcept {
        if (control_ == nullptr || control_->expired) {
            return CycleRef<T>{};
        }
        CycleRef<T> strong;
        strong.control_ = control_;
        ++strong.control_->owners;
        return strong;
    }

    CycleWeakRef(const CycleWeakRef& other) noexcept
        : control_(other.control_) {
        if (control_) ++control_->weak;
    }
    CycleWeakRef(CycleWeakRef&& other) noexcept
        : control_(std::exchange(other.control_, nullptr)) {}
    ~CycleWeakRef() { release(); }

    CycleWeakRef& operator=(const CycleWeakRef& other) noexcept {
        if (this == &other) return *this;
        retain(other.control_);
        release();
        control_ = other.control_;
        return *this;
    }
    CycleWeakRef& operator=(CycleWeakRef&& other) noexcept {
        if (this == &other) return *this;
        release();
        control_ = std::exchange(other.control_, nullptr);
        return *this;
    }
    CycleWeakRef& operator=(std::nullptr_t) noexcept {
        release();
        return *this;
    }
    // A weak link stores the target's strong handle: the handle is converted
    // (the strong count is not decremented by the store).
    CycleWeakRef& operator=(const CycleRef<T>& strong) noexcept {
        retain(strong.control_);
        release();
        control_ = strong.control_;
        return *this;
    }
    void reset() noexcept { release(); }

    // The weak link can be upgraded to a strong handle while the target is
    // alive; `operator bool` reports the same liveness.
    explicit operator bool() const noexcept {
        return control_ != nullptr && !control_->expired;
    }

private:
    void retain(CycleControl* control) noexcept {
        if (control) ++control->weak;
    }
    void release() noexcept {
        CycleControl* c = control_;
        if (!c) return;
        control_ = nullptr;
        if (--c->weak == 0 && c->owners == 0) {
            if (c->buffered || (c->color == CycleColor::Black && !c->expired)) {
                // A queued block or a block being destroyed still belongs
                // to the collector, even when its last observer goes away.
                return;
            }
            c->destroyAndRelease();
        }
    }

    CycleControl* control_ = nullptr;
};

// A strong read of a cycle-aware weak link: `CycleRef<T>`, or `undefined`
// (nullopt) when the target was collected.
template <class T>
MaybeCycleRef<T> readCycleWeak(const CycleWeakRef<T>& link) noexcept {
    if (CycleRef<T> strong = link.lock()) {
        return std::move(strong);
    }
    return std::nullopt;
}

}  // namespace cp3::runtime

#endif  // CP3_CORE_CYCLE_HPP
