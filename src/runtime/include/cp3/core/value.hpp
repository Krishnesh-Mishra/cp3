// =============================================================================
// cp3/core/value.hpp - reference model, shared closure cells, weak links, and the
// structured-clone (deep copy) ABI.
//
// OWNERSHIP: runtime module. This header is the *codegen/runtime contract* for
// cp3's memory model (docs/language-spec/10-memory-management.md and
// 11-reference-cycles-the-weak-keyword.md). Generated C++ obeys it; codegen
// emits these spellings.
//
// The value model (must match cp3/types.hpp):
//   * value types      -> plain C++ values, copied on assignment.
//   * reference types  -> `Ref<T>` = `std::shared_ptr<T>` (spec §10/§12),
//                         heap-allocated, atomically refcounted, handle-copied.
//   * `weak` links     -> `WeakRef<T>` = `std::weak_ptr<T>` (spec §11).
//   * captured `let`/`var` (captured *and* reassigned) -> `Cell<T>`, a shared
//                         refcounted box so the enclosing function and every
//                         closure see the same variable (spec §10 "Closures").
//
// Nothing here allocates on its own except through the constructors/makers.
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <variant>
#include <vector>

#include "cp3/core/array_storage.hpp"
#include "cp3/core/runtime.hpp"

namespace cp3::runtime {

// Attribute spellings for the proven-true cases below (guard shape mirrors
// cp3/core/checked.hpp). GCC counts the implicit `this` as alloc_size
// argument 1, so a member function's first declared parameter is argument
// 2; Clang's member counting is not relied on, so alloc_size is GCC-only.
#if defined(__GNUC__) || defined(__clang__)
#define CP3_VALUE_RETURNS_NONNULL [[gnu::returns_nonnull]]
#else
#define CP3_VALUE_RETURNS_NONNULL
#endif
#if defined(__GNUC__) && !defined(__clang__)
#define CP3_VALUE_ALLOC_COUNT [[gnu::alloc_size(2)]]
#else
#define CP3_VALUE_ALLOC_COUNT
#endif

// Reuse shared_ptr control-block storage after the last owner releases it.
// `allocate_shared` still performs the standard atomic reference counting and
// destroys the object at the right time; only the underlying block allocation
// is pooled. Each allocator specialization has a bounded thread-local free
// list, so repeated allocation/destruction cycles can reuse storage without
// contending on a global lock. A block freed on another thread is cached by
// that thread and remains reusable because the free lists are keyed by the
// exact allocator specialization.
template <class T>
class RefPoolAllocator {
    struct FreeNode { FreeNode* next; };
    static constexpr std::size_t kMaxCachedBytes = 2 * 1024 * 1024;
    static constexpr std::size_t kMaxCachedBlocks =
        sizeof(T) >= kMaxCachedBytes ? 1 : kMaxCachedBytes / sizeof(T);

    struct Cache {
        FreeNode* head = nullptr;
        std::size_t size = 0;

        ~Cache() {
            while (head) {
                FreeNode* node = head;
                head = head->next;
                release(node);
            }
        }
    };

    static constexpr bool poolable =
        sizeof(T) >= sizeof(FreeNode) && alignof(T) >= alignof(FreeNode);

    static Cache& cache() {
        thread_local Cache value;
        return value;
    }

    static void* acquire(std::size_t size) {
        if constexpr (alignof(T) > __STDCPP_DEFAULT_NEW_ALIGNMENT__) {
            return ::operator new(size, std::align_val_t{alignof(T)});
        } else {
            return ::operator new(size);
        }
    }

    static void release(void* ptr) noexcept {
        if constexpr (alignof(T) > __STDCPP_DEFAULT_NEW_ALIGNMENT__) {
            ::operator delete(ptr, std::align_val_t{alignof(T)});
        } else {
            ::operator delete(ptr);
        }
    }

public:
    using value_type = T;

    RefPoolAllocator() noexcept = default;
    template <class U>
    RefPoolAllocator(const RefPoolAllocator<U>&) noexcept {}

    // returns_nonnull + alloc_size(count): every return path is a pooled
    // block (count == 1 only, a sizeof(T) block) or acquire() ->
    // ::operator new, which returns non-null or throws; the overflow path
    // throws bad_array_new_length before any return. The block is always
    // at least count * sizeof(T) (a pooled block reused for count == 1 may
    // be larger only if it was released with count == 1 under the allocator
    // contract). NOT [[gnu::malloc]]: pooled blocks are reused and must be
    // released through deallocate(), never free().
    [[nodiscard]] CP3_VALUE_RETURNS_NONNULL CP3_VALUE_ALLOC_COUNT
    T* allocate(std::size_t count) {
        if (count == 1) {
            if constexpr (poolable) {
                Cache& local = cache();
                if (local.head) {
                    FreeNode* node = local.head;
                    local.head = node->next;
                    --local.size;
                    return reinterpret_cast<T*>(node);
                }
            }
        }
        if (count > std::numeric_limits<std::size_t>::max() / sizeof(T)) {
            throw std::bad_array_new_length();
        }
        return static_cast<T*>(acquire(count * sizeof(T)));
    }

    void deallocate(T* ptr, std::size_t count) noexcept {
        if (!ptr) return;
        if (count == 1) {
            if constexpr (poolable) {
                Cache& local = cache();
                if (local.size < kMaxCachedBlocks) {
                    auto* node = ::new (static_cast<void*>(ptr)) FreeNode{local.head};
                    local.head = node;
                    ++local.size;
                    return;
                }
            }
        }
        release(ptr);
    }

    template <class U>
    bool operator==(const RefPoolAllocator<U>&) const noexcept { return true; }
    template <class U>
    bool operator!=(const RefPoolAllocator<U>&) const noexcept { return false; }
};

// Capped variant of `RefPoolAllocator`, for fused promise blocks
// (`cp3/async/promise.hpp`): identical pooling, but each thread-local cache
// retains at most `MaxCachedBlocks` blocks (64 by default, the same cap as
// `CoroutineFramePool`), per allocator instantiation. Blocks beyond the cap
// go straight back to the global operator delete instead of being retained,
// so a burst of fused blocks cannot grow retained storage without bound.
// It is a distinct type (and therefore a distinct cache) from
// `RefPoolAllocator`: a fused block's `allocate_shared` control storage is
// never mixed with `PromiseState` or reference-object blocks pooling under
// `RefPoolAllocator`, whose block sizes differ.
template <class T, std::size_t MaxCachedBlocks = 64>
class CappedRefPoolAllocator {
    struct FreeNode { FreeNode* next; };
    static constexpr std::size_t kMaxCachedBlocks = MaxCachedBlocks;

    struct Cache {
        FreeNode* head = nullptr;
        std::size_t size = 0;

        ~Cache() {
            while (head) {
                FreeNode* node = head;
                head = head->next;
                release(node);
            }
        }
    };

    static constexpr bool poolable =
        sizeof(T) >= sizeof(FreeNode) && alignof(T) >= alignof(FreeNode);

    static Cache& cache() {
        thread_local Cache value;
        return value;
    }

    static void* acquire(std::size_t size) {
        if constexpr (alignof(T) > __STDCPP_DEFAULT_NEW_ALIGNMENT__) {
            return ::operator new(size, std::align_val_t{alignof(T)});
        } else {
            return ::operator new(size);
        }
    }

    static void release(void* ptr) noexcept {
        if constexpr (alignof(T) > __STDCPP_DEFAULT_NEW_ALIGNMENT__) {
            ::operator delete(ptr, std::align_val_t{alignof(T)});
        } else {
            ::operator delete(ptr);
        }
    }

public:
    using value_type = T;

    // `allocate_shared` rebinds the allocator to its internal control-block
    // type; preserve the cap across that rebind.
    template <class U>
    struct rebind {
        using other = CappedRefPoolAllocator<U, MaxCachedBlocks>;
    };

    CappedRefPoolAllocator() noexcept = default;
    template <class U, std::size_t OtherMaxCachedBlocks>
    CappedRefPoolAllocator(
        const CappedRefPoolAllocator<U, OtherMaxCachedBlocks>&) noexcept {}

    [[nodiscard]] CP3_VALUE_RETURNS_NONNULL CP3_VALUE_ALLOC_COUNT
    T* allocate(std::size_t count) {
        if (count == 1) {
            if constexpr (poolable) {
                Cache& local = cache();
                if (local.head) {
                    FreeNode* node = local.head;
                    local.head = node->next;
                    --local.size;
                    return reinterpret_cast<T*>(node);
                }
            }
        }
        if (count > std::numeric_limits<std::size_t>::max() / sizeof(T)) {
            throw std::bad_array_new_length();
        }
        return static_cast<T*>(acquire(count * sizeof(T)));
    }

    void deallocate(T* ptr, std::size_t count) noexcept {
        if (!ptr) return;
        if (count == 1) {
            if constexpr (poolable) {
                Cache& local = cache();
                if (local.size < kMaxCachedBlocks) {
                    auto* node = ::new (static_cast<void*>(ptr)) FreeNode{local.head};
                    local.head = node;
                    ++local.size;
                    return;
                }
            }
        }
        release(ptr);
    }

    template <class U, std::size_t OtherMaxCachedBlocks>
    bool operator==(const CappedRefPoolAllocator<U, OtherMaxCachedBlocks>&) const
        noexcept {
        return true;
    }
    template <class U, std::size_t OtherMaxCachedBlocks>
    bool operator!=(const CappedRefPoolAllocator<U, OtherMaxCachedBlocks>&) const
        noexcept {
        return false;
    }
};

// =============================================================================
// 1. Reference handles
// =============================================================================

// A cp3 reference-type value. `std::shared_ptr` used as-is (spec §12): atomic
// refcounting, no custom smart pointer. Copying a `Ref<T>` copies the handle,
// never the object - the JS sharing behavior spec §8 §10 require.
template <class T>
using Ref = std::shared_ptr<T>;

// Every Ref-ABI class derives from this one type (directly when it has no
// user base, or transitively through it when it does). std::shared_ptr's
// `shared_from_this` only lights up automatically when exactly one
// enable_shared_from_this<> base is in the chain; this canonical base is
// that one. LocalRef-based classes are unaffected (they never widen).
class SharedBase : public std::enable_shared_from_this<SharedBase> {};

// The canonical allocation for a reference-type object. Generated code emits
// `makeRef<Obj>(args...)` for `{ ... }` / class instantiation.
template <class T, class... Args>
Ref<T> makeRef(Args&&... args) {
    return std::allocate_shared<T>(RefPoolAllocator<T>{},
                                   std::forward<Args>(args)...);
}

// Construct a native return value directly in its final storage. This also
// supports objects whose factory returns a value with no copy/move constructor.
template <class T, class Factory>
Ref<T> makeNativeRef(Factory&& factory) {
    struct Owner {
        explicit Owner(Factory& make) : value(make()) {}
        T value;
    };
    auto owner = makeRef<Owner>(factory);
    auto* value = std::addressof(owner->value);
    return Ref<T>(std::move(owner), value);
}

// The allocation used for a user class instance: the class hierarchy carries
// one runtime type stamp, and `instanceof` compares it with the ids of the
// target class and its statically known descendants.
template <class T, class... Args>
Ref<T> makeTypedRef(std::uint32_t typeId, Args&&... args) {
    Ref<T> ref = makeRef<T>(std::forward<Args>(args)...);
    ref->cp3_type_id = typeId;
    return ref;
}

// Empty marker for thread-confined, constructor-only recursive records.
struct ConstructionDag {};

// A reference-counted handle for a compiler-proven thread-confined class.
// It preserves aliasing and destruction semantics while using a plain count;
// the compiler emits it only when no worker/parallel boundary, weak reference,
// inheritance, interface conversion, or exported ABI can expose the handle to
// another thread. Unproven classes continue to use atomic Ref<T>.
template <class T>
class LocalRef {
    struct Control {
        union {
            std::size_t owners = 1;
            Control* nextDead;
        };
        T value;

        template <class... Args>
        explicit Control(Args&&... args)
            : value(std::forward<Args>(args)...) {}
    };

    Control* control_ = nullptr;

    explicit LocalRef(Control* control) noexcept : control_(control) {}

    void retain() noexcept {
        if (control_) ++control_->owners;
    }

    void release() noexcept {
        Control* old = control_;
        control_ = nullptr;
        if (old && --old->owners == 0) {
            if constexpr (std::is_base_of_v<ConstructionDag, T>) {
                drain(old);
            } else {
                old->~Control();
                RefPoolAllocator<Control>{}.deallocate(old, 1);
            }
        }
    }

    // Detach each outgoing edge exactly once before member destruction.
    // Only dead controls can reuse the count as an intrusive worklist link.
    struct Pending {
        Control* head = nullptr;
        void visitEdge(LocalRef& edge) noexcept {
            Control* child = std::exchange(edge.control_, nullptr);
            if (child && --child->owners == 0) {
                child->nextDead = head;
                head = child;
            }
        }
    };

    // Keep the final-owner loop out of ordinary handle decrements.
#if defined(__GNUC__) || defined(__clang__)
    [[gnu::noinline]]
#endif
    static void drain(Control* current) noexcept {
        Pending pending;
        do {
            current->value.cp3_dag_release(pending);
            delete current;
            current = pending.head;
            if (current) pending.head = current->nextDead;
        } while (current);
    }

    template <class U, class... Args>
    friend LocalRef<U> makeLocalRef(Args&&... args);

public:
    using element_type = T;

    LocalRef() noexcept = default;
    LocalRef(std::nullptr_t) noexcept {}

    LocalRef(const LocalRef& other) noexcept : control_(other.control_) {
        retain();
    }
    LocalRef(LocalRef&& other) noexcept
        : control_(std::exchange(other.control_, nullptr)) {}

    ~LocalRef() { release(); }

    LocalRef& operator=(const LocalRef& other) noexcept {
        // Same control block (self-assignment, an alias, or both null) is a
        // net no-op: the increment-then-release below would cancel out.
        if (control_ == other.control_) return *this;
        Control* next = other.control_;
        if (next) ++next->owners;
        release();
        control_ = next;
        return *this;
    }
    LocalRef& operator=(LocalRef&& other) noexcept {
        if (this == &other) return *this;
        release();
        control_ = std::exchange(other.control_, nullptr);
        return *this;
    }
    LocalRef& operator=(std::nullptr_t) noexcept {
        reset();
        return *this;
    }

    T* get() noexcept { return control_ ? &control_->value : nullptr; }
    T* get() const noexcept {
        return control_ ? &control_->value : nullptr;
    }
    T& operator*() noexcept { return control_->value; }
    T& operator*() const noexcept { return control_->value; }
    T* operator->() noexcept { return get(); }
    T* operator->() const noexcept { return get(); }
    explicit operator bool() const noexcept { return control_ != nullptr; }
    std::size_t use_count() const noexcept {
        return control_ ? control_->owners : 0;
    }
    void reset() noexcept { release(); }

    friend bool operator==(const LocalRef& a, const LocalRef& b) noexcept {
        return a.get() == b.get();
    }
    friend bool operator!=(const LocalRef& a, const LocalRef& b) noexcept {
        return !(a == b);
    }
    friend bool operator==(const LocalRef& a, std::nullptr_t) noexcept {
        return !a;
    }
    friend bool operator==(std::nullptr_t, const LocalRef& a) noexcept {
        return !a;
    }
    friend bool operator!=(const LocalRef& a, std::nullptr_t) noexcept {
        return static_cast<bool>(a);
    }
    friend bool operator!=(std::nullptr_t, const LocalRef& a) noexcept {
        return static_cast<bool>(a);
    }
};

template <class T, class... Args>
LocalRef<T> makeLocalRef(Args&&... args) {
    using Control = typename LocalRef<T>::Control;
    // Pair with delete in drain(). Avoid a second, per-type free list
    // on top of the application allocator for construction-only graphs.
    if constexpr (std::is_base_of_v<ConstructionDag, T>) {
        return LocalRef<T>(new Control(std::forward<Args>(args)...));
    }
    RefPoolAllocator<Control> allocator;
    Control* storage = allocator.allocate(1);
    try {
        ::new (static_cast<void*>(storage)) Control(std::forward<Args>(args)...);
    } catch (...) {
        allocator.deallocate(storage, 1);
        throw;
    }
    return LocalRef<T>(storage);
}

template <class T, class... Args>
LocalRef<T> makeLocalTypedRef(std::uint32_t typeId, Args&&... args) {
    LocalRef<T> ref = makeLocalRef<T>(std::forward<Args>(args)...);
    ref->cp3_type_id = typeId;
    return ref;
}

// =============================================================================
// 1b. OptionalHandle<H>: the one-pointer nullable handle (list #13).
//
// `std::optional<H>` for a handle H (Ref<T> 16B, LocalRef<T>/CycleRef<T> 8B)
// spends a second word on the engagement flag: optional<Ref<T>> is 24B,
// optional<LocalRef<T>> 16B, and the type has THREE physical states
// (disengaged, engaged-null, engaged-live) for TWO logical ones. The
// engaged-null state is the footgun: wrapping a null handle in an optional
// (`std::optional<Ref<T>>(nullHandle)`, which codegen does at call-argument
// wrapping sites) produces a value that has_value() reports as present, so
// `x === null` is false for a null `x`, `o?.f` dereferences a null handle,
// and truthiness/formatting take the live branch. Every generated consumer
// guards on has_value() and treats "engaged" as "live", so no generated
// code relies on the engaged-null distinction - it can only be reached as
// a bug.
//
// OptionalHandle<H> stores the handle alone and derives engagement from it:
// empty <=> !handle_. There is no flag word (sizeof == sizeof(H)) and no
// engaged-null state: constructing from a null H yields the empty state.
// That is a deliberate semantic correction for that construction path,
// aligned with the spec rule that a null-valued optional equals null; it
// does not change the meaning of any engaged-live value. Codegen still
// spells `std::optional<...>` today (the spelling switch is a separate
// lane); this type is additive and mirrors the std::optional surface the
// generated code uses (has_value, *, ->, value, value_or, emplace, reset,
// ==/!=, nullptr/nullopt construction and assignment). Note *oh / oh-> /
// oh.value() yield the HANDLE H (as optional<H> does), not the pointee:
// `(*oh)->field` and `oh.value()->field` go through H's own operators.
//
// H requirements (loose structural trait below): a ref-like handle with
// element_type, an explicit bool conversion, nullptr comparability, and
// default/copy/move construction - Ref<T> (shared_ptr), LocalRef<T> and
// CycleRef<T> all qualify. The H operations used here (copy/move assign,
// reset, ==) additionally assume the nothrow handle operations all three
// provide; a custom H must too. Converting constructors/assignments from
// OptionalHandle<U> / std::optional<U> (U convertible to H, e.g. a
// Ref<Derived> optional into a Ref<Base> slot) mirror std::optional's and
// make the readWeak result (MaybeRef, still std::optional this round)
// assignable into an OptionalHandle slot during the transition; a source
// engaged-null handle converts to empty, as above.
template <class H>
class OptionalHandle {
    static_assert(
        std::is_default_constructible_v<H> &&
            std::is_copy_constructible_v<H> &&
            std::is_move_constructible_v<H> &&
            requires(const H& h) {
                typename H::element_type;
                requires std::is_convertible_v<decltype(static_cast<bool>(h)),
                                                bool>;
                // Unevaluated decltype checks, not value-requires: a
                // handle's operator== need not be constexpr-evaluable
                // (CycleRef's is not), and `requires bool(h == nullptr)`
                // would fail substitution for such handles.
                requires std::is_convertible_v<decltype(h == nullptr), bool>;
                requires std::is_convertible_v<decltype(nullptr == h), bool>;
                requires std::is_convertible_v<decltype(h == h), bool>;
            },
        "OptionalHandle<H>: H must be a ref-like handle (Ref<T>, "
        "LocalRef<T> or CycleRef<T>: element_type, explicit bool, "
        "nullptr-comparable, default/copy/move constructible)");

public:
    using value_type = H;

    OptionalHandle() noexcept = default;
    OptionalHandle(std::nullptr_t) noexcept {}
    OptionalHandle(std::nullopt_t) noexcept {}
    // A null H constructs the empty state (never engaged-null).
    OptionalHandle(const H& value) noexcept : handle_(value) {}
    OptionalHandle(H&& value) noexcept : handle_(std::move(value)) {}

    template <class... Args>
    OptionalHandle(std::in_place_t, Args&&... args)
        : handle_(std::forward<Args>(args)...) {}

    // Converting construction from another OptionalHandle<U> / optional<U>.
    template <class U,
              std::enable_if_t<!std::is_same_v<U, H> &&
                                   std::is_constructible_v<H, const U&>,
                               int> = 0>
    OptionalHandle(const OptionalHandle<U>& other)
        : handle_(other.has_value() ? H(*other) : H()) {}
    template <class U,
              std::enable_if_t<!std::is_same_v<U, H> &&
                                   std::is_constructible_v<H, U&&>,
                               int> = 0>
    OptionalHandle(OptionalHandle<U>&& other)
        : handle_(other.has_value() ? H(std::move(*other)) : H()) {}
    template <class U,
              std::enable_if_t<std::is_constructible_v<H, const U&>, int> = 0>
    OptionalHandle(const std::optional<U>& other)
        : handle_(other.has_value() ? H(*other) : H()) {}
    template <class U,
              std::enable_if_t<std::is_constructible_v<H, U&&>, int> = 0>
    OptionalHandle(std::optional<U>&& other)
        : handle_(other.has_value() ? H(std::move(*other)) : H()) {}

    OptionalHandle(const OptionalHandle&) noexcept = default;
    OptionalHandle(OptionalHandle&&) noexcept = default;
    OptionalHandle& operator=(const OptionalHandle&) noexcept = default;
    OptionalHandle& operator=(OptionalHandle&&) noexcept = default;

    OptionalHandle& operator=(const H& value) noexcept {
        handle_ = value;
        return *this;
    }
    OptionalHandle& operator=(H&& value) noexcept {
        handle_ = std::move(value);
        return *this;
    }
    OptionalHandle& operator=(std::nullptr_t) noexcept {
        reset();
        return *this;
    }
    OptionalHandle& operator=(std::nullopt_t) noexcept {
        reset();
        return *this;
    }
    template <class U,
              std::enable_if_t<!std::is_same_v<U, H> &&
                                   std::is_constructible_v<H, const U&>,
                               int> = 0>
    OptionalHandle& operator=(const OptionalHandle<U>& other) {
        handle_ = other.has_value() ? H(*other) : H();
        return *this;
    }
    template <class U,
              std::enable_if_t<std::is_constructible_v<H, const U&>, int> = 0>
    OptionalHandle& operator=(const std::optional<U>& other) {
        handle_ = other.has_value() ? H(*other) : H();
        return *this;
    }

    bool has_value() const noexcept { return static_cast<bool>(handle_); }
    explicit operator bool() const noexcept { return has_value(); }

    H& operator*() & noexcept { return handle_; }
    const H& operator*() const& noexcept { return handle_; }
    H&& operator*() && noexcept { return std::move(handle_); }
    const H&& operator*() const&& noexcept { return std::move(handle_); }

    H* operator->() & noexcept { return &handle_; }
    const H* operator->() const& noexcept { return &handle_; }
    H* operator->() && noexcept { return &handle_; }
    const H* operator->() const&& noexcept { return &handle_; }

    H& value() & {
        if (!handle_) throw std::bad_optional_access{};
        return handle_;
    }
    const H& value() const& {
        if (!handle_) throw std::bad_optional_access{};
        return handle_;
    }
    H&& value() && {
        if (!handle_) throw std::bad_optional_access{};
        return std::move(handle_);
    }
    const H&& value() const&& {
        if (!handle_) throw std::bad_optional_access{};
        return std::move(handle_);
    }

    template <class U>
    H value_or(U&& fallback) const& {
        return handle_ ? handle_
                       : static_cast<H>(std::forward<U>(fallback));
    }
    template <class U>
    H value_or(U&& fallback) && {
        return handle_ ? std::move(handle_)
                       : static_cast<H>(std::forward<U>(fallback));
    }

    void reset() noexcept { handle_.reset(); }

    // Constructs the stored handle from args in place and returns it. If
    // the constructed handle is null the result is the empty state (there
    // is no engaged-null), so the returned reference can alias an empty
    // OptionalHandle - the std::optional contract narrowed by design.
    template <class... Args>
    H& emplace(Args&&... args) {
        handle_ = H(std::forward<Args>(args)...);
        return handle_;
    }

    void swap(OptionalHandle& other) noexcept {
        using std::swap;
        swap(handle_, other.handle_);
    }
    friend void swap(OptionalHandle& a, OptionalHandle& b) noexcept {
        a.swap(b);
    }

    friend bool operator==(const OptionalHandle& a,
                           const OptionalHandle& b) noexcept {
        return a.handle_ == b.handle_;
    }
    friend bool operator!=(const OptionalHandle& a,
                           const OptionalHandle& b) noexcept {
        return !(a == b);
    }
    friend bool operator==(const OptionalHandle& a,
                           std::nullptr_t) noexcept {
        return !a.handle_;
    }
    friend bool operator==(std::nullptr_t,
                           const OptionalHandle& a) noexcept {
        return !a.handle_;
    }
    friend bool operator!=(const OptionalHandle& a,
                           std::nullptr_t) noexcept {
        return static_cast<bool>(a.handle_);
    }
    friend bool operator!=(std::nullptr_t,
                           const OptionalHandle& a) noexcept {
        return static_cast<bool>(a.handle_);
    }
    friend bool operator==(const OptionalHandle& a,
                           std::nullopt_t) noexcept {
        return !a.has_value();
    }
    friend bool operator==(std::nullopt_t,
                           const OptionalHandle& a) noexcept {
        return !a.has_value();
    }
    friend bool operator!=(const OptionalHandle& a,
                           std::nullopt_t) noexcept {
        return a.has_value();
    }
    friend bool operator!=(std::nullopt_t,
                           const OptionalHandle& a) noexcept {
        return a.has_value();
    }
    // Comparison against a plain handle (std::optional parity): engaged
    // and handle-equal. Needed by generated equality/addition emission
    // once the spelling switch lands (optional-handle === plain handle).
    friend bool operator==(const OptionalHandle& a, const H& other) noexcept {
        return a.has_value() && a.handle_ == other;
    }
    friend bool operator==(const H& other,
                           const OptionalHandle& a) noexcept {
        return a.has_value() && a.handle_ == other;
    }
    friend bool operator!=(const OptionalHandle& a, const H& other) noexcept {
        return !(a == other);
    }
    friend bool operator!=(const H& other,
                           const OptionalHandle& a) noexcept {
        return !(a == other);
    }

private:
    H handle_;
};

namespace detail {

// List #25 follow-up: element types whose move is a steal (buffer/pointer
// transfer) with no observable side effect, so makeArray(vector<E>) may
// move-iterate the by-value temp instead of copying each element. The set
// is exact recognitions only: arithmetic (move == copy), std::string, and
// the handles whose move steals - Ref<T> (shared_ptr), LocalRef<T>, and
// optional/OptionalHandle over those. Excluded deliberately: CycleRef<T>
// and optional/OptionalHandle<CycleRef<T>> (their move goes through
// CycleRef::take, which invalidates a paused trial - observable collector
// state a copy does not touch), WeakRef<T>, and any other type, including
// user/native element types matched merely by the structural inline-handle
// shapes in array_storage.hpp (their move may have side effects a copy
// count would observe). Excluded types keep the copy iteration.
template <class E>
struct StealMoveElement
    : std::bool_constant<(std::is_arithmetic_v<E> &&
                          !std::is_same_v<E, bool>) ||
                         std::is_same_v<E, std::string>> {};
template <class U>
struct StealMoveElement<std::shared_ptr<U>> : std::true_type {};
template <class U>
struct StealMoveElement<LocalRef<U>> : std::true_type {};
template <class H>
struct StealMoveElement<std::optional<H>> : StealMoveElement<H> {};
template <class H>
struct StealMoveElement<OptionalHandle<H>> : StealMoveElement<H> {};

}  // namespace detail

template <class E>
Array<E> makeArray() {
    return makeRef<ArrayElements<E>>();
}

template <class E>
Array<E> makeArray(std::initializer_list<E> elements) {
    return makeRef<ArrayElements<E>>(elements);
}

template <class E>
Array<E> makeArray(std::vector<E> elements) {
    static_assert(std::is_move_constructible<E>::value, "array element must be movable");
    if constexpr (kInlineArrayElements<E>) {
        if constexpr (detail::StealMoveElement<E>::value) {
            // `elements` is a by-value temp this call solely owns, and a
            // steal-move element's move is unobservable (the moved-from
            // tail dies with the temp): move out instead of copy.
            return makeRef<ArrayElements<E>>(
                std::make_move_iterator(elements.begin()),
                std::make_move_iterator(elements.end()));
        } else {
            return makeRef<ArrayElements<E>>(elements.begin(), elements.end());
        }
    } else {
        return makeRef<ArrayElements<E>>(std::move(elements));
    }
}

template <class E>
Array<E> makeArray(const ArrayElements<E>& elements) {
    return makeRef<ArrayElements<E>>(elements);
}

template <class E, class Iterator>
Array<E> makeArray(Iterator begin, Iterator end) {
    return makeRef<ArrayElements<E>>(begin, end);
}

template <class Container, class E>
Container nativeSequence(const Array<E>& source) {
    if constexpr (requires { Container(source->begin(), source->end()); }) {
        return Container(source->begin(), source->end());
    } else {
        Container result{};
        if (source->size() != result.size()) throw RangeError("native fixed array argument has the wrong length");
        for (std::size_t i = 0; i < result.size(); ++i) result[i] = (*source)[i];
        return result;
    }
}

template <class E, class Container>
Array<E> nativeSequenceResult(const Container& result) {
    auto copy = makeArray<E>();
    copy->reserve(result.size());
    for (const auto& element : result) copy->push_back(static_cast<E>(element));
    return copy;
}

// =============================================================================
// 2. Weak links (spec §11)
// =============================================================================

// A `weak` link. Mechanically `std::weak_ptr<T>` (spec §11); it does not keep
// its target alive. Reading a weak field whose target is gone yields cp3
// `undefined`, represented as `std::nullopt` in `MaybeRef<T>`.
//
// CODEGEN CONTRACT (weak fields):
//   * a `weak` field is declared with C++ type `cp3::runtime::WeakRef<T>`;
//   * reading it emits `cp3::runtime::readWeak(field)`, whose type is
//     `cp3::runtime::MaybeRef<T>` (= `std::optional<Ref<T>>`) - i.e. the
//     representation of the optional type `T | undefined`;
//   * `nullopt` is `undefined`; a present optional is the live target handle.
//   * assigning emits `field = cp3::runtime::WeakRef<T>(strongHandle)`;
//     assigning cp3 `undefined`/`null` emits `field.reset()`.
template <class T>
class WeakRef {
public:
    using element_type = T;

    WeakRef() noexcept = default;
    WeakRef(std::nullptr_t) noexcept {}
    WeakRef(const Ref<T>& strong) noexcept : ptr_(strong) {}

    WeakRef& operator=(const Ref<T>& strong) noexcept {
        // Same control block (std::owner_less equivalence: neither side
        // owner_before the other, both empty included): libstdc++'s
        // weak_ptr assignment has no same-control guard, so it would bump
        // the weak count up and back down for no state change. Generated
        // handles are canonical (the stored pointer is the object/Base
        // pointer for that control on both sides), so lock() is unchanged
        // by the skip. (A hand-built aliasing shared_ptr with a different
        // stored pointer into the same control would keep the old stored
        // pointer here where plain assignment would adopt the new one;
        // no generated or runtime-test path constructs one.)
        if (!ptr_.owner_before(strong) && !strong.owner_before(ptr_)) {
            return *this;
        }
        ptr_ = strong;
        return *this;
    }
    WeakRef& operator=(std::nullptr_t) noexcept {
        ptr_.reset();
        return *this;
    }

    // The live target, or an empty handle when it was destroyed.
    Ref<T> lock() const noexcept { return ptr_.lock(); }
    bool expired() const noexcept { return ptr_.expired(); }
    void reset() noexcept { ptr_.reset(); }

    // Raw escape hatch for generated code / interop; not a cp3-visible concept.
    const std::weak_ptr<T>& raw() const noexcept { return ptr_; }

private:
    std::weak_ptr<T> ptr_;
};

// The value of reading a weak link: `Ref<T>`, or `undefined` (nullopt).
template <class T>
using MaybeRef = std::optional<Ref<T>>;

// Reading a `weak` field. Dead target -> `std::nullopt` (cp3 `undefined`).
template <class T>
MaybeRef<T> readWeak(const WeakRef<T>& link) noexcept {
    Ref<T> strong = link.lock();
    if (!strong) {
        return std::nullopt;
    }
    return MaybeRef<T>(std::move(strong));
}

// Copying a `weak` link copies the link (spec §10: handle-copy semantics).
template <class T>
WeakRef<T> cloneWeak(const WeakRef<T>& link) noexcept {
    return WeakRef<T>(link.lock());
}

// =============================================================================
// 3. Shared closure cells (spec §10 "Closures")
// =============================================================================

// The stored representation of a `let`/`var` that is captured by at least one
// closure AND is reassignable: a shared, reference-counted cell. The enclosing
// function and every capturing closure hold the same `Cell<T>` handle, so a
// write through any of them is seen by all of them (real JS semantics).
//
// The cell's own refcount is atomic (`std::shared_ptr`); the payload `T` is an
// ordinary non-atomic value (spec §10 - cells never make the variable atomic).
//
// CODEGEN CONTRACT:
//   * declare the binding as `cp3::runtime::Cell<T> name(...);` when sema marks
//     it "captured and reassignable";
//   * reads emit `name.get()`, writes emit `name.set(value)`;
//   * closures copy the `Cell<T>` handle (cheap) - never `T` itself.
//   * a captured-but-never-reassigned `const` stays a plain value/handle and
//     must NOT use a cell (spec §10: "a closure that captures a const ... simply
//     holds a copy").
template <class T>
class Cell {
public:
    // A cell always holds a value (spec has no uninitialized bindings).
    Cell() : ptr_(makeRef<T>()) {}
    explicit Cell(const T& initial) : ptr_(makeRef<T>(initial)) {}
    explicit Cell(T&& initial) : ptr_(makeRef<T>(std::move(initial))) {}

    T& get() noexcept { return *ptr_; }
    const T& get() const noexcept { return *ptr_; }

    void set(const T& value) {
        // Codegen compound writes pass the stored object itself
        // (`cell.set(cell.get() += v)`), and plain `x = x` self-assigns: a
        // copy-assign from the identical object is the identity for every
        // element type cp3 instantiates here, so skip it. The move overload
        // is deliberately unguarded - self-move-assign is not identity.
        if (&value == ptr_.get()) return;
        *ptr_ = value;
    }
    void set(T&& value) { *ptr_ = std::move(value); }

    T& operator*() noexcept { return *ptr_; }
    const T& operator*() const noexcept { return *ptr_; }
    // ptr_ is made by makeRef in every constructor and never reset, so a
    // Cell always holds a live value and operator-> is provably non-null.
    CP3_VALUE_RETURNS_NONNULL
    T* operator->() noexcept { return ptr_.get(); }
    CP3_VALUE_RETURNS_NONNULL
    const T* operator->() const noexcept { return ptr_.get(); }

    // The underlying handle (for tests/areas/errors/cases/diagnostics and cross-cell aliasing).
    Ref<T> handle() const noexcept { return ptr_; }
    explicit operator bool() const noexcept { return static_cast<bool>(ptr_); }

private:
    Ref<T> ptr_;
};

template <class T>
Cell<T> makeCell(T initial) {
    return Cell<T>(std::move(initial));
}

// =============================================================================
// 4. Structured clone / deep copy (the `worker` boundary primitive)
// =============================================================================

// `clone(x)` is the runtime's deep-copy primitive. It is a *customization
// point*: codegen specializes `Cloner<T>` for every generated object/class
// type so that a worker boundary (spec §13: "copied in as a genuine deep copy")
// really copies the graph instead of sharing handles.
//
// Default rule: value types copy. Reference handles deep-copy what they point
// at. Arrays copy element-wise. Cycles are NOT handled by the default rule
// (a cp3 value graph crossing a worker boundary is expected to be a tree; a
// cycle through strong links would recurse - document it and don't build one).
//
// CODEGEN CONTRACT (generated object type `Obj` with fields f0..fn):
//   namespace cp3::runtime {
//     template <> struct Cloner<Obj> {
//       static Obj clone(const Obj& v) { return Obj{ clone(v.f0), ... }; }
//     };
//   }
// or the ADL form: define `Obj cp3Clone(const Obj&)` in the object's own
// namespace; `Cloner<T>`'s default implementation prefers that if it exists.
//
// Declared first: every specialisation below deep-copies *through* the public
// `clone` entry point, which is defined once they all exist.
template <class T>
T clone(const T& value);

template <class T>
struct Cloner {
    static T clone(const T& value) { return value; }
};

// Reference handle: deep-copy the pointee. A null handle clones to null.
template <class T>
struct Cloner<std::shared_ptr<T>> {
    static std::shared_ptr<T> clone(const std::shared_ptr<T>& value) {
        if (!value) {
            return nullptr;
        }
        using Pointee = std::remove_cv_t<T>;
        return makeRef<Pointee>(cp3::runtime::clone(*value));
    }
};

template <class T>
struct Cloner<LocalRef<T>> {
    static LocalRef<T> clone(const LocalRef<T>& value) {
        if (!value) return nullptr;
        return makeLocalRef<T>(cp3::runtime::clone(*value));
    }
};

// Array: element-wise deep copy.
template <class E, class A>
struct Cloner<std::vector<E, A>> {
    static std::vector<E, A> clone(const std::vector<E, A>& value) {
        if constexpr (std::is_arithmetic_v<E> && !std::is_same_v<E, bool>) {
            // Arithmetic elements clone by copying (the default Cloner<T> is
            // identity), so one range construction replaces reserve+push.
            // bool stays on the loop: std::vector<bool> has proxy iterators.
            return std::vector<E, A>(value.begin(), value.end());
        } else {
            std::vector<E, A> out;
            out.reserve(value.size());
            for (const E& element : value) {
                out.push_back(cp3::runtime::clone(element));
            }
            return out;
        }
    }
};

template <class E>
struct Cloner<Array<E>> {
    static Array<E> clone(const Array<E>& value) {
        if (!value) return nullptr;
        if constexpr (std::is_arithmetic_v<E> && !std::is_same_v<E, bool>) {
            // Arithmetic elements clone by copying (the default Cloner<T> is
            // identity), so one range construction replaces reserve+push.
            // bool stays on the loop below, matching kInlineArrayElements.
            return makeArray<E>(value->begin(), value->end());
        } else {
            auto out = makeArray<E>();
            out->reserve(value->size());
            for (const E& element : *value) {
                out->push_back(cp3::runtime::clone(element));
            }
            return out;
        }
    }
};

// Optional (the `T | undefined` representation of a weak read): clone through.
template <class E>
struct Cloner<std::optional<E>> {
    static std::optional<E> clone(const std::optional<E>& value) {
        if (!value) {
            return std::nullopt;
        }
        return std::optional<E>(cp3::runtime::clone(*value));
    }
};

// One-pointer nullable handle: empty clones to empty; otherwise clone the
// held handle and re-wrap it (a clone of a live handle is live, so the
// re-wrap is the engaged case by construction).
template <class E>
struct Cloner<OptionalHandle<E>> {
    static OptionalHandle<E> clone(const OptionalHandle<E>& value) {
        if (!value) {
            return OptionalHandle<E>{};
        }
        return OptionalHandle<E>(cp3::runtime::clone(*value));
    }
};

// Variant (a cp3 union value, including the general heterogeneous arm-(e)
// unions): clone the held alternative through `clone` and re-wrap it at the
// same alternative, so an `Array<std::variant<...>>` (or a
// `std::optional<std::variant<...>>`, via the optional cloner above) clones
// element-wise like every other element type. Selected by the
// `Cloner<std::remove_cv_t<T>>` lookup in `clone` exactly like the other
// specializations; the primary template keeps handling every non-variant
// element instantiated before this specialization existed.
template <class... Ts>
struct Cloner<std::variant<Ts...>> {
    static std::variant<Ts...> clone(const std::variant<Ts...>& value) {
        return std::visit(
            [](const auto& held) -> std::variant<Ts...> {
                using Held = std::decay_t<decltype(held)>;
                return std::variant<Ts...>(std::in_place_type<Held>,
                                             cp3::runtime::clone(held));
            },
            value);
    }
};

// Weak links do not cross a structured-clone boundary: the clone is an empty
// link, whose reads are `undefined`. This preserves `worker` isolation (a weak
// link must not smuggle a shared object across the thread boundary).
template <class T>
struct Cloner<WeakRef<T>> {
    static WeakRef<T> clone(const WeakRef<T>&) { return WeakRef<T>(); }
};

// A shared closure cell clones to a *new*, independent cell (worker isolation).
template <class T>
struct Cloner<Cell<T>> {
    static Cell<T> clone(const Cell<T>& value) { return Cell<T>(cp3::runtime::clone(value.get())); }
};

// The public spelling. Generated code calls `cp3::runtime::clone(x)`.
template <class T>
T clone(const T& value) {
    return Cloner<std::remove_cv_t<T>>::clone(value);
}

// =============================================================================
// 5. Nullish helpers (cp3 `null` vs `undefined`)
// =============================================================================

// cp3 `undefined` is `Undefined`; cp3 `null` is `std::nullptr_t` (see
// runtime.hpp and cp3/types.hpp). "Nullish" is exactly those two.
inline constexpr bool isNullish(std::nullptr_t) noexcept { return true; }
inline constexpr bool isNullish(Undefined) noexcept { return true; }
inline constexpr bool isNullish(double) noexcept { return false; }
inline constexpr bool isNullish(const std::string&) noexcept { return false; }
inline constexpr bool isNullish(bool) noexcept { return false; }

// A reference handle is never cp3-nullish (cp3 `null` is its own value type).
template <class T>
inline constexpr bool isNullish(const Ref<T>&) noexcept {
    return false;
}
template <class T>
inline constexpr bool isNullish(const LocalRef<T>&) noexcept {
    return false;
}
// A nullable handle is nullish exactly in its empty state.
template <class H>
inline constexpr bool isNullish(const OptionalHandle<H>& value) noexcept {
    return !value.has_value();
}

// `undefined` for a value slot of type `Ref<T>`/`Cell<T>`/etc. is represented
// by the surrounding optional type (see `MaybeRef`), not by a null handle.

inline constexpr bool isUndefined(Undefined) noexcept { return true; }
inline constexpr bool isUndefined(std::nullptr_t) noexcept { return false; }
template <class T>
inline constexpr bool isUndefined(const T&) noexcept {
    return false;
}

inline constexpr bool isNull(std::nullptr_t) noexcept { return true; }
inline constexpr bool isNull(Undefined) noexcept { return false; }
template <class T>
inline constexpr bool isNull(const T&) noexcept {
    return false;
}

// =============================================================================
// 6. `typeof` (DECISIONS D16)
// =============================================================================
//
// D16: `typeof <expr>` yields one of the strings
// "number" | "string" | "boolean" | "undefined" | "object" | "function".
//
// Notes on the two edges the spec does not spell out (chosen for JS parity):
//   * `typeof null` is "object" (JS parity; the spec only fixes the value set).
//   * a reference-type value (object/array/class instance) is "object";
//     a callable is "function".
// `Overload` below lets codegen pick "function" for closures by calling
// `typeOfFunction(...)` instead of `typeOf(...)`.
inline std::string typeOf(Undefined) { return "undefined"; }
inline std::string typeOf(std::nullptr_t) { return "object"; }
inline std::string typeOf(double) { return "number"; }
inline std::string typeOf(std::int32_t) { return "number"; }
inline std::string typeOf(const std::string&) { return "string"; }
inline std::string typeOf(bool) { return "boolean"; }

template <class T>
inline std::string typeOf(const Ref<T>&) {
    return "object";
}

inline std::string typeOfFunction() { return "function"; }

// =============================================================================
// 7. Cell helpers used by codegen
// =============================================================================

// `cellOf(value)` for a plain value.
template <class T>
Cell<T> cellOf(T value) {
    return Cell<T>(std::move(value));
}

}  // namespace cp3::runtime
