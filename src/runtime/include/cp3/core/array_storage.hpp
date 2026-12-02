#pragma once

#include <cstddef>
#include <initializer_list>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace cp3::runtime {

template <class E>
inline constexpr bool kInlineArrayElements =
    std::is_arithmetic_v<E> && !std::is_same_v<E, bool>;

namespace detail {

template <class E>
struct InlineArrayMemory {
    // Match the capacity reached by ordinary doubling before arrays spill.
    static constexpr std::size_t capacity = 4;
    E elements[capacity];
    bool inUse = false;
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
            return memory_->elements;
        }
        return std::allocator<E>{}.allocate(count);
    }

    void deallocate(E* elements, std::size_t count) noexcept {
        if (memory_ && elements == memory_->elements) {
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

template <class E>
using ArrayContainer =
    std::conditional_t<kInlineArrayElements<E>, detail::InlineArrayVector<E>, std::vector<E>>;

// A concrete element type keeps Array<E> deducible in runtime helpers.
// Inline storage is limited to scalars to bound the size of the array object.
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
