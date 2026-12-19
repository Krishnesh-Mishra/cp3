// =============================================================================
// src/language/typed-arrays/include/cp3/typed_array.hpp - the JS-compat typed-array family
// (D69): the typed views.
//
// The 11 element tags and their coercion matrix, the fixed-size view type
// (`TypedArray<Tag>`: element count + byte offset over a hard `ArrayBuffer`),
// the constructors (`makeTypedArray` / `Of` / `From` / `FromArray` / `View`)
// and the JS method table (`fill` / `subarray` / `slice` / `copyWithin` /
// `reverse` / `indexOf` / `includes` / `join` / `set`), plus the whole-view
// rendering. The umbrella include also pulls cp3/array_extras.hpp (the
// regular-array extras) and cp3/data_view.hpp.
// =============================================================================
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "cp3/array_buffer.hpp"

// Bulk search/fill below uses AVX2 or NEON intrinsics only when the target
// macros prove the ISA is enabled for this translation unit (the same
// compile-time guard pattern the vendored SIMD paths rely on); every other
// target keeps the portable scalar loops further down, bit for bit.
#if defined(__AVX2__)
#include <immintrin.h>
#elif defined(__ARM_NEON)
#include <arm_neon.h>
#endif

namespace cp3::runtime {

// -----------------------------------------------------------------------------
// Element conversion (the per-class coercion matrix)
// -----------------------------------------------------------------------------

inline bool nonFinite(double v) { return std::isnan(v) || std::isinf(v); }

// Integer fast path gate: the truncating double->int64 cast is defined
// exactly when its result fits. If v is in [-2^63, 2^63) then trunc(v) is
// an integer in that range (NaN fails both comparisons, each infinity
// fails one; -2^63 itself fits, +2^63 does not), so the cast is defined
// and yields trunc(v) exactly. Callers take the low bits of the unsigned
// reinterpretation: for a power-of-two modulus M (M divides 2^64) that is
// the positive remainder ((trunc(v) mod M) + M) mod M -- the same value
// the fmod fallback computes, for negative truncations too. Non-finite
// values and |trunc(v)| >= 2^63 keep the fmod path below.
inline bool truncToInt64(double v, std::int64_t& out) {
    if (v >= -9223372036854775808.0 && v < 9223372036854775808.0) {
        out = static_cast<std::int64_t>(v);
        return true;
    }
    return false;
}

inline std::uint8_t toUint8(double v) {
    std::int64_t t = 0;
    if (truncToInt64(v, t)) {
        return static_cast<std::uint8_t>(static_cast<std::uint64_t>(t) &
                                          0xFFu);
    }
    if (nonFinite(v)) return 0;
    double r = std::fmod(std::trunc(v), 256.0);
    if (r < 0) r += 256.0;
    return static_cast<std::uint8_t>(r);
}

inline std::int8_t toInt8(double v) {
    std::int64_t t = 0;
    if (truncToInt64(v, t)) {
        const std::uint64_t u = static_cast<std::uint64_t>(t) & 0xFFu;
        // The same sign adjust as the fmod path, in exact integers.
        return u >= 0x80u
                   ? static_cast<std::int8_t>(static_cast<std::int64_t>(u) -
                                              256LL)
                   : static_cast<std::int8_t>(u);
    }
    if (nonFinite(v)) return 0;
    double r = std::fmod(std::trunc(v), 256.0);
    if (r < 0) r += 256.0;
    if (r >= 128.0) r -= 256.0;
    return static_cast<std::int8_t>(r);
}

// ToUint8Clamp: NaN -> 0, round half to even (the default FP rounding mode).
inline std::uint8_t toUint8Clamped(double v) {
    if (std::isnan(v) || v <= 0.0) return 0;
    if (v >= 255.0) return 255;
    return static_cast<std::uint8_t>(std::nearbyint(v));
}

inline std::uint16_t toUint16(double v) {
    std::int64_t t = 0;
    if (truncToInt64(v, t)) {
        return static_cast<std::uint16_t>(static_cast<std::uint64_t>(t) &
                                           0xFFFFu);
    }
    if (nonFinite(v)) return 0;
    double r = std::fmod(std::trunc(v), 65536.0);
    if (r < 0) r += 65536.0;
    return static_cast<std::uint16_t>(r);
}

inline std::int16_t toInt16(double v) {
    std::int64_t t = 0;
    if (truncToInt64(v, t)) {
        const std::uint64_t u = static_cast<std::uint64_t>(t) & 0xFFFFu;
        // The same sign adjust as the fmod path, in exact integers.
        return u >= 0x8000u
                   ? static_cast<std::int16_t>(static_cast<std::int64_t>(u) -
                                               65536LL)
                   : static_cast<std::int16_t>(u);
    }
    if (nonFinite(v)) return 0;
    double r = std::fmod(std::trunc(v), 65536.0);
    if (r < 0) r += 65536.0;
    if (r >= 32768.0) r -= 65536.0;
    return static_cast<std::int16_t>(r);
}

inline std::uint32_t toUint32(double v) {
    std::int64_t t = 0;
    if (truncToInt64(v, t)) {
        return static_cast<std::uint32_t>(static_cast<std::uint64_t>(t) &
                                           0xFFFFFFFFu);
    }
    if (nonFinite(v)) return 0;
    double r = std::fmod(std::trunc(v), 4294967296.0);
    if (r < 0) r += 4294967296.0;
    return static_cast<std::uint32_t>(r);
}

inline std::int32_t toInt32(double v) {
    std::int64_t t = 0;
    if (truncToInt64(v, t)) {
        const std::uint32_t u =
            static_cast<std::uint32_t>(static_cast<std::uint64_t>(t) &
                                       0xFFFFFFFFu);
        // The same sign adjust as the fmod path, in exact integers.
        return u >= 0x80000000u
                   ? static_cast<std::int32_t>(static_cast<std::int64_t>(u) -
                                                4294967296LL)
                   : static_cast<std::int32_t>(u);
    }
    if (nonFinite(v)) return 0;
    double r = std::fmod(std::trunc(v), 4294967296.0);
    if (r < 0) r += 4294967296.0;
    if (r >= 2147483648.0) r -= 4294967296.0;
    return static_cast<std::int32_t>(r);
}

// 2^64 is not representable in a std::uint64_t, so the 64-bit wrap is computed
// in exact 2^32 chunks (fmod and floor are exact; each chunk fits a double).
inline std::uint64_t toUint64(double v) {
    if (nonFinite(v)) return 0;
    const double t = std::trunc(v);
    double lo = std::fmod(t, 4294967296.0);
    if (lo < 0) lo += 4294967296.0;
    double hi = std::fmod(std::floor(t / 4294967296.0), 4294967296.0);
    if (hi < 0) hi += 4294967296.0;
    return (static_cast<std::uint64_t>(hi) << 32) |
           static_cast<std::uint64_t>(lo);
}

inline std::int64_t toInt64(double v) {
    // C++20 defines the unsigned -> signed conversion as modulo 2^64.
    return static_cast<std::int64_t>(toUint64(v));
}

// -----------------------------------------------------------------------------
// The per-class tags
// -----------------------------------------------------------------------------

struct Int8Tag {
    using Stored = std::int8_t;
    static constexpr std::size_t bytes = 1;
    static const char* name() { return "Int8Array"; }
    static double read(std::int8_t v) { return static_cast<double>(v); }
    static std::int8_t write(double v) { return toInt8(v); }
};

struct Uint8Tag {
    using Stored = std::uint8_t;
    static constexpr std::size_t bytes = 1;
    static const char* name() { return "Uint8Array"; }
    static double read(std::uint8_t v) { return static_cast<double>(v); }
    static std::uint8_t write(double v) { return toUint8(v); }
};

struct Uint8ClampedTag {
    using Stored = std::uint8_t;
    static constexpr std::size_t bytes = 1;
    static const char* name() { return "Uint8ClampedArray"; }
    static double read(std::uint8_t v) { return static_cast<double>(v); }
    static std::uint8_t write(double v) { return toUint8Clamped(v); }
};

struct Int16Tag {
    using Stored = std::int16_t;
    static constexpr std::size_t bytes = 2;
    static const char* name() { return "Int16Array"; }
    static double read(std::int16_t v) { return static_cast<double>(v); }
    static std::int16_t write(double v) { return toInt16(v); }
};

struct Uint16Tag {
    using Stored = std::uint16_t;
    static constexpr std::size_t bytes = 2;
    static const char* name() { return "Uint16Array"; }
    static double read(std::uint16_t v) { return static_cast<double>(v); }
    static std::uint16_t write(double v) { return toUint16(v); }
};

struct Int32Tag {
    using Stored = std::int32_t;
    static constexpr std::size_t bytes = 4;
    static const char* name() { return "Int32Array"; }
    static double read(std::int32_t v) { return static_cast<double>(v); }
    static std::int32_t write(double v) { return toInt32(v); }
};

struct Uint32Tag {
    using Stored = std::uint32_t;
    static constexpr std::size_t bytes = 4;
    static const char* name() { return "Uint32Array"; }
    static double read(std::uint32_t v) { return static_cast<double>(v); }
    static std::uint32_t write(double v) { return toUint32(v); }
};

struct Float32Tag {
    using Stored = float;
    static constexpr std::size_t bytes = 4;
    static const char* name() { return "Float32Array"; }
    static double read(float v) { return static_cast<double>(v); }
    static float write(double v) { return static_cast<float>(v); }
};

struct Float64Tag {
    using Stored = double;
    static constexpr std::size_t bytes = 8;
    static const char* name() { return "Float64Array"; }
    static double read(double v) { return v; }
    static double write(double v) { return v; }
};

struct BigInt64Tag {
    using Stored = std::int64_t;
    static constexpr std::size_t bytes = 8;
    static const char* name() { return "BigInt64Array"; }
    static double read(std::int64_t v) { return static_cast<double>(v); }
    static std::int64_t write(double v) { return toInt64(v); }
};

struct BigUint64Tag {
    using Stored = std::uint64_t;
    static constexpr std::size_t bytes = 8;
    static const char* name() { return "BigUint64Array"; }
    static double read(std::uint64_t v) { return static_cast<double>(v); }
    static std::uint64_t write(double v) { return toUint64(v); }
};

// -----------------------------------------------------------------------------
// TypedArrayData: the fixed-size view over a buffer
// -----------------------------------------------------------------------------

template <class Tag>
class TypedArrayData {
public:
    using Stored = typename Tag::Stored;

    TypedArrayData(Ref<ArrayBuffer> buf, std::size_t offset, std::size_t len)
        : buffer(std::move(buf)), byteOffset(offset), length(len) {}

    std::size_t byteLength() const { return length * sizeof(Stored); }

    const std::uint8_t* bytesAt(std::size_t index) const {
        return buffer->data() + byteOffset + index * sizeof(Stored);
    }
    std::uint8_t* bytesAt(std::size_t index) {
        return buffer->data() + byteOffset + index * sizeof(Stored);
    }

    Stored load(std::size_t index) const {
        Stored out{};
        std::memcpy(&out, bytesAt(index), sizeof(Stored));
        return out;
    }
    void store(std::size_t index, Stored value) {
        std::memcpy(bytesAt(index), &value, sizeof(Stored));
    }

    Ref<ArrayBuffer> buffer;
    std::size_t byteOffset = 0;
    std::size_t length = 0;
};

template <class Tag>
using TypedArray = Ref<TypedArrayData<Tag>>;

// Typed-array views store bytes. Give C live objects of the exact parameter
// type and copy writable values back through the view's original offset.
template <class Pointer, class Tag>
class NativeTypedArray {
    using Native = std::remove_cv_t<std::remove_pointer_t<Pointer>>;
public:
    explicit NativeTypedArray(TypedArray<Tag> view)
        : view_(std::move(view)), values_(view_->length) {
        for (std::size_t i = 0; i < values_.size(); ++i) values_[i] = static_cast<Native>(view_->load(i));
    }

    NativeTypedArray(const NativeTypedArray&) = delete;
    NativeTypedArray& operator=(const NativeTypedArray&) = delete;

    ~NativeTypedArray() {
        if constexpr (!std::is_const_v<std::remove_pointer_t<Pointer>>) {
            for (std::size_t i = 0; i < values_.size(); ++i) {
                view_->store(i, static_cast<typename Tag::Stored>(values_[i]));
            }
        }
    }

    Pointer data() { return values_.data(); }
    std::size_t size() const { return values_.size(); }

private:
    TypedArray<Tag> view_;
    std::vector<Native> values_;
};

// `new Int8Array(n)`: a fresh zero-filled buffer of n elements.
template <class Tag>
TypedArray<Tag> makeTypedArraySized(std::size_t len) {
    if (len > (std::numeric_limits<std::size_t>::max)() / sizeof(typename Tag::Stored)) {
        typedArrayPanic("Invalid typed array length");
    }
    auto buf = makeRef<ArrayBuffer>(len * sizeof(typename Tag::Stored));
    return makeRef<TypedArrayData<Tag>>(buf, 0, len);
}

template <class Tag>
TypedArray<Tag> makeTypedArray(double length) {
    return makeTypedArraySized<Tag>(toIndex(length, "Invalid typed array length"));
}

// `new Int8Array([...])`: copy the values into a fresh buffer.
template <class Tag>
TypedArray<Tag> makeTypedArrayOf(std::initializer_list<double> values) {
    TypedArray<Tag> out = makeTypedArray<Tag>(static_cast<double>(values.size()));
    std::size_t i = 0;
    for (double v : values) out->store(i++, Tag::write(v));
    return out;
}

// `new Int8Array(numberArray)`: element copy from a cp3 `number[]`.
template <class Tag>
TypedArray<Tag> makeTypedArrayFromArray(const Array<double>& values) {
    TypedArray<Tag> out = makeTypedArray<Tag>(static_cast<double>(values->size()));
    for (std::size_t i = 0; i < values->size(); ++i) {
        out->store(i, Tag::write((*values)[i]));
    }
    return out;
}

// `new Int8Array(otherTyped)`: element copy across classes (or the same one).
template <class Tag, class SrcTag>
TypedArray<Tag> makeTypedArrayFrom(const TypedArray<SrcTag>& src) {
    TypedArray<Tag> out = makeTypedArray<Tag>(static_cast<double>(src->length));
    if constexpr (std::is_same_v<Tag, SrcTag>) {
        // Same-class copy: the stored bytes move unchanged.
        if (src->length != 0) {
            std::memcpy(out->bytesAt(0), src->bytesAt(0),
                        src->length * sizeof(typename Tag::Stored));
        }
        return out;
    }
    for (std::size_t i = 0; i < src->length; ++i) {
        out->store(i, Tag::write(SrcTag::read(src->load(i))));
    }
    return out;
}

// `new Int8Array(buffer)` / `(buffer, offset)` / `(buffer, offset, length)`.
template <class Tag>
TypedArray<Tag> makeTypedArrayView(const Ref<ArrayBuffer>& buffer,
                                   double byteOffset) {
    constexpr std::size_t kElement = sizeof(typename Tag::Stored);
    const std::size_t off = viewOffset(byteOffset, buffer->byteLength(), kElement);
    const std::size_t len =
        viewCount(buffer->byteLength(), off, kElement, std::nullopt);
    return makeRef<TypedArrayData<Tag>>(buffer, off, len);
}

template <class Tag>
TypedArray<Tag> makeTypedArrayView(const Ref<ArrayBuffer>& buffer,
                                   double byteOffset, double length) {
    constexpr std::size_t kElement = sizeof(typename Tag::Stored);
    const std::size_t off = viewOffset(byteOffset, buffer->byteLength(), kElement);
    const std::size_t len =
        viewCount(buffer->byteLength(), off, kElement, length);
    return makeRef<TypedArrayData<Tag>>(buffer, off, len);
}

// -----------------------------------------------------------------------------
// Indexed access
// -----------------------------------------------------------------------------

// An index is an element position only when it is a non-negative integer
// strictly inside the view (NaN, infinities, fractions and negatives are not).
inline bool indexInRange(double index, std::size_t length) {
    if (std::isnan(index) || std::isinf(index)) return false;
    const double t = std::trunc(index);
    return t == index && t >= 0.0 && t < static_cast<double>(length);
}

template <class Tag>
std::optional<double> typedArrayAt(const TypedArray<Tag>& a, double index) {
    // `ta.at(index)` (D99): relative like plain arrays — negative counts
    // back from the end (NaN reads as 0, JS ToIntegerOrInfinity), anything
    // still out of range is `undefined` (nullopt), never a panic.
    if (std::isnan(index)) index = 0.0;
    double i = std::trunc(index);
    if (i < 0.0) i += static_cast<double>(a->length);
    if (!(i >= 0.0) || i >= static_cast<double>(a->length)) return std::nullopt;
    return Tag::read(a->load(static_cast<std::size_t>(i)));
}

// The bracket read (`ta[i]`, the optional-shaped path): integer indexes
// only (a fractional or NaN index is missing, as JS property access), but a
// negative integer counts back from the end (D99) — unlike JS brackets,
// consistently with plain-array brackets in CP3.
template <class Tag>
std::optional<double> typedArrayAtBracket(const TypedArray<Tag>& a, double index) {
    if (std::isnan(index) || std::trunc(index) != index) return std::nullopt;
    double i = index;
    if (i < 0.0) i += static_cast<double>(a->length);
    if (!(i >= 0.0) || i >= static_cast<double>(a->length)) return std::nullopt;
    return Tag::read(a->load(static_cast<std::size_t>(i)));
}

// The refined read: a statically in-range literal index; anything else panics.
template <class Tag>
double typedArrayAtChecked(const TypedArray<Tag>& a, double index) {
    double i = index;
    if (!std::isnan(i) && std::trunc(i) == i && i < 0.0) {
        i += static_cast<double>(a->length);
    }
    if (!indexInRange(i, a->length)) typedArrayPanic("Index out of range");
    return Tag::read(a->load(static_cast<std::size_t>(i)));
}

// A write outside the view is ignored (JS), like a fractional or negative one.
template <class Tag>
void typedArrayWriteAt(const TypedArray<Tag>& a, double index, double value) {
    if (!indexInRange(index, a->length)) return;
    a->store(static_cast<std::size_t>(index), Tag::write(value));
}

// -----------------------------------------------------------------------------
// Methods (fill / subarray / slice / copyWithin / reverse / indexOf /
// includes / join / set)
// -----------------------------------------------------------------------------

// The relative-index helpers (relativeIndex/startIndex/endIndex) live in
// cp3/array_buffer.hpp, included above: the buffer `.slice` needs them too.

namespace detail {

// The bit pattern of a stored element as the unsigned (or signed) lane of
// the same width: equality of patterns is equality of integer values.
template <class U, class S>
U typedBitsOf(const S& value) {
    U bits{};
    std::memcpy(&bits, &value, sizeof(U));
    return bits;
}

// The needle for a bulk search, when one exists: the stored form of `value`
// only counts when reading it back gives `value` exactly, so every element
// the scalar loop would call equal is exactly the stored needle (and vice
// versa). Anything else - a fractional, out-of-range or NaN needle, a
// float the value does not round-trip through - keeps the scalar loop.
template <class Tag>
bool typedSearchNeedle(double value, bool sameValueZero,
                       typename Tag::Stored& needle) {
    using Stored = typename Tag::Stored;
    if (sameValueZero && std::isnan(value)) return false;
    if constexpr (std::is_same_v<Stored, std::int64_t> ||
                  std::is_same_v<Stored, std::uint64_t>) {
        // Above 2^53 several stored 64-bit values round to one double, so
        // a bit-exact search could pass the first scalar match. Below 2^53
        // the double spacing is 1 and the read-back map is injective.
        if (!(std::fabs(value) < 9007199254740992.0)) return false;
    }
    needle = Tag::write(value);
    return Tag::read(needle) == value;
}

template <class Tag>
bool typedSearchHit(const TypedArray<Tag>& a, std::size_t index, double value,
                    bool sameValueZero) {
    const double read = Tag::read(a->load(index));
    return sameValueZero
               ? (read == value || (std::isnan(read) && std::isnan(value)))
               : read == value;
}

// Bulk equality scan from `start`. Returns true when the scan was handled
// here (`found` is the first matching index, or `a->length` when there is
// none) and false when the caller must keep the scalar loop. A SIMD hit is
// always confirmed by the scalar predicate over that block, so the result
// is the scalar loop's result either way; single-byte views go through
// `memchr`, whose libc implementation dispatches to AVX2/NEON itself.
template <class Tag>
bool typedBulkSearch(const TypedArray<Tag>& a, double value,
                     bool sameValueZero, std::size_t start,
                     std::size_t& found) {
    using Stored = typename Tag::Stored;
    if (start >= a->length) return false;
    Stored needle{};
    if (!typedSearchNeedle<Tag>(value, sameValueZero, needle)) return false;
    const std::size_t remaining = a->length - start;
    const std::uint8_t* base = a->bytesAt(start);
    found = a->length;
    if constexpr (sizeof(Stored) == 1) {
        const void* hit = std::memchr(
            base, typedBitsOf<std::uint8_t>(needle), remaining);
        if (hit != nullptr) {
            found = start +
                    static_cast<std::size_t>(static_cast<const std::uint8_t*>(
                                                 hit) -
                                             base);
        }
        return true;
    }
#if defined(__AVX2__)
  if constexpr (sizeof(Stored) > 1) {
    constexpr std::size_t kBlockElems = 32 / sizeof(Stored);
    if (remaining < kBlockElems) return false;
    std::size_t off = 0;
    for (; off + kBlockElems <= remaining; off += kBlockElems) {
        const std::uint8_t* block = base + off * sizeof(Stored);
        int mask = 0;
        if constexpr (sizeof(Stored) == 2) {
            const __m256i chunk = _mm256_loadu_si256(
                reinterpret_cast<const __m256i*>(block));
            mask = _mm256_movemask_epi8(_mm256_cmpeq_epi16(
                chunk, _mm256_set1_epi16(typedBitsOf<std::int16_t>(needle))));
        } else if constexpr (sizeof(Stored) == 4) {
            if constexpr (std::is_same_v<Stored, float>) {
                mask = _mm256_movemask_ps(_mm256_cmpeq_ps(
                    _mm256_loadu_ps(reinterpret_cast<const float*>(block)),
                    _mm256_set1_ps(needle)));
            } else {
                mask = _mm256_movemask_epi8(_mm256_cmpeq_epi32(
                    _mm256_loadu_si256(reinterpret_cast<const __m256i*>(block)),
                    _mm256_set1_epi32(typedBitsOf<std::int32_t>(needle))));
            }
        } else {
            if constexpr (std::is_same_v<Stored, double>) {
                mask = _mm256_movemask_pd(_mm256_cmpeq_pd(
                    _mm256_loadu_pd(reinterpret_cast<const double*>(block)),
                    _mm256_set1_pd(needle)));
            } else {
                mask = _mm256_movemask_epi8(_mm256_cmpeq_epi64(
                    _mm256_loadu_si256(reinterpret_cast<const __m256i*>(block)),
                    _mm256_set1_epi64x(static_cast<long long>(
                        typedBitsOf<std::int64_t>(needle)))));
            }
        }
        if (mask == 0) continue;
        for (std::size_t k = 0; k < kBlockElems; ++k) {
            if (typedSearchHit<Tag>(a, start + off + k, value,
                                    sameValueZero)) {
                found = start + off + k;
                return true;
            }
        }
    }
    for (; off < remaining; ++off) {
        if (typedSearchHit<Tag>(a, start + off, value, sameValueZero)) {
            found = start + off;
            return true;
        }
    }
    return true;
  }
    return false;
#elif defined(__ARM_NEON)
  if constexpr (sizeof(Stored) > 1) {
    constexpr std::size_t kBlockElems = 16 / sizeof(Stored);
    if (remaining < kBlockElems) return false;
    std::size_t off = 0;
    for (; off + kBlockElems <= remaining; off += kBlockElems) {
        const std::uint8_t* block = base + off * sizeof(Stored);
        std::uint8_t maskBytes[16] = {};
        if constexpr (sizeof(Stored) == 2) {
            vst1q_u8(maskBytes,
                     vreinterpretq_u8_u16(vceqq_u16(
                         vld1q_u16(reinterpret_cast<const std::uint16_t*>(block)),
                         vdupq_n_u16(typedBitsOf<std::uint16_t>(needle)))));
        } else if constexpr (sizeof(Stored) == 4) {
            if constexpr (std::is_same_v<Stored, float>) {
                vst1q_u8(maskBytes,
                         vreinterpretq_u8_f32(vceqq_f32(
                             vld1q_f32(reinterpret_cast<const float*>(block)),
                             vdupq_n_f32(needle))));
            } else {
                vst1q_u8(maskBytes,
                         vreinterpretq_u8_u32(vceqq_u32(
                             vld1q_u32(reinterpret_cast<const std::uint32_t*>(block)),
                             vdupq_n_u32(typedBitsOf<std::uint32_t>(needle)))));
            }
        } else {
            if constexpr (std::is_same_v<Stored, double>) {
                vst1q_u8(maskBytes,
                         vreinterpretq_u8_f64(vceqq_f64(
                             vld1q_f64(reinterpret_cast<const double*>(block)),
                             vdupq_n_f64(needle))));
            } else {
                vst1q_u8(maskBytes,
                         vreinterpretq_u8_u64(vceqq_u64(
                             vld1q_u64(reinterpret_cast<const std::uint64_t*>(block)),
                             vdupq_n_u64(typedBitsOf<std::uint64_t>(needle)))));
            }
        }
        bool any = false;
        for (std::uint8_t byte : maskBytes) any = any || byte != 0;
        if (!any) continue;
        for (std::size_t k = 0; k < kBlockElems; ++k) {
            if (typedSearchHit<Tag>(a, start + off + k, value,
                                    sameValueZero)) {
                found = start + off + k;
                return true;
            }
        }
    }
    for (; off < remaining; ++off) {
        if (typedSearchHit<Tag>(a, start + off, value, sameValueZero)) {
            found = start + off;
            return true;
        }
    }
    return true;
  }
    return false;
#else
    (void)found;
    return false;
#endif
}

// Write `count` copies of `stored` starting at `dst` (the `fill` bulk path:
// `memset` for single-byte elements, a vector-width broadcast store where
// the ISA macros allow it, and a repeating-word store elsewhere). The
// bytes written are exactly the scalar loop's, element for element.
template <class Tag>
void typedBulkFill(std::uint8_t* dst, typename Tag::Stored stored,
                   std::size_t count) {
    using Stored = typename Tag::Stored;
    if (count == 0) return;
    if constexpr (sizeof(Stored) == 1) {
        std::memset(dst, typedBitsOf<std::uint8_t>(stored), count);
        return;
    }
    std::size_t done = 0;
#if defined(__AVX2__)
  if constexpr (sizeof(Stored) > 1) {
    constexpr std::size_t kBlockElems = 32 / sizeof(Stored);
    if constexpr (sizeof(Stored) == 2) {
        const __m256i vec = _mm256_set1_epi16(
            typedBitsOf<std::int16_t>(stored));
        for (; done + kBlockElems <= count; done += kBlockElems) {
            _mm256_storeu_si256(
                reinterpret_cast<__m256i*>(dst + done * sizeof(Stored)), vec);
        }
    } else if constexpr (sizeof(Stored) == 4) {
        if constexpr (std::is_same_v<Stored, float>) {
            const __m256 vec = _mm256_set1_ps(stored);
            for (; done + kBlockElems <= count; done += kBlockElems) {
                _mm256_storeu_ps(
                    reinterpret_cast<float*>(dst + done * sizeof(Stored)), vec);
            }
        } else {
            const __m256i vec = _mm256_set1_epi32(
                typedBitsOf<std::int32_t>(stored));
            for (; done + kBlockElems <= count; done += kBlockElems) {
                _mm256_storeu_si256(
                    reinterpret_cast<__m256i*>(dst + done * sizeof(Stored)), vec);
            }
        }
    } else {
        if constexpr (std::is_same_v<Stored, double>) {
            const __m256d vec = _mm256_set1_pd(stored);
            for (; done + kBlockElems <= count; done += kBlockElems) {
                _mm256_storeu_pd(
                    reinterpret_cast<double*>(dst + done * sizeof(Stored)), vec);
            }
        } else {
            const __m256i vec = _mm256_set1_epi64x(static_cast<long long>(
                typedBitsOf<std::int64_t>(stored)));
            for (; done + kBlockElems <= count; done += kBlockElems) {
                _mm256_storeu_si256(
                    reinterpret_cast<__m256i*>(dst + done * sizeof(Stored)), vec);
            }
        }
    }
  }
#elif defined(__ARM_NEON)
  if constexpr (sizeof(Stored) > 1) {
    constexpr std::size_t kBlockElems = 16 / sizeof(Stored);
    if constexpr (sizeof(Stored) == 2) {
        const uint16x8_t vec =
            vdupq_n_u16(typedBitsOf<std::uint16_t>(stored));
        for (; done + kBlockElems <= count; done += kBlockElems) {
            vst1q_u16(
                reinterpret_cast<std::uint16_t*>(dst + done * sizeof(Stored)),
                vec);
        }
    } else if constexpr (sizeof(Stored) == 4) {
        if constexpr (std::is_same_v<Stored, float>) {
            const float32x4_t vec = vdupq_n_f32(stored);
            for (; done + kBlockElems <= count; done += kBlockElems) {
                vst1q_f32(
                    reinterpret_cast<float*>(dst + done * sizeof(Stored)), vec);
            }
        } else {
            const uint32x4_t vec =
                vdupq_n_u32(typedBitsOf<std::uint32_t>(stored));
            for (; done + kBlockElems <= count; done += kBlockElems) {
                vst1q_u32(
                    reinterpret_cast<std::uint32_t*>(dst + done * sizeof(Stored)),
                    vec);
            }
        }
    } else {
        if constexpr (std::is_same_v<Stored, double>) {
            const float64x2_t vec = vdupq_n_f64(stored);
            for (; done + kBlockElems <= count; done += kBlockElems) {
                vst1q_f64(
                    reinterpret_cast<double*>(dst + done * sizeof(Stored)), vec);
            }
        } else {
            const uint64x2_t vec =
                vdupq_n_u64(typedBitsOf<std::uint64_t>(stored));
            for (; done + kBlockElems <= count; done += kBlockElems) {
                vst1q_u64(
                    reinterpret_cast<std::uint64_t*>(dst + done * sizeof(Stored)),
                    vec);
            }
        }
    }
  }
#else
    // Repeating-word store: one 8-byte pattern holding the stored element
    // in every lane, then a scalar tail.
    std::uint8_t storedBytes[sizeof(Stored)];
    std::memcpy(storedBytes, &stored, sizeof(Stored));
    std::uint8_t pattern[8];
    for (std::size_t i = 0; i < sizeof(pattern); ++i) {
        pattern[i] = storedBytes[i % sizeof(Stored)];
    }
    const std::size_t totalBytes = count * sizeof(Stored);
    std::size_t doneBytes = 0;
    for (; doneBytes + sizeof(pattern) <= totalBytes;
         doneBytes += sizeof(pattern)) {
        std::memcpy(dst + doneBytes, pattern, sizeof(pattern));
    }
    done = doneBytes / sizeof(Stored);
#endif
    for (; done < count; ++done) {
        std::memcpy(dst + done * sizeof(Stored), &stored, sizeof(Stored));
    }
}

}  // namespace detail

template <class Tag>
TypedArray<Tag> typedArrayFill(const TypedArray<Tag>& a, double value,
                               double start = 0.0,
                               std::optional<double> end = std::nullopt) {
    const typename Tag::Stored stored = Tag::write(value);
    const std::size_t from = startIndex(start, a->length);
    const std::size_t to = endIndex(end, a->length);
    if (to > from) detail::typedBulkFill<Tag>(a->bytesAt(from), stored, to - from);
    return a;
}

// `subarray` shares the receiver's buffer and bytes.
template <class Tag>
TypedArray<Tag> typedArraySubarray(const TypedArray<Tag>& a, double begin = 0.0,
                                   std::optional<double> end = std::nullopt) {
    const std::size_t from = startIndex(begin, a->length);
    const std::size_t to = endIndex(end, a->length);
    const std::size_t count = to > from ? to - from : 0;
    return makeRef<TypedArrayData<Tag>>(
        a->buffer, a->byteOffset + from * sizeof(typename Tag::Stored), count);
}

// `slice` copies into a fresh buffer.
template <class Tag>
TypedArray<Tag> typedArraySlice(const TypedArray<Tag>& a, double begin = 0.0,
                                std::optional<double> end = std::nullopt) {
    const std::size_t from = startIndex(begin, a->length);
    const std::size_t to = endIndex(end, a->length);
    const std::size_t count = to > from ? to - from : 0;
    TypedArray<Tag> out = makeTypedArray<Tag>(static_cast<double>(count));
    if (count != 0) {
        std::memcpy(out->bytesAt(0), a->bytesAt(from),
                    count * sizeof(typename Tag::Stored));
    }
    return out;
}

template <class Tag>
TypedArray<Tag> typedArrayCopyWithin(const TypedArray<Tag>& a, double target,
                                     double start = 0.0,
                                     std::optional<double> end = std::nullopt) {
    const std::size_t to = relativeIndex(target, a->length);
    const std::size_t from = startIndex(start, a->length);
    const std::size_t last = endIndex(end, a->length);
    const std::size_t count =
        last > from ? std::min(last - from, a->length - to) : 0;
    if (count != 0) {
        std::memmove(a->bytesAt(to), a->bytesAt(from),
                     count * sizeof(typename Tag::Stored));
    }
    return a;
}

template <class Tag>
TypedArray<Tag> typedArrayReverse(const TypedArray<Tag>& a) {
    for (std::size_t i = 0, j = a->length; i + 1 < j; ++i, --j) {
        const typename Tag::Stored lo = a->load(i);
        a->store(i, a->load(j - 1));
        a->store(j - 1, lo);
    }
    return a;
}

// The result is the std signed-index width (`isize`/`ptrdiff_t`, canonical
// `i64`): an element position or -1 when absent. Codegen casts to `double`
// only in a TypeScript project. The `from` index keeps the JS `double`
// semantics (truncate, NaN -> 0, negatives count from the end).
template <class Tag>
std::int64_t typedArrayIndexOf(const TypedArray<Tag>& a, double value,
                               double from = 0.0) {
    const std::size_t start = startIndex(from, a->length);
    std::size_t found = a->length;
    if (detail::typedBulkSearch<Tag>(a, value, false, start, found)) {
        return found < a->length ? static_cast<std::int64_t>(found) : -1;
    }
    for (std::size_t i = start; i < a->length; ++i) {
        if (Tag::read(a->load(i)) == value) {
            return static_cast<std::int64_t>(i);
        }
    }
    return -1;
}

template <class Tag>
bool typedArrayIncludes(const TypedArray<Tag>& a, double value,
                        double from = 0.0) {
    const std::size_t start = startIndex(from, a->length);
    std::size_t found = a->length;
    if (detail::typedBulkSearch<Tag>(a, value, true, start, found)) {
        return found < a->length;
    }
    for (std::size_t i = start; i < a->length; ++i) {
        const double v = Tag::read(a->load(i));
        if (v == value || (std::isnan(v) && std::isnan(value))) return true;
    }
    return false;
}

template <class Tag>
std::string typedArrayJoin(const TypedArray<Tag>& a,
                           const std::string& sep = std::string(",")) {
    std::string out;
    for (std::size_t i = 0; i < a->length; ++i) {
        if (i != 0) out += sep;
        out += toString(Tag::read(a->load(i)));
    }
    return out;
}

// The `set` offset: ToIntegerOrInfinity semantics, then the whole source must
// fit (a mismatch panics, like the spec).
template <class Tag>
std::size_t setStart(const TypedArray<Tag>& a, std::size_t count, double offset) {
    if (std::isnan(offset)) offset = 0.0;
    if (offset < 0 || std::isinf(offset)) {
        typedArrayPanic("set offset out of range");
    }
    const double t = std::trunc(offset);
    if (t + static_cast<double>(count) > static_cast<double>(a->length)) {
        typedArrayPanic("set source is too large");
    }
    return static_cast<std::size_t>(t);
}

template <class Tag>
void typedArraySetFromArray(const TypedArray<Tag>& a, const Array<double>& src,
                            double offset = 0.0) {
    const std::size_t at = setStart(a, src->size(), offset);
    for (std::size_t i = 0; i < src->size(); ++i) {
        a->store(at + i, Tag::write((*src)[i]));
    }
}

template <class Tag, class SrcTag>
void typedArraySetFrom(const TypedArray<Tag>& a,
                       const TypedArray<SrcTag>& src, double offset = 0.0) {
    const std::size_t at = setStart(a, src->length, offset);
    if constexpr (std::is_same_v<Tag, SrcTag>) {
        // Same-class copy moves the stored bytes, except for one overlap
        // the element loop below smears: a destination ahead of the source
        // inside the same buffer overwrites elements not yet read. Keep
        // that exact order there; everywhere else `memmove` is identical.
        const std::size_t lenBytes = src->length * sizeof(typename Tag::Stored);
        const bool aheadOverlap =
            a->buffer.get() == src->buffer.get() &&
            a->byteOffset + at * sizeof(typename Tag::Stored) >
                src->byteOffset &&
            a->byteOffset + at * sizeof(typename Tag::Stored) <
                src->byteOffset + lenBytes;
        if (!aheadOverlap) {
            if (lenBytes != 0) {
                std::memmove(a->bytesAt(at), src->bytesAt(0), lenBytes);
            }
            return;
        }
    }
    for (std::size_t i = 0; i < src->length; ++i) {
        a->store(at + i, Tag::write(SrcTag::read(src->load(i))));
    }
}

// -----------------------------------------------------------------------------
// Rendering (console.log of a whole typed array): "Float32Array(2) [1.5, 2.5]"
// -----------------------------------------------------------------------------

template <class Tag>
std::string typedArrayText(const TypedArray<Tag>& a) {
    std::string out = std::string(Tag::name()) + "(" + std::to_string(a->length) +
                      ") [";
    for (std::size_t i = 0; i < a->length; ++i) {
        if (i != 0) out += ", ";
        out += toString(Tag::read(a->load(i)));
    }
    out += "]";
    return out;
}

}  // namespace cp3::runtime

// The umbrella: one include pulls the whole family (D69).
#include "cp3/array_extras.hpp"
#include "cp3/data_view.hpp"
