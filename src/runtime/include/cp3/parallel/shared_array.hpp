#pragma once

#include <atomic>
#include <bit>
#include <concepts>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <limits>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <variant>
#include <utility>

#include "cp3/core/value.hpp"

namespace cp3::runtime {

// Convert a CP3 numeric size/index without truncation or unchecked unsigned
// conversion. Negative values, fractions and numbers outside size_t fail.
template <class Number>
std::size_t sharedMemoryIndex(Number value) {
    if constexpr (std::is_integral_v<Number>) {
        if (!std::in_range<std::size_t>(value))
            throw std::out_of_range("Shared memory index is out of range");
    } else {
        const auto number = static_cast<long double>(value);
        const auto limit = std::ldexp(1.0L, std::numeric_limits<std::size_t>::digits);
        if (!std::isfinite(number) || number < 0 || number >= limit ||
            std::trunc(number) != number)
            throw std::out_of_range("Shared memory index is not a valid integer");
    }
    return static_cast<std::size_t>(value);
}

template <class T>
concept SharedInteger =
    std::same_as<T, std::int8_t> || std::same_as<T, std::uint8_t> ||
    std::same_as<T, std::int16_t> || std::same_as<T, std::uint16_t> ||
    std::same_as<T, std::int32_t> || std::same_as<T, std::uint32_t> ||
    std::same_as<T, std::int64_t> || std::same_as<T, std::uint64_t>;

template <SharedInteger T>
class SharedArray;

// Safe backing for concurrency views. The legacy typed-array SharedArrayBuffer
// exposes mutable raw bytes and cannot alias this storage. The first view
// chooses the element width; signed and unsigned views of that width alias.
class AtomicSharedBuffer {
public:
    explicit AtomicSharedBuffer(std::size_t byteLength) : byteLength_(byteLength) {}
    std::size_t byteLength() const noexcept { return byteLength_; }

private:
    template <SharedInteger T>
    friend class SharedArray;

    template <class U>
    using Cells = std::unique_ptr<std::atomic<U>[]>;

    template <class U>
    std::atomic<U>* cells() {
        std::lock_guard lock(mutex_);
        if (std::holds_alternative<std::monostate>(storage_)) {
            storage_ = std::make_unique<std::atomic<U>[]>(byteLength_ / sizeof(U));
        }
        auto* cells = std::get_if<Cells<U>>(&storage_);
        if (cells == nullptr) {
            throw std::invalid_argument("SharedArray element width differs from the backing");
        }
        return cells->get();
    }

    std::size_t byteLength_;
    std::mutex mutex_;
    std::variant<std::monostate, Cells<std::uint8_t>, Cells<std::uint16_t>,
                 Cells<std::uint32_t>, Cells<std::uint64_t>> storage_;
};

template <>
struct Cloner<Ref<AtomicSharedBuffer>> {
    static Ref<AtomicSharedBuffer> clone(const Ref<AtomicSharedBuffer>& value) {
        return value;
    }
};

template <SharedInteger T>
class SharedArray {
public:
    explicit SharedArray(const Ref<AtomicSharedBuffer>& buffer, std::size_t byteOffset = 0,
                         std::optional<std::size_t> count = std::nullopt)
        : buffer_(buffer) {
        if (!buffer_) throw std::invalid_argument("SharedArray requires a backing buffer");
        if (byteOffset > buffer_->byteLength() || byteOffset % sizeof(T) != 0) {
            throw std::out_of_range("SharedArray byte offset is outside the buffer or unaligned");
        }
        const auto remaining = buffer_->byteLength() - byteOffset;
        if ((!count && remaining % sizeof(T) != 0) ||
            (count && *count > remaining / sizeof(T))) {
            throw std::out_of_range("SharedArray view does not fit the buffer");
        }
        count_ = count.value_or(remaining / sizeof(T));
        offset_ = byteOffset / sizeof(T);
        cells_ = buffer_->template cells<Bits>();
    }

    SharedArray(const SharedArray&) = default;
    SharedArray& operator=(const SharedArray&) = default;

    std::size_t length() const noexcept { return count_; }

private:
    friend struct Atomics;
    using Bits = std::make_unsigned_t<T>;

    std::atomic<Bits>& cell(std::size_t index) const {
        if (index >= count_) throw std::out_of_range("SharedArray index is out of range");
        return cells_[offset_ + index];
    }

    Ref<AtomicSharedBuffer> buffer_;
    std::atomic<Bits>* cells_ = nullptr;
    std::size_t offset_ = 0;
    std::size_t count_ = 0;
};

// The default std::atomic ordering is sequentially consistent. Arithmetic is
// performed on unsigned cells so signed and unsigned views both wrap exactly.
struct Atomics {
    template <SharedInteger T>
    static T load(const SharedArray<T>& array, std::size_t index) {
        return std::bit_cast<T>(array.cell(index).load());
    }

    template <SharedInteger T>
    static T store(const SharedArray<T>& array, std::size_t index, std::type_identity_t<T> value) {
        array.cell(index).store(bits(value));
        return value;
    }

    template <SharedInteger T>
    static T exchange(const SharedArray<T>& array, std::size_t index,
                      std::type_identity_t<T> value) {
        return std::bit_cast<T>(array.cell(index).exchange(bits(value)));
    }

    template <SharedInteger T>
    static T compareExchange(const SharedArray<T>& array, std::size_t index,
                             std::type_identity_t<T> expected,
                             std::type_identity_t<T> replacement) {
        auto previous = bits(expected);
        array.cell(index).compare_exchange_strong(previous, bits(replacement));
        return std::bit_cast<T>(previous);
    }

    template <SharedInteger T>
    static T add(const SharedArray<T>& array, std::size_t index, std::type_identity_t<T> value) {
        return std::bit_cast<T>(array.cell(index).fetch_add(bits(value)));
    }

    template <SharedInteger T>
    static T sub(const SharedArray<T>& array, std::size_t index, std::type_identity_t<T> value) {
        return std::bit_cast<T>(array.cell(index).fetch_sub(bits(value)));
    }

    template <SharedInteger T>
    static T bitAnd(const SharedArray<T>& array, std::size_t index, std::type_identity_t<T> value) {
        return std::bit_cast<T>(array.cell(index).fetch_and(bits(value)));
    }

    template <SharedInteger T>
    static T bitOr(const SharedArray<T>& array, std::size_t index, std::type_identity_t<T> value) {
        return std::bit_cast<T>(array.cell(index).fetch_or(bits(value)));
    }

    template <SharedInteger T>
    static T bitXor(const SharedArray<T>& array, std::size_t index, std::type_identity_t<T> value) {
        return std::bit_cast<T>(array.cell(index).fetch_xor(bits(value)));
    }

private:
    template <SharedInteger T>
    static std::make_unsigned_t<T> bits(T value) {
        return std::bit_cast<std::make_unsigned_t<T>>(value);
    }
};

}  // namespace cp3::runtime
