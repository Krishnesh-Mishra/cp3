// =============================================================================
// src/language/typed-arrays/include/cp3/data_view.hpp - DataView (D69).
//
// The unaligned byte-wise view: `makeDataView` (offset / length defaults), the
// `dvGet*` / `dvSet*` families and the big-endian default the corpus pins (an
// explicit `true` littleEndian flips a multi-byte access). Part of the
// JS-compat typed-array family; pulled by cp3/typed_array.hpp.
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <bit>
#include <optional>
#include <type_traits>

#include "cp3/array_buffer.hpp"

namespace cp3::runtime {

// -----------------------------------------------------------------------------
// DataView (unaligned access is byte-wise; big-endian by default)
// -----------------------------------------------------------------------------

class DataView {
public:
    DataView(Ref<ArrayBuffer> buf, std::size_t off, std::size_t len)
        : buffer(std::move(buf)), byteOffset(off), byteLength(len),
          rawData(off == 0 ? buffer->data() : buffer->data() + off) {}

    Ref<ArrayBuffer> buffer;
    std::size_t byteOffset = 0;
    std::size_t byteLength = 0;
    // ArrayBuffer's storage cannot resize. Keep its byte base alongside the
    // owning Ref so repeated DataView reads avoid following buffer->data().
    std::uint8_t* const rawData;
};

inline Ref<DataView> makeDataView(const Ref<ArrayBuffer>& buffer) {
    return makeRef<DataView>(buffer, std::size_t(0), buffer->byteLength());
}

inline Ref<DataView> makeDataView(const Ref<ArrayBuffer>& buffer,
                                  double byteOffset) {
    const std::size_t off = viewOffset(byteOffset, buffer->byteLength(), 1);
    return makeRef<DataView>(buffer, off, buffer->byteLength() - off);
}

inline Ref<DataView> makeDataView(const Ref<ArrayBuffer>& buffer,
                                  double byteOffset, double byteLength) {
    const std::size_t off = viewOffset(byteOffset, buffer->byteLength(), 1);
    const std::size_t len =
        viewCount(buffer->byteLength(), off, 1, byteLength);
    return makeRef<DataView>(buffer, off, len);
}

// The byte range of an access, after the offset and the width are checked
// against the view (not the buffer: DataView bounds are view-relative).
inline std::uint8_t* dvBytes(const Ref<DataView>& dv, double offset,
                             std::size_t width) {
    if (std::isnan(offset)) offset = 0.0;
    if (offset < 0 || std::isinf(offset)) {
        typedArrayPanic("DataView offset out of range");
    }
    const double t = std::trunc(offset);
    if (t + static_cast<double>(width) > static_cast<double>(dv->byteLength)) {
        typedArrayPanic("DataView access is outside the view");
    }
    return dv->rawData + static_cast<std::size_t>(t);
}

// Native integer offsets need no JS number conversion (truncation, NaN and
// infinity checks). Keep the view bounds check, but do it without converting
// the induction variable to double. This overload is especially useful for
// generated counted loops over a DataView.
template <class Integer,
          std::enable_if_t<std::is_integral_v<Integer>, int> = 0>
inline std::uint8_t* dvBytes(const Ref<DataView>& dv, Integer offset,
                             std::size_t width) {
    if constexpr (std::is_signed_v<Integer>) {
        if (offset < 0) typedArrayPanic("DataView offset out of range");
    }
    const std::uintmax_t start = static_cast<std::uintmax_t>(offset);
    if (start > dv->byteLength || width > dv->byteLength - start) {
        typedArrayPanic("DataView access is outside the view");
    }
    return dv->rawData + static_cast<std::size_t>(start);
}

// Byteswap helpers for the fixed-width paths below: std::byteswap (C++23,
// the project standard) first, then the GCC/Clang builtin, then a manual
// shift/or fallback (e.g. MSVC) that compilers recognize as a bswap.
namespace dv_detail {

inline std::uint16_t bswap16(std::uint16_t v) noexcept {
#if defined(__cpp_lib_byteswap) && __cpp_lib_byteswap >= 202207L
    return std::byteswap(v);
#elif defined(__has_builtin)
# if __has_builtin(__builtin_bswap16)
    return static_cast<std::uint16_t>(__builtin_bswap16(v));
# else
    return static_cast<std::uint16_t>((v << 8) | (v >> 8));
# endif
#else
    return static_cast<std::uint16_t>((v << 8) | (v >> 8));
#endif
}

inline std::uint32_t bswap32(std::uint32_t v) noexcept {
#if defined(__cpp_lib_byteswap) && __cpp_lib_byteswap >= 202207L
    return std::byteswap(v);
#elif defined(__has_builtin)
# if __has_builtin(__builtin_bswap32)
    return static_cast<std::uint32_t>(__builtin_bswap32(v));
# else
    return ((v & 0x000000FFu) << 24) | ((v & 0x0000FF00u) << 8) |
           ((v & 0x00FF0000u) >> 8) | ((v & 0xFF000000u) >> 24);
# endif
#else
    return ((v & 0x000000FFu) << 24) | ((v & 0x0000FF00u) << 8) |
           ((v & 0x00FF0000u) >> 8) | ((v & 0xFF000000u) >> 24);
#endif
}

inline std::uint64_t bswap64(std::uint64_t v) noexcept {
#if defined(__cpp_lib_byteswap) && __cpp_lib_byteswap >= 202207L
    return std::byteswap(v);
#elif defined(__has_builtin)
# if __has_builtin(__builtin_bswap64)
    return static_cast<std::uint64_t>(__builtin_bswap64(v));
# else
    return ((v & 0x00000000000000FFull) << 56) |
           ((v & 0x000000000000FF00ull) << 40) |
           ((v & 0x0000000000FF0000ull) << 24) |
           ((v & 0x00000000FF000000ull) << 8) |
           ((v & 0x000000FF00000000ull) >> 8) |
           ((v & 0x0000FF0000000000ull) >> 24) |
           ((v & 0x00FF000000000000ull) >> 40) |
           ((v & 0xFF00000000000000ull) >> 56);
# endif
#else
    return ((v & 0x00000000000000FFull) << 56) |
           ((v & 0x000000000000FF00ull) << 40) |
           ((v & 0x0000000000FF0000ull) << 24) |
           ((v & 0x00000000FF000000ull) << 8) |
           ((v & 0x000000FF00000000ull) >> 8) |
           ((v & 0x0000FF0000000000ull) >> 24) |
           ((v & 0x00FF000000000000ull) >> 40) |
           ((v & 0xFF00000000000000ull) >> 56);
#endif
}

}  // namespace dv_detail

// Single-access loads/stores: one memcpy of the fixed width (unaligned-safe;
// memcpy to/from a local integer is strict-aliasing-safe) plus a byteswap
// when the requested order differs from the host's. The switch on the
// runtime width makes each fixed-width path structural: literal-width
// callers fold the dead cases away when inlined, and a non-inlined call
// still avoids the per-byte loop. Widths outside {1,2,4,8} keep the
// original byte loop (no caller uses them; defined only for width <= 8,
// as before). The integer temporaries are locals, so source and
// destination can never overlap.
inline std::uint64_t dvLoad(const std::uint8_t* p, std::size_t width,
                            bool littleEndian) {
    constexpr bool hostLittleEndian =
        std::endian::native == std::endian::little;
    const bool swap = littleEndian != hostLittleEndian;
    switch (width) {
        case 1: {
            std::uint8_t v = 0;
            std::memcpy(&v, p, sizeof(v));
            return v;
        }
        case 2: {
            std::uint16_t v = 0;
            std::memcpy(&v, p, sizeof(v));
            return swap ? dv_detail::bswap16(v) : v;
        }
        case 4: {
            std::uint32_t v = 0;
            std::memcpy(&v, p, sizeof(v));
            return swap ? dv_detail::bswap32(v) : v;
        }
        case 8: {
            std::uint64_t v = 0;
            std::memcpy(&v, p, sizeof(v));
            return swap ? dv_detail::bswap64(v) : v;
        }
        default:
            break;
    }
    std::uint64_t out = 0;
    for (std::size_t i = 0; i < width; ++i) {
        const std::size_t shift = littleEndian ? i : (width - 1 - i);
        out |= static_cast<std::uint64_t>(p[i]) << (8 * shift);
    }
    return out;
}

inline void dvStore(std::uint8_t* p, std::size_t width, std::uint64_t value,
                    bool littleEndian) {
    constexpr bool hostLittleEndian =
        std::endian::native == std::endian::little;
    const bool swap = littleEndian != hostLittleEndian;
    switch (width) {
        case 1: {
            const std::uint8_t v = static_cast<std::uint8_t>(value);
            std::memcpy(p, &v, sizeof(v));
            return;
        }
        case 2: {
            std::uint16_t v = static_cast<std::uint16_t>(value);
            if (swap) v = dv_detail::bswap16(v);
            std::memcpy(p, &v, sizeof(v));
            return;
        }
        case 4: {
            std::uint32_t v = static_cast<std::uint32_t>(value);
            if (swap) v = dv_detail::bswap32(v);
            std::memcpy(p, &v, sizeof(v));
            return;
        }
        case 8: {
            std::uint64_t v = value;
            if (swap) v = dv_detail::bswap64(v);
            std::memcpy(p, &v, sizeof(v));
            return;
        }
        default:
            break;
    }
    for (std::size_t i = 0; i < width; ++i) {
        const std::size_t shift = littleEndian ? i : (width - 1 - i);
        p[i] = static_cast<std::uint8_t>((value >> (8 * shift)) & 0xFFu);
    }
}

inline double dvGetUint8(const Ref<DataView>& dv, double offset) {
    return static_cast<double>(dvLoad(dvBytes(dv, offset, 1), 1, false));
}

template <class Integer,
          std::enable_if_t<std::is_integral_v<Integer>, int> = 0>
inline double dvGetUint8(const Ref<DataView>& dv, Integer offset) {
    return static_cast<double>(dvLoad(dvBytes(dv, offset, 1), 1, false));
}

inline double dvGetInt8(const Ref<DataView>& dv, double offset) {
    return static_cast<double>(
        static_cast<std::int8_t>(dvLoad(dvBytes(dv, offset, 1), 1, false)));
}

template <class Integer,
          std::enable_if_t<std::is_integral_v<Integer>, int> = 0>
inline double dvGetInt8(const Ref<DataView>& dv, Integer offset) {
    return static_cast<double>(
        static_cast<std::int8_t>(dvLoad(dvBytes(dv, offset, 1), 1, false)));
}

inline double dvGetUint16(const Ref<DataView>& dv, double offset,
                          bool littleEndian = false) {
    return static_cast<double>(dvLoad(dvBytes(dv, offset, 2), 2, littleEndian));
}

template <class Integer,
          std::enable_if_t<std::is_integral_v<Integer>, int> = 0>
inline double dvGetUint16(const Ref<DataView>& dv, Integer offset,
                          bool littleEndian = false) {
    return static_cast<double>(dvLoad(dvBytes(dv, offset, 2), 2, littleEndian));
}

inline double dvGetInt16(const Ref<DataView>& dv, double offset,
                         bool littleEndian = false) {
    return static_cast<double>(
        static_cast<std::int16_t>(dvLoad(dvBytes(dv, offset, 2), 2, littleEndian)));
}

template <class Integer,
          std::enable_if_t<std::is_integral_v<Integer>, int> = 0>
inline double dvGetInt16(const Ref<DataView>& dv, Integer offset,
                         bool littleEndian = false) {
    return static_cast<double>(
        static_cast<std::int16_t>(dvLoad(dvBytes(dv, offset, 2), 2, littleEndian)));
}

inline double dvGetUint32(const Ref<DataView>& dv, double offset,
                          bool littleEndian = false) {
    return static_cast<double>(dvLoad(dvBytes(dv, offset, 4), 4, littleEndian));
}

template <class Integer,
          std::enable_if_t<std::is_integral_v<Integer>, int> = 0>
inline double dvGetUint32(const Ref<DataView>& dv, Integer offset,
                          bool littleEndian = false) {
    return static_cast<double>(dvLoad(dvBytes(dv, offset, 4), 4, littleEndian));
}

inline double dvGetInt32(const Ref<DataView>& dv, double offset,
                         bool littleEndian = false) {
    return static_cast<double>(
        static_cast<std::int32_t>(dvLoad(dvBytes(dv, offset, 4), 4, littleEndian)));
}

template <class Integer,
          std::enable_if_t<std::is_integral_v<Integer>, int> = 0>
inline double dvGetInt32(const Ref<DataView>& dv, Integer offset,
                         bool littleEndian = false) {
    return static_cast<double>(
        static_cast<std::int32_t>(dvLoad(dvBytes(dv, offset, 4), 4, littleEndian)));
}

inline double dvGetFloat32(const Ref<DataView>& dv, double offset,
                           bool littleEndian = false) {
    const std::uint32_t bits = static_cast<std::uint32_t>(
        dvLoad(dvBytes(dv, offset, 4), 4, littleEndian));
    float f = 0.0f;
    std::memcpy(&f, &bits, sizeof(f));
    return static_cast<double>(f);
}

template <class Integer,
          std::enable_if_t<std::is_integral_v<Integer>, int> = 0>
inline double dvGetFloat32(const Ref<DataView>& dv, Integer offset,
                           bool littleEndian = false) {
    const std::uint32_t bits = static_cast<std::uint32_t>(
        dvLoad(dvBytes(dv, offset, 4), 4, littleEndian));
    float f = 0.0f;
    std::memcpy(&f, &bits, sizeof(f));
    return static_cast<double>(f);
}

inline double dvGetFloat64(const Ref<DataView>& dv, double offset,
                           bool littleEndian = false) {
    const std::uint64_t bits = dvLoad(dvBytes(dv, offset, 8), 8, littleEndian);
    double d = 0.0;
    std::memcpy(&d, &bits, sizeof(d));
    return d;
}

template <class Integer,
          std::enable_if_t<std::is_integral_v<Integer>, int> = 0>
inline double dvGetFloat64(const Ref<DataView>& dv, Integer offset,
                           bool littleEndian = false) {
    const std::uint64_t bits =
        dvLoad(dvBytes(dv, offset, 8), 8, littleEndian);
    double d = 0.0;
    std::memcpy(&d, &bits, sizeof(d));
    return d;
}

// Integral overloads for the dvSet* family (one follows each double form).
// Each accepts any mix except (double, double) --- which keeps the
// non-template form --- of a double or a non-bool integral offset
// (no wider than std::uintmax_t, so the integral dvBytes cast cannot wrap)
// and a double or a non-bool integral value of at most 4 bytes. Every
// 32-bit integer is exactly representable in double, so for such a value
// the static_cast below (C++20 modulo-2^n conversion) yields exactly the
// bytes toUint*(double(value)) yields; 64-bit values stay on the double
// path, preserving the >2^53 double rounding. bool promotes to double as
// before. A double value still goes through toUint*/toInt* unchanged.
inline void dvSetUint8(const Ref<DataView>& dv, double offset, double value) {
    dvStore(dvBytes(dv, offset, 1), 1, toUint8(value), false);
}

template <class Offset, class Value,
          std::enable_if_t<(std::is_same_v<Offset, double> ||
                             (std::is_integral_v<Offset> &&
                              !std::is_same_v<Offset, bool> &&
                              sizeof(Offset) <= sizeof(std::uintmax_t))) &&
                            (std::is_same_v<Value, double> ||
                             (std::is_integral_v<Value> &&
                              !std::is_same_v<Value, bool> &&
                              sizeof(Value) <= 4)) &&
                            !(std::is_same_v<Offset, double> &&
                              std::is_same_v<Value, double>),
                           int> = 0>
inline void dvSetUint8(const Ref<DataView>& dv, Offset offset, Value value) {
    std::uint64_t stored;
    if constexpr (std::is_integral_v<Value>) {
        stored = static_cast<std::uint8_t>(value);
    } else {
        stored = toUint8(value);
    }
    dvStore(dvBytes(dv, offset, 1), 1, stored, false);
}

inline void dvSetInt8(const Ref<DataView>& dv, double offset, double value) {
    dvStore(dvBytes(dv, offset, 1), 1, static_cast<std::uint8_t>(toInt8(value)),
            false);
}

template <class Offset, class Value,
          std::enable_if_t<(std::is_same_v<Offset, double> ||
                             (std::is_integral_v<Offset> &&
                              !std::is_same_v<Offset, bool> &&
                              sizeof(Offset) <= sizeof(std::uintmax_t))) &&
                            (std::is_same_v<Value, double> ||
                             (std::is_integral_v<Value> &&
                              !std::is_same_v<Value, bool> &&
                              sizeof(Value) <= 4)) &&
                            !(std::is_same_v<Offset, double> &&
                              std::is_same_v<Value, double>),
                           int> = 0>
inline void dvSetInt8(const Ref<DataView>& dv, Offset offset, Value value) {
    std::uint64_t stored;
    if constexpr (std::is_integral_v<Value>) {
        stored = static_cast<std::uint8_t>(static_cast<std::int8_t>(value));
    } else {
        stored = static_cast<std::uint8_t>(toInt8(value));
    }
    dvStore(dvBytes(dv, offset, 1), 1, stored, false);
}

inline void dvSetUint16(const Ref<DataView>& dv, double offset, double value,
                        bool littleEndian = false) {
    dvStore(dvBytes(dv, offset, 2), 2, toUint16(value), littleEndian);
}

template <class Offset, class Value,
          std::enable_if_t<(std::is_same_v<Offset, double> ||
                             (std::is_integral_v<Offset> &&
                              !std::is_same_v<Offset, bool> &&
                              sizeof(Offset) <= sizeof(std::uintmax_t))) &&
                            (std::is_same_v<Value, double> ||
                             (std::is_integral_v<Value> &&
                              !std::is_same_v<Value, bool> &&
                              sizeof(Value) <= 4)) &&
                            !(std::is_same_v<Offset, double> &&
                              std::is_same_v<Value, double>),
                           int> = 0>
inline void dvSetUint16(const Ref<DataView>& dv, Offset offset, Value value,
                        bool littleEndian = false) {
    std::uint64_t stored;
    if constexpr (std::is_integral_v<Value>) {
        stored = static_cast<std::uint16_t>(value);
    } else {
        stored = toUint16(value);
    }
    dvStore(dvBytes(dv, offset, 2), 2, stored, littleEndian);
}

inline void dvSetInt16(const Ref<DataView>& dv, double offset, double value,
                       bool littleEndian = false) {
    dvStore(dvBytes(dv, offset, 2), 2, static_cast<std::uint16_t>(toInt16(value)),
            littleEndian);
}

template <class Offset, class Value,
          std::enable_if_t<(std::is_same_v<Offset, double> ||
                             (std::is_integral_v<Offset> &&
                              !std::is_same_v<Offset, bool> &&
                              sizeof(Offset) <= sizeof(std::uintmax_t))) &&
                            (std::is_same_v<Value, double> ||
                             (std::is_integral_v<Value> &&
                              !std::is_same_v<Value, bool> &&
                              sizeof(Value) <= 4)) &&
                            !(std::is_same_v<Offset, double> &&
                              std::is_same_v<Value, double>),
                           int> = 0>
inline void dvSetInt16(const Ref<DataView>& dv, Offset offset, Value value,
                       bool littleEndian = false) {
    std::uint64_t stored;
    if constexpr (std::is_integral_v<Value>) {
        stored = static_cast<std::uint16_t>(static_cast<std::int16_t>(value));
    } else {
        stored = static_cast<std::uint16_t>(toInt16(value));
    }
    dvStore(dvBytes(dv, offset, 2), 2, stored, littleEndian);
}

inline void dvSetUint32(const Ref<DataView>& dv, double offset, double value,
                        bool littleEndian = false) {
    dvStore(dvBytes(dv, offset, 4), 4, toUint32(value), littleEndian);
}

template <class Offset, class Value,
          std::enable_if_t<(std::is_same_v<Offset, double> ||
                             (std::is_integral_v<Offset> &&
                              !std::is_same_v<Offset, bool> &&
                              sizeof(Offset) <= sizeof(std::uintmax_t))) &&
                            (std::is_same_v<Value, double> ||
                             (std::is_integral_v<Value> &&
                              !std::is_same_v<Value, bool> &&
                              sizeof(Value) <= 4)) &&
                            !(std::is_same_v<Offset, double> &&
                              std::is_same_v<Value, double>),
                           int> = 0>
inline void dvSetUint32(const Ref<DataView>& dv, Offset offset, Value value,
                        bool littleEndian = false) {
    std::uint64_t stored;
    if constexpr (std::is_integral_v<Value>) {
        stored = static_cast<std::uint32_t>(value);
    } else {
        stored = toUint32(value);
    }
    dvStore(dvBytes(dv, offset, 4), 4, stored, littleEndian);
}

inline void dvSetInt32(const Ref<DataView>& dv, double offset, double value,
                       bool littleEndian = false) {
    dvStore(dvBytes(dv, offset, 4), 4, static_cast<std::uint32_t>(toInt32(value)),
            littleEndian);
}

template <class Offset, class Value,
          std::enable_if_t<(std::is_same_v<Offset, double> ||
                             (std::is_integral_v<Offset> &&
                              !std::is_same_v<Offset, bool> &&
                              sizeof(Offset) <= sizeof(std::uintmax_t))) &&
                            (std::is_same_v<Value, double> ||
                             (std::is_integral_v<Value> &&
                              !std::is_same_v<Value, bool> &&
                              sizeof(Value) <= 4)) &&
                            !(std::is_same_v<Offset, double> &&
                              std::is_same_v<Value, double>),
                           int> = 0>
inline void dvSetInt32(const Ref<DataView>& dv, Offset offset, Value value,
                       bool littleEndian = false) {
    std::uint64_t stored;
    if constexpr (std::is_integral_v<Value>) {
        stored = static_cast<std::uint32_t>(static_cast<std::int32_t>(value));
    } else {
        stored = static_cast<std::uint32_t>(toInt32(value));
    }
    dvStore(dvBytes(dv, offset, 4), 4, stored, littleEndian);
}

inline void dvSetFloat32(const Ref<DataView>& dv, double offset, double value,
                         bool littleEndian = false) {
    const float f = static_cast<float>(value);
    std::uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof(bits));
    dvStore(dvBytes(dv, offset, 4), 4, bits, littleEndian);
}

template <class Offset, class Value,
          std::enable_if_t<(std::is_same_v<Offset, double> ||
                             (std::is_integral_v<Offset> &&
                              !std::is_same_v<Offset, bool> &&
                              sizeof(Offset) <= sizeof(std::uintmax_t))) &&
                            (std::is_same_v<Value, double> ||
                             (std::is_integral_v<Value> &&
                              !std::is_same_v<Value, bool> &&
                              sizeof(Value) <= 4)) &&
                            !(std::is_same_v<Offset, double> &&
                              std::is_same_v<Value, double>),
                           int> = 0>
inline void dvSetFloat32(const Ref<DataView>& dv, Offset offset, Value value,
                         bool littleEndian = false) {
    const float f = static_cast<float>(value);
    std::uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof(bits));
    dvStore(dvBytes(dv, offset, 4), 4, bits, littleEndian);
}

inline void dvSetFloat64(const Ref<DataView>& dv, double offset, double value,
                         bool littleEndian = false) {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    dvStore(dvBytes(dv, offset, 8), 8, bits, littleEndian);
}

template <class Offset, class Value,
          std::enable_if_t<(std::is_same_v<Offset, double> ||
                             (std::is_integral_v<Offset> &&
                              !std::is_same_v<Offset, bool> &&
                              sizeof(Offset) <= sizeof(std::uintmax_t))) &&
                            (std::is_same_v<Value, double> ||
                             (std::is_integral_v<Value> &&
                              !std::is_same_v<Value, bool> &&
                              sizeof(Value) <= 4)) &&
                            !(std::is_same_v<Offset, double> &&
                              std::is_same_v<Value, double>),
                           int> = 0>
inline void dvSetFloat64(const Ref<DataView>& dv, Offset offset, Value value,
                         bool littleEndian = false) {
    const double d = static_cast<double>(value);
    std::uint64_t bits = 0;
    std::memcpy(&bits, &d, sizeof(bits));
    dvStore(dvBytes(dv, offset, 8), 8, bits, littleEndian);
}

}  // namespace cp3::runtime
