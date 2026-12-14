#pragma once

#include <cstddef>
#include <initializer_list>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace cp3::runtime {

namespace detail {

// Inline-element detection for handle types. value.hpp includes this
// header before defining LocalRef/WeakRef, so those types are matched
// structurally (exact public surface), never by name. std::shared_ptr
// (Ref<T>, and Array<E> itself) is matched by pattern instead.

// Bound the inline footprint: the largest intended element is
// optional<shared_ptr<...>> (24B on 64-bit). The nested requirement
// keeps this check total for incomplete/function element types.
template <class E>
concept SmallHandleSize = requires {
    requires sizeof(E) <= 3 * sizeof(void*);
};

// LocalRef<T>: element_type + get()->element_type* + deref + explicit
// bool + nullptr equality both ways + self equality +
// use_count()->size_t, all nothrow copy/move assignable. The size_t
// use_count distinguishes it from shared_ptr (long); nothrow
// copyability excludes unique_ptr (which also has no use_count);
// weak_ptr/WeakRef have no get().
template <class E>
concept LocalRefShape = requires(const E& e) {
    typename E::element_type;
    requires std::is_same_v<decltype(e.get()), typename E::element_type*>;
    requires std::is_same_v<decltype(*e), typename E::element_type&>;
    requires std::is_same_v<decltype(static_cast<bool>(e)), bool>;
    requires std::is_same_v<decltype(e == nullptr), bool>;
    requires std::is_same_v<decltype(nullptr == e), bool>;
    requires std::is_same_v<decltype(e == e), bool>;
    requires std::is_same_v<decltype(e.use_count()), std::size_t>;
} && SmallHandleSize<E> && std::is_default_constructible_v<E> &&
          std::is_copy_constructible_v<E> && std::is_move_constructible_v<E> &&
          std::is_copy_assignable_v<E> && std::is_move_assignable_v<E> &&
          std::is_constructible_v<E, std::nullptr_t> &&
          std::is_nothrow_copy_constructible_v<E> &&
          std::is_nothrow_move_constructible_v<E> &&
          std::is_nothrow_copy_assignable_v<E> &&
          std::is_nothrow_move_assignable_v<E>;

// WeakRef<T>/std::weak_ptr<T>: lock()->shared_ptr<element_type> +
// expired()->bool. No get()/bool/nullptr surface, so disjoint from
// LocalRefShape. Cell<T> matches neither shape (no element_type; its
// default constructor allocates, so it must stay on the heap path).
template <class E>
concept WeakRefShape = requires(const E& e) {
    typename E::element_type;
    requires std::is_same_v<decltype(e.lock()),
                            std::shared_ptr<typename E::element_type>>;
    requires std::is_same_v<decltype(e.expired()), bool>;
} && SmallHandleSize<E> && std::is_default_constructible_v<E> &&
          std::is_copy_constructible_v<E> && std::is_move_constructible_v<E> &&
          std::is_copy_assignable_v<E> && std::is_move_assignable_v<E> &&
          std::is_constructible_v<E, std::nullptr_t>;

template <class E>
struct IsSharedPtr : std::false_type {};
template <class U>
struct IsSharedPtr<std::shared_ptr<U>> : std::true_type {};

template <class E>
struct IsInlineHandle;

template <class E>
struct IsOptionalHandle : std::false_type {};
template <class H>
struct IsOptionalHandle<std::optional<H>>
    : std::bool_constant<IsInlineHandle<H>::value &&
                         SmallHandleSize<std::optional<H>>> {};

template <class E>
struct IsInlineHandle
    : std::bool_constant<IsSharedPtr<E>::value || LocalRefShape<E> ||
                         WeakRefShape<E> || IsOptionalHandle<E>::value> {};

template <class E>
struct InlineArrayMemory {
    // Inline capacity: a 64-byte storage budget (at least 4 elements),
    // so arrays of up to eight 8-byte elements (e.g. eight i64
    // placeholders) stay inline-resident instead of spilling to a
    // second allocation. Element types larger than 16 bytes keep the
    // 4-element floor, so their inline footprint is unchanged.
    static constexpr std::size_t kInlineArrayBytes = 64;
    static constexpr std::size_t capacity =
        (kInlineArrayBytes / sizeof(E) < 4) ? 4 : (kInlineArrayBytes / sizeof(E));
    // Raw storage, NOT E elements[capacity]: the owning vector
    // placement-constructs elements in [0, size) and destroys exactly
    // those. A live E array here would be destroyed a second time by
    // this struct (for handles: a second refcount release). Trivial
    // arithmetic elements cannot observe the difference.
    alignas(E) std::byte storage[capacity * sizeof(E)];
    bool inUse = false;

    E* elements() noexcept { return reinterpret_cast<E*>(storage); }
};

// The allocator borrows memory from its owning vector. Only that vector
// exposes container operations, and copying it establishes a new owner.
template <class E>
class InlineArrayAllocator {
    InlineArrayMemory<E>* memory_ = nullptr;

public:
    using value_type = E;
    using is_always_equal = std::false_type;

    InlineArrayAllocator() noexcept = default;
    explicit InlineArrayAllocator(InlineArrayMemory<E>* memory) noexcept : memory_(memory) {}

    template <class U>
    InlineArrayAllocator(const InlineArrayAllocator<U>&) noexcept {}

    E* allocate(std::size_t count) {
        if (memory_ && !memory_->inUse && count <= memory_->capacity) {
            memory_->inUse = true;
            return memory_->elements();
        }
        return std::allocator<E>{}.allocate(count);
    }

    void deallocate(E* elements, std::size_t count) noexcept {
        if (memory_ && elements == memory_->elements()) {
            memory_->inUse = false;
        } else {
            std::allocator<E>{}.deallocate(elements, count);
        }
    }

    friend bool operator==(InlineArrayAllocator, InlineArrayAllocator) = default;
};

template <class E>
class InlineArrayVector : private InlineArrayMemory<E>,
                          private std::vector<E, InlineArrayAllocator<E>> {
    using Memory = InlineArrayMemory<E>;
    using Base = std::vector<E, InlineArrayAllocator<E>>;

public:
    InlineArrayVector() : Base(InlineArrayAllocator<E>{this}) {
        Base::reserve(Memory::capacity);
    }

    explicit InlineArrayVector(std::initializer_list<E> elements)
        : InlineArrayVector(elements.begin(), elements.end()) {}

    template <class Iterator>
    InlineArrayVector(Iterator begin, Iterator end) : InlineArrayVector() {
        Base::assign(begin, end);
    }

    InlineArrayVector(const InlineArrayVector& other)
        : InlineArrayVector(other.begin(), other.end()) {}

    InlineArrayVector& operator=(const InlineArrayVector& other) {
        Base::operator=(other);
        return *this;
    }

    using Base::at;
    using Base::back;
    using Base::begin;
    using Base::capacity;
    using Base::clear;
    using Base::data;
    using Base::empty;
    using Base::emplace_back;
    using Base::end;
    using Base::erase;
    using Base::front;
    using Base::insert;
    using Base::max_size;
    using Base::operator[];
    using Base::pop_back;
    using Base::push_back;
    using Base::rbegin;
    using Base::rend;
    using Base::reserve;
    using Base::resize;
    using Base::size;
};

}  // namespace detail

// Scalars (except bool, which stays on the heap path exactly as
// before) and small handles may store up to InlineArrayMemory::capacity
// elements inside the array object; all other element types heap
// allocate as before.
template <class E>
inline constexpr bool kInlineArrayElements =
    (std::is_arithmetic_v<E> && !std::is_same_v<E, bool>) ||
    detail::IsInlineHandle<E>::value;

template <class E>
using ArrayContainer =
    std::conditional_t<kInlineArrayElements<E>, detail::InlineArrayVector<E>, std::vector<E>>;

// A concrete element type keeps Array<E> deducible in runtime helpers.
// Inline storage covers scalars and small handles (see the detail
// traits above), bounded to 3*sizeof(void*) per element so the inline
// array object stays small; everything else (string, Cell, vectors,
// bool) keeps heap storage exactly as before.
template <class E>
class ArrayElements : public ArrayContainer<E> {
    using Base = ArrayContainer<E>;

public:
    using Base::Base;
    ArrayElements() = default;

    explicit ArrayElements(std::vector<E>&& elements)
        requires (!kInlineArrayElements<E>)
        : Base(std::move(elements)) {}
};

}  // namespace cp3::runtime
