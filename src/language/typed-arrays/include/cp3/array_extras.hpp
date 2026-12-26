// =============================================================================
// src/language/typed-arrays/include/cp3/array_extras.hpp - the regular-array extras of
// the JS-compat family (D69).
//
// `Array(n)` (`makeArrayDefault`: a dense default-initialized array), `.fill`,
// `.join`, `.sort`, `.includes`, `Array.of` / `Array.from` (array and typed
// sources), the indexed accessors (`arrayAt` / `arrayWriteAt`) and the element
// text `join` uses. Pulled by cp3/typed_array.hpp; a standalone include works
// through the guard.
// =============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <iterator>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#if defined(__AVX__) || defined(__SSE2__) || defined(_M_X64)
#include <immintrin.h>
#endif

#include "cp3/core/error.hpp"
#include "cp3/core/value.hpp"

namespace cp3::runtime {

// The dependent CycleRef formatting overloads are parsed before cycle.hpp
// in standalone typed-array consumers. Only instantiation needs the type.
template <class T>
class CycleRef;

// -----------------------------------------------------------------------------
// Regular arrays: `Array(n)`, `.fill`, `.join`, `Array.of` / `Array.from`
// -----------------------------------------------------------------------------

// `Array(n)`: a dense array, every element default-initialized (no holes).
template <class E>
Array<E> makeArrayDefault(double length) {
    const std::size_t len = toIndex(length, "Invalid array length");
    auto values = makeArray<E>();
    values->resize(len);
    return values;
}

// Streaming-store census (this file only):
// - Bulk clone/growth copies (`arrayPush` reallocations here, bulk copies in
//   value.hpp) are memcpy-shaped, not pattern fills, so a non-temporal
//   pattern store does not apply to them.
// - `makeArrayDefault`'s `resize(len)` delegates value-initialization to
//   `std::vector`; there is no uninitialized-resize spelling here, so routing
//   it through streaming stores would touch every element ordinarily first
//   and then again. Left unchanged.
// - `_mm_stream_load_si128` (element 37): no load site in this file should
//   bypass cache - the search/includes scans below re-read their elements.
//   Census only, no-go.
// - `_mm_cldemote` (39), `_mm_clflushopt` (40), `_mm_clwb` (41): regular
//   arrays carry no persistence/flush durability contract, so cache-line
//   management for a persistence domain would only cost performance (or
//   imply a durability guarantee nothing here provides). No-go.
//
// `a.fill(value, start?, end?)`: in place, returns the receiver. This is the
// one proven pattern-fill site in this file: for a large range (at or above
// the 4 MiB threshold below, so fills likely to be re-read soon keep using
// the cache) of trivially-copyable elements on a target proving SSE2/AVX,
// the repeated value is broadcast into a vector register and stored
// non-temporally (`_mm_stream_si128` / `_mm256_stream_si256`), followed by
// an `sfence` so the streaming stores are ordered before later accesses.
// Streaming stores require 16B (SSE) / 32B (AVX) destination alignment,
// which a `double` buffer (8B element alignment, arbitrary fill offset)
// does not guarantee: any misaligned range falls back to the scalar loop.
template <class E>
Array<E> arrayFill(const Array<E>& a, const E& value, double start = 0.0,
                   std::optional<double> end = std::nullopt) {
    const std::size_t from = startIndex(start, a->size());
    const std::size_t to = endIndex(end, a->size());
    const std::size_t count = to > from ? to - from : 0;
    if (count == 0) return a;
    bool filled = false;
#if defined(__AVX__)
    constexpr std::size_t kVecBytes = 32;
#elif defined(__SSE2__) || defined(_M_X64)
    constexpr std::size_t kVecBytes = 16;
#else
    constexpr std::size_t kVecBytes = 0;
#endif
    // `bool` is excluded: `Array<bool>` wraps the bit-packed
    // `std::vector<bool>` specialization, which has no `data()` pointer
    // to stream through (and no contiguous elements to stream).
    if constexpr (kVecBytes != 0 && !std::is_same_v<E, bool> &&
                  std::is_trivially_copyable_v<E> &&
                  std::is_trivially_copy_assignable_v<E> &&
                  (kVecBytes % sizeof(E) == 0)) {
        constexpr std::size_t kElemsPerVec =
            (kVecBytes == 0 || sizeof(E) > kVecBytes)
                ? 1
                : kVecBytes / sizeof(E);
        constexpr std::size_t kNtMinBytes = 4194304;  // 4 MiB
        constexpr std::size_t kNtMinElems =
            (kNtMinBytes + sizeof(E) - 1) / sizeof(E);
        E* dst = (*a).data() + from;
        if (count >= kNtMinElems &&
            reinterpret_cast<std::uintptr_t>(dst) % kVecBytes == 0) {
            E pattern[kElemsPerVec];
            for (std::size_t i = 0; i < kElemsPerVec; ++i) pattern[i] = value;
            std::size_t done = 0;
#if defined(__AVX__)
            const __m256i vec = _mm256_loadu_si256(
                reinterpret_cast<const __m256i*>(pattern));
            for (; done + kElemsPerVec <= count; done += kElemsPerVec) {
                _mm256_stream_si256(reinterpret_cast<__m256i*>(dst + done),
                                    vec);
            }
            _mm_sfence();
#elif defined(__SSE2__) || defined(_M_X64)
            const __m128i vec = _mm_loadu_si128(
                reinterpret_cast<const __m128i*>(pattern));
            for (; done + kElemsPerVec <= count; done += kElemsPerVec) {
                _mm_stream_si128(reinterpret_cast<__m128i*>(dst + done), vec);
            }
            _mm_sfence();
#endif
            for (; done < count; ++done) dst[done] = value;
            filled = true;
        }
    }
    if (!filled) {
        for (std::size_t i = from; i < to; ++i) (*a)[i] = value;
    }
    return a;
}

template <class E>
std::string arrayJoin(const Array<E>& a, const std::string& sep);

inline std::string arrayElementText(double v) { return toString(v); }
inline std::string arrayElementText(const std::string& v) { return v; }
inline std::string arrayElementText(bool v) { return toString(v); }
template <class T>
    requires (std::is_integral_v<T> || std::is_same_v<T, float> ||
              std::is_same_v<T, __int128> ||
              std::is_same_v<T, unsigned __int128>)
std::string arrayElementText(T v) {
    return toString(v);
}
// A value-union element (`(number | string)[]` -> `std::variant`): render the
// alternative the union currently holds.
template <class... Ts>
std::string arrayElementText(const std::variant<Ts...>& v) {
    return std::visit([](const auto& x) { return arrayElementText(x); }, v);
}
template <class E>
std::string arrayElementText(const Array<E>& a) {
    return arrayJoin(a, std::string(","));
}
template <class E, std::size_t N>
std::string arrayElementText(const std::array<E, N>& a) {
    return arrayJoin(a, std::string(","));
}
// An object element (a `Ref<T>` handle): the pointee renders itself. The
// SFINAE keeps a handle whose pointee has no renderer out of the overload set
// (an interface wrapper is a by-value struct, not a handle).
template <class T>
inline auto arrayElementText(const ::cp3::runtime::Ref<T>& v)
    -> decltype(v->cp3ToText()) {
    return v->cp3ToText();
}
// The non-atomic and cycle-collector handle spellings render identically.
template <class T>
inline auto arrayElementText(const ::cp3::runtime::LocalRef<T>& v)
    -> decltype(v->cp3ToText()) {
    return v->cp3ToText();
}
template <class T>
inline auto arrayElementText(const ::cp3::runtime::CycleRef<T>& v)
    -> decltype(v->cp3ToText()) {
    return v->cp3ToText();
}

// -----------------------------------------------------------------------------
// Fused join appends: `appendElementText` writes one element's text straight
// into the join builder instead of materializing a temporary std::string
// per element (the old `out += arrayElementText(el)` path copied a string
// element into a temp and then into `out`, and a nested array's whole text
// into a temp before appending it). The overload set mirrors
// `arrayElementText` above category-for-category - same spellings (the bool
// literal is `toString(bool)`'s own), same left-to-right conversion order,
// nested arrays recursed with "," exactly as `arrayJoin(inner, ",")` did.
// A throwing element conversion (`cp3ToText()`) propagates at the same
// point: earlier elements are already in the builder, but the builder is a
// local only observable when `arrayJoin` returns it by value, so a partial
// builder on throw is invisible, exactly like the old partial temp.
// Internal (`cp3::runtime::detail`): generated code keeps calling
// `arrayJoin`, so no codegen surface changes.
// -----------------------------------------------------------------------------
namespace detail {

// Forward declarations: the variant / nested-array overloads recurse into
// each other, so every template must be visible at each definition point.
template <class E>
void appendElementText(std::string& out, const Array<E>& a);
template <class E, std::size_t N>
void appendElementText(std::string& out, const std::array<E, N>& a);
template <class... Ts>
void appendElementText(std::string& out, const std::variant<Ts...>& v);

inline void appendElementText(std::string& out, double v) {
    out.append(toString(v));
}
inline void appendElementText(std::string& out, const std::string& v) {
    out.append(v);
}
inline void appendElementText(std::string& out, bool v) {
    // Exactly `toString(bool)`'s spelling, appended as a literal.
    if (v) {
        out.append("true", 4);
    } else {
        out.append("false", 5);
    }
}
template <class T>
    requires (std::is_integral_v<T> || std::is_same_v<T, float> ||
              std::is_same_v<T, __int128> ||
              std::is_same_v<T, unsigned __int128>)
void appendElementText(std::string& out, T v) {
    out.append(toString(v));
}
template <class T>
auto appendElementText(std::string& out, const ::cp3::runtime::Ref<T>& v)
    -> decltype(v->cp3ToText(), void()) {
    out += v->cp3ToText();
}
template <class T>
auto appendElementText(std::string& out, const ::cp3::runtime::LocalRef<T>& v)
    -> decltype(v->cp3ToText(), void()) {
    out += v->cp3ToText();
}
template <class T>
auto appendElementText(std::string& out, const ::cp3::runtime::CycleRef<T>& v)
    -> decltype(v->cp3ToText(), void()) {
    out += v->cp3ToText();
}
template <class... Ts>
void appendElementText(std::string& out, const std::variant<Ts...>& v) {
    std::visit([&out](const auto& x) { appendElementText(out, x); }, v);
}

inline std::size_t saturatingAdd(std::size_t a, std::size_t b) {
    return a > std::numeric_limits<std::size_t>::max() - b
               ? std::numeric_limits<std::size_t>::max()
               : a + b;
}

// Reserve estimate for a join builder: the exact byte count for string
// elements (their text is themselves), otherwise a `count * 16` heuristic
// (a typical shortest number spelling) plus the separator bytes, capped at
// 256 MiB like `arrayReservePush`. The heuristic is skipped at or below 256
// bytes: reserving there would force a heap allocation for tiny results
// that today stay in the string's small-string buffer, while the growth
// copies it avoids are bounded by those 256 bytes. Returns 0 when no
// reservation is worth making.
inline std::size_t joinReserveEstimate(std::size_t count, std::size_t sepSize,
                                       bool exact, std::size_t exactBytes) {
    if (count == 0) return 0;
    constexpr std::size_t kCapBytes = 268435456;  // 256 MiB
    std::size_t sepBytes = 0;
    if (count > 1 && sepSize != 0) {
        sepBytes = (count - 1) >
                           std::numeric_limits<std::size_t>::max() / sepSize
                       ? std::numeric_limits<std::size_t>::max()
                       : (count - 1) * sepSize;
    }
    if (exact) return saturatingAdd(exactBytes, sepBytes);
    const std::size_t heuristic =
        count > kCapBytes / 16 ? kCapBytes : count * 16;
    const std::size_t estimate =
        std::min(kCapBytes, saturatingAdd(heuristic, sepBytes));
    return estimate > 256 ? estimate : 0;
}

// `std::string::reserve` can throw `std::bad_alloc` / `std::length_error`;
// swallow it like `arrayReservePush` does. The reservation is only a hint:
// appends grow the builder normally afterwards, so a failed reserve still
// surfaces the same allocation failure from the append that needs the room
// (and on any throw `arrayJoin` never returns the partial builder).
inline void reserveJoinBuilder(std::string& out, std::size_t estimate) {
    if (estimate <= out.capacity()) return;
    try {
        out.reserve(estimate);
    } catch (...) {
    }
}

// The exact element byte total when every element's text is the element
// itself (string elements), saturating on overflow; `hasExact` is false for
// every other element type, whose text lengths are not known in advance.
template <class E, class At>
std::size_t joinExactStringBytes(std::size_t count, At&& at, bool& hasExact) {
    if constexpr (!std::is_same_v<std::remove_cvref_t<E>, std::string>) {
        hasExact = false;
        return 0;
    } else {
        hasExact = true;
        std::size_t total = 0;
        for (std::size_t i = 0; i < count; ++i)
            total = saturatingAdd(total, at(i).size());
        return total;
    }
}

template <class E>
void appendElementText(std::string& out, const Array<E>& a) {
    bool exact = false;
    const std::size_t bytes = joinExactStringBytes<E>(
        a->size(), [&](std::size_t i) -> const E& { return (*a)[i]; }, exact);
    reserveJoinBuilder(
        out, saturatingAdd(out.size(),
                           joinReserveEstimate(a->size(), 1, exact, bytes)));
    for (std::size_t i = 0; i < a->size(); ++i) {
        if (i != 0) out.append(",");
        appendElementText(out, (*a)[i]);
    }
}
template <class E, std::size_t N>
void appendElementText(std::string& out, const std::array<E, N>& a) {
    bool exact = false;
    const std::size_t bytes = joinExactStringBytes<E>(
        N, [&](std::size_t i) -> const E& { return a[i]; }, exact);
    reserveJoinBuilder(out, saturatingAdd(
                                out.size(),
                                joinReserveEstimate(N, 1, exact, bytes)));
    for (std::size_t i = 0; i < N; ++i) {
        if (i != 0) out.append(",");
        appendElementText(out, a[i]);
    }
}

}  // namespace detail

// `a.join(sep)`: JS join (separator defaults to ','); the element text
// matches what String(x) prints for that element.
template <class E>
std::string arrayJoin(const Array<E>& a, const std::string& sep) {
    std::string out;
    bool exact = false;
    const std::size_t bytes = detail::joinExactStringBytes<E>(
        a->size(), [&](std::size_t i) -> const E& { return (*a)[i]; }, exact);
    detail::reserveJoinBuilder(
        out, detail::joinReserveEstimate(a->size(), sep.size(), exact, bytes));
    for (std::size_t i = 0; i < a->size(); ++i) {
        if (i != 0) out.append(sep);
        detail::appendElementText(out, (*a)[i]);
    }
    return out;
}

// A parallel.run result is a fixed-extent std::array, not a Ref-based handle.
// Same shape: a join over its elements.
template <class E, std::size_t N>
std::string arrayJoin(const std::array<E, N>& a, const std::string& sep) {
    std::string out;
    bool exact = false;
    const std::size_t bytes = detail::joinExactStringBytes<E>(
        N, [&](std::size_t i) -> const E& { return a[i]; }, exact);
    detail::reserveJoinBuilder(
        out, detail::joinReserveEstimate(N, sep.size(), exact, bytes));
    for (std::size_t i = 0; i < N; ++i) {
        if (i != 0) out.append(sep);
        detail::appendElementText(out, a[i]);
    }
    return out;
}

// -----------------------------------------------------------------------------
// `a.toString()`: JS `Array.prototype.toString` is `join(",")` recursed into
// nested arrays, with null/undefined elements rendered empty (never the
// words "null"/"undefined" that `arrayJoin`'s console spelling would use).
// The element texts mirror `arrayElementText` above, plus the nullish forms
// `arrayJoin` has no overload for (`std::optional` / `Maybe` / `Undefined` /
// `nullptr_t`): an empty slot contributes nothing, so `[1, undefined, 3]`
// reads "1,,3" and the empty array reads "". A class/object element renders
// through its `cp3ToText()` (its own `toString()` when it defines one, the
// JS "[object Object]" otherwise), exactly as `arrayElementText` does for a
// handle; a by-value object shape renders through its own `cp3ToText()`.
// -----------------------------------------------------------------------------

template <class E>
std::string arrayToString(const Array<E>& a);

inline std::string arrayToStringElementText(double v) { return toString(v); }
inline std::string arrayToStringElementText(const std::string& v) { return v; }
inline std::string arrayToStringElementText(bool v) { return toString(v); }
template <class T>
    requires (std::is_integral_v<T> || std::is_same_v<T, float> ||
              std::is_same_v<T, __int128> ||
              std::is_same_v<T, unsigned __int128>)
std::string arrayToStringElementText(T v) {
    return toString(v);
}
// Nullish elements render empty (JS join/toString rule).
inline std::string arrayToStringElementText(Undefined) { return std::string(); }
inline std::string arrayToStringElementText(std::nullptr_t) { return std::string(); }
// `T | null` / `T | undefined` / `T | null | undefined` elements.
template <class T>
std::string arrayToStringElementText(const std::optional<T>& v) {
    return v ? arrayToStringElementText(*v) : std::string();
}
template <class T>
std::string arrayToStringElementText(const Maybe<T>& v) {
    return v.hasValue() ? arrayToStringElementText(v.value()) : std::string();
}
// A value-union element: render the alternative the union currently holds.
template <class... Ts>
std::string arrayToStringElementText(const std::variant<Ts...>& v) {
    return std::visit([](const auto& x) { return arrayToStringElementText(x); },
                       v);
}
// Nested arrays recurse with "," (no brackets, JS-style).
template <class E>
std::string arrayToStringElementText(const Array<E>& a) {
    return arrayToString(a);
}
template <class E, std::size_t N>
std::string arrayToStringElementText(const std::array<E, N>& a) {
    return arrayToString(a);
}
// An object element (a `Ref<T>` handle): the pointee renders itself, the
// same SFINAE shape `arrayElementText` uses.
template <class T>
inline auto arrayToStringElementText(const ::cp3::runtime::Ref<T>& v)
    -> decltype(v->cp3ToText()) {
    return v->cp3ToText();
}
template <class T>
inline auto arrayToStringElementText(const ::cp3::runtime::LocalRef<T>& v)
    -> decltype(v->cp3ToText()) {
    return v->cp3ToText();
}
template <class T>
inline auto arrayToStringElementText(const ::cp3::runtime::CycleRef<T>& v)
    -> decltype(v->cp3ToText()) {
    return v->cp3ToText();
}
// A by-value object shape renders through its own `cp3ToText()`. The SFINAE
// keeps this fallback out of every overload above (none of those types has a
// `cp3ToText()` member).
template <class T>
inline auto arrayToStringElementText(const T& v) -> decltype(v.cp3ToText()) {
    return v.cp3ToText();
}

template <class E>
std::string arrayToString(const Array<E>& a) {
    std::string out;
    for (std::size_t i = 0; i < a->size(); ++i) {
        if (i != 0) out += ",";
        out += arrayToStringElementText((*a)[i]);
    }
    return out;
}

// A parallel.run result is a fixed-extent std::array, not a Ref-based handle.
template <class E, std::size_t N>
std::string arrayToString(const std::array<E, N>& a) {
    std::string out;
    for (std::size_t i = 0; i < N; ++i) {
        if (i != 0) out += ",";
        out += arrayToStringElementText(a[i]);
    }
    return out;
}

// The non-owning stack-vector form (the `std::vector<E>*` receiver spelling
// the push/pop accessors also accept).
template <class E>
std::string arrayToString(const std::vector<E>* a) {
    std::string out;
    for (std::size_t i = 0; i < a->size(); ++i) {
        if (i != 0) out += ",";
        out += arrayToStringElementText((*a)[i]);
    }
    return out;
}

// `a.toReversed()`: a reversed copy; the receiver is left untouched.
template <class E>
Array<E> arrayToReversed(const Array<E>& a) {
    auto out = makeArray<E>(*a);
    std::reverse(out->begin(), out->end());
    return out;
}

// SameValueZero (JS `includes` / `indexOf` on the double instantiation):
// NaN finds itself and +0/-0 compare equal; the template covers every other
// element type with `==` (bool, string, an enum).
inline bool sameValueZero(double a, double b) {
    return a == b || (std::isnan(a) && std::isnan(b));
}
template <class E>
bool sameValueZero(const E& a, const E& b) {
    return a == b;
}

template <class I>
inline bool integerIndexInRange(I index, std::size_t length) {
    static_assert(std::is_integral_v<I>);
    if constexpr (std::is_same_v<std::remove_cv_t<I>, bool>) {
        return static_cast<std::size_t>(index) < length;
    } else {
        if constexpr (std::is_signed_v<I>) {
            if (index < 0) return false;
        }
        using Unsigned = std::make_unsigned_t<I>;
        return static_cast<Unsigned>(index) < length;
    }
}

// v0.3.0 §3.5: an out-of-range array index throws a catchable Error naming
// the index and the length, e.g. "index -1 out of range for length 3".
// [[gnu::cold]] on the always-throwing helper: its body leaves the hot path
// (mirrors the CP3_NOINLINE guard shape in cp3/core/arith.hpp).
#if defined(__GNUC__) || defined(__clang__)
#define CP3_ARRAY_NORETURN_COLD [[noreturn, gnu::cold]]
#else
#define CP3_ARRAY_NORETURN_COLD [[noreturn]]
#endif

template <class I>
CP3_ARRAY_NORETURN_COLD inline void arrayIndexPanic(I index, std::size_t length) {
    const std::string message = "index " + ::cp3::runtime::toString(index) +
                                " out of range for length " +
                                std::to_string(length);
    throw ::cp3::runtime::Thrown::makeError(
        ::cp3::runtime::makeRef<::cp3::Error>(message));
}

// A bounds-checked read/write (the corpus only indexes in range; anything else
// panics instead of reading out of bounds). The read returns a reference:
// generated uses copy only where cp3 semantics copy (a binding, argument or
// return), so a member read or method call through the element does not copy a
// reference-counted handle.
template <class E>
decltype(auto) arrayAt(const Array<E>& a, double index) {
    // D99: a negative bracket index counts back from the end (in range
    // only); anything still out of range after adjustment panics as before.
    double i = index;
    if (std::trunc(i) == i && i < 0.0) i += static_cast<double>(a->size());
    if (!indexInRange(i, a->size())) arrayIndexPanic(index, a->size());
    return std::as_const(*a)[static_cast<std::size_t>(i)];
}

template <class E, class I, std::enable_if_t<std::is_integral_v<I>, int> = 0>
decltype(auto) arrayAt(const Array<E>& a, I index) {
    const std::size_t size = a->size();
    // Fast path: a non-negative in-range index reads directly, with the
    // length loaded once. The signed guard is load-bearing for narrow
    // types: the unsigned cast alone rejects a negative only while the
    // length is below the unsigned counterpart's maximum (-1 as a signed
    // char wraps to 255, which a length above 255 would wrongly accept).
    // Bool has no make_unsigned counterpart, so it compares through
    // size_t, as in integerIndexInRange. Anything else falls through to
    // the original slow path unchanged (D99 adjustment, then the panic
    // naming the original index and length).
    if constexpr (std::is_same_v<std::remove_cv_t<I>, bool>) {
        if (static_cast<std::size_t>(index) < size) [[likely]] {
            return std::as_const(*a)[static_cast<std::size_t>(index)];
        }
    } else if constexpr (std::is_signed_v<I>) {
        if (index >= 0 && static_cast<std::make_unsigned_t<I>>(index) < size) [[likely]] {
            return std::as_const(*a)[static_cast<std::size_t>(index)];
        }
    } else {
        if (static_cast<std::make_unsigned_t<I>>(index) < size) [[likely]] {
            return std::as_const(*a)[static_cast<std::size_t>(index)];
        }
    }
    I i = index;
    if constexpr (std::is_signed_v<I>) {
        if (i < 0) {
            using Unsigned = std::make_unsigned_t<I>;
            const Unsigned mag = static_cast<Unsigned>(-(i + 1)) + 1;
            if (mag > size) [[unlikely]] arrayIndexPanic(index, size);
            i = static_cast<I>(size - mag);
        }
    }
    if (!integerIndexInRange(i, size)) [[unlikely]] arrayIndexPanic(index, size);
    return std::as_const(*a)[static_cast<std::size_t>(i)];
}

// The non-owning form used only for a compiler-proven local vector. Keeping
// the same bounds check preserves array semantics while avoiding a shared_ptr
// handle and control block for the vector object itself.
template <class E>
decltype(auto) arrayAt(const std::vector<E>* a, double index) {
    double i = index;
    if (std::trunc(i) == i && i < 0.0) i += static_cast<double>(a->size());
    if (!indexInRange(i, a->size())) arrayIndexPanic(index, a->size());
    return (*a)[static_cast<std::size_t>(i)];
}

template <class E, class I, std::enable_if_t<std::is_integral_v<I>, int> = 0>
decltype(auto) arrayAt(const std::vector<E>* a, I index) {
    const std::size_t size = a->size();
    // Fast path as in the Array<E> form above: non-negative in-range
    // indices read directly; everything else takes the slow path below.
    if constexpr (std::is_same_v<std::remove_cv_t<I>, bool>) {
        if (static_cast<std::size_t>(index) < size) [[likely]] {
            return (*a)[static_cast<std::size_t>(index)];
        }
    } else if constexpr (std::is_signed_v<I>) {
        if (index >= 0 && static_cast<std::make_unsigned_t<I>>(index) < size) [[likely]] {
            return (*a)[static_cast<std::size_t>(index)];
        }
    } else {
        if (static_cast<std::make_unsigned_t<I>>(index) < size) [[likely]] {
            return (*a)[static_cast<std::size_t>(index)];
        }
    }
    I i = index;
    if constexpr (std::is_signed_v<I>) {
        if (i < 0) {
            using Unsigned = std::make_unsigned_t<I>;
            const Unsigned mag = static_cast<Unsigned>(-(i + 1)) + 1;
            if (mag > size) [[unlikely]] arrayIndexPanic(index, size);
            i = static_cast<I>(size - mag);
        }
    }
    if (!integerIndexInRange(i, size)) [[unlikely]] arrayIndexPanic(index, size);
    return (*a)[static_cast<std::size_t>(i)];
}

// The std::array<E, N> forms of the proven-local vector reads above: the
// zero-allocation storage spelling for compiler-proven fixed-size local
// arrays (stmt.cpp's scalar literal lane). Same bounds checks and D99
// semantics; the size is a compile-time constant, so the checks fold
// whenever the index range is statically known.
template <class E, std::size_t N>
decltype(auto) arrayAt(const std::array<E, N>* a, double index) {
    double i = index;
    if (std::trunc(i) == i && i < 0.0) i += static_cast<double>(a->size());
    if (!indexInRange(i, a->size())) arrayIndexPanic(index, a->size());
    return (*a)[static_cast<std::size_t>(i)];
}

template <class E, std::size_t N, class I,
          std::enable_if_t<std::is_integral_v<I>, int> = 0>
decltype(auto) arrayAt(const std::array<E, N>* a, I index) {
    const std::size_t size = a->size();
    if constexpr (std::is_same_v<std::remove_cv_t<I>, bool>) {
        if (static_cast<std::size_t>(index) < size) [[likely]] {
            return (*a)[static_cast<std::size_t>(index)];
        }
    } else if constexpr (std::is_signed_v<I>) {
        if (index >= 0 && static_cast<std::make_unsigned_t<I>>(index) < size) [[likely]] {
            return (*a)[static_cast<std::size_t>(index)];
        }
    } else {
        if (static_cast<std::make_unsigned_t<I>>(index) < size) [[likely]] {
            return (*a)[static_cast<std::size_t>(index)];
        }
    }
    I i = index;
    if constexpr (std::is_signed_v<I>) {
        if (i < 0) {
            using Unsigned = std::make_unsigned_t<I>;
            const Unsigned mag = static_cast<Unsigned>(-(i + 1)) + 1;
            if (mag > size) [[unlikely]] arrayIndexPanic(index, size);
            i = static_cast<I>(size - mag);
        }
    }
    if (!integerIndexInRange(i, size)) [[unlikely]] arrayIndexPanic(index, size);
    return (*a)[static_cast<std::size_t>(i)];
}

template <class E, std::size_t N>
decltype(auto) arrayAtRef(const std::array<E, N>* a, double index) {
    return arrayAt(a, index);
}

template <class E, std::size_t N, class I,
          std::enable_if_t<std::is_integral_v<I>, int> = 0>
decltype(auto) arrayAtRef(const std::array<E, N>* a, I index) {
    return arrayAt(a, index);
}

template <class E, std::size_t N>
decltype(auto) arrayAtUnchecked(const std::array<E, N>* a, std::size_t index) {
    return (*a).data()[index];
}

template <class E, std::size_t N>
decltype(auto) arrayWriteAtUnchecked(const std::array<E, N>* a,
                                     std::size_t index, const E& value) {
    (*a).data()[index] = value;
    return (*a).data()[index];
}

// The element at `index`, or `fallback` when the array is shorter. A binding
// pattern's default (`[a = 1]`) reads the element or the default, so a short
// array fills the missing slot instead of running off its end.
template <class E, class F>
E arrayAtOr(const Array<E>& a, double index, F fallback) {
    if (!indexInRange(index, a->size())) return static_cast<E>(fallback);
    return (*a)[static_cast<std::size_t>(index)];
}

template <class E, class I, class F,
          std::enable_if_t<std::is_integral_v<I>, int> = 0>
E arrayAtOr(const Array<E>& a, I index, F fallback) {
    if (!integerIndexInRange(index, a->size())) return static_cast<E>(fallback);
    return (*a)[static_cast<std::size_t>(index)];
}

// The reference form of `arrayAt` (codegen: support/array_refs.cpp): the same
// bounds check and panic, without copying the element. VALID ONLY WHILE THE
// ARRAY IS NOT MUTATED: any push, pop, element write, sort or other
// size/content change may reallocate the vector and leave this reference
// dangling. Codegen binds it only after a whole-unit proof that the array is
// never mutated, aliased or escaped, and the result binding is never written
// or captured.
template <class E>
decltype(auto) arrayAtRef(const Array<E>& a, double index) {
    return arrayAt(a, index);
}

template <class E, class I, std::enable_if_t<std::is_integral_v<I>, int> = 0>
decltype(auto) arrayAtRef(const Array<E>& a, I index) {
    return arrayAt(a, index);
}

template <class E>
decltype(auto) arrayAtRef(const std::vector<E>* a, double index) {
    return arrayAt(a, index);
}

template <class E, class I, std::enable_if_t<std::is_integral_v<I>, int> = 0>
decltype(auto) arrayAtRef(const std::vector<E>* a, I index) {
    return arrayAt(a, index);
}

// Unchecked element access for codegen-proven index sites (loop snapshots in
// emit/control/control.cpp): the caller has already proven, from the loop
// condition, the counter start/step and the absence of any resize, that
// `index` names a live element, so no bounds check - and no D99 negative
// adjustment - runs here. The reference types mirror `arrayAt` exactly (the
// Array<E> read is `const E&`, the non-owning vector read is `E&`). Calling
// with an index that is negative, fractional or past the last element is
// undefined behavior: these helpers exist only for generated code whose
// proof discharged the checked predicate `arrayAt` would have tested.
template <class E>
decltype(auto) arrayAtUnchecked(const Array<E>& a, std::size_t index) {
    return std::as_const((*a).data()[index]);
}

template <class E>
decltype(auto) arrayAtUnchecked(const std::vector<E>* a, std::size_t index) {
    return (*a).data()[index];
}

template <class E>
decltype(auto) arrayWriteAtUnchecked(const Array<E>& a, std::size_t index,
                                     const E& value) {
    (*a).data()[index] = value;
    return (*a).data()[index];
}

template <class E>
decltype(auto) arrayWriteAtUnchecked(const std::vector<E>* a,
                                     std::size_t index, const E& value) {
    (*a).data()[index] = value;
    return (*a).data()[index];
}

// A bounds-checked read with a default: the element at `index`, or `fallback`
// when the array is shorter. A destructuring pattern default (`[a = 1] = xs`)
// reads its element this way, so a missing element takes the default instead
// of panicking.
template <class E>
E arrayAtOrDefault(const Array<E>& a, double index, E fallback) {
    if (!indexInRange(index, a->size())) return fallback;
    return (*a)[static_cast<std::size_t>(index)];
}

template <class E, class I, std::enable_if_t<std::is_integral_v<I>, int> = 0>
E arrayAtOrDefault(const Array<E>& a, I index, E fallback) {
    if (!integerIndexInRange(index, a->size())) return fallback;
    return (*a)[static_cast<std::size_t>(index)];
}

template <class E>
void arrayWriteAt(const Array<E>& a, double index, const E& value) {
    double i = index;
    if (std::trunc(i) == i && i < 0.0) i += static_cast<double>(a->size());
    if (!indexInRange(i, a->size())) arrayIndexPanic(index, a->size());
    (*a)[static_cast<std::size_t>(i)] = value;
}

template <class E, class I, std::enable_if_t<std::is_integral_v<I>, int> = 0>
void arrayWriteAt(const Array<E>& a, I index, const E& value) {
    const std::size_t size = a->size();
    // Fast path as in integral arrayAt above: non-negative in-range
    // indices write directly; everything else takes the slow path below.
    if constexpr (std::is_same_v<std::remove_cv_t<I>, bool>) {
        if (static_cast<std::size_t>(index) < size) [[likely]] {
            (*a)[static_cast<std::size_t>(index)] = value;
            return;
        }
    } else if constexpr (std::is_signed_v<I>) {
        if (index >= 0 && static_cast<std::make_unsigned_t<I>>(index) < size) [[likely]] {
            (*a)[static_cast<std::size_t>(index)] = value;
            return;
        }
    } else {
        if (static_cast<std::make_unsigned_t<I>>(index) < size) [[likely]] {
            (*a)[static_cast<std::size_t>(index)] = value;
            return;
        }
    }
    I i = index;
    if constexpr (std::is_signed_v<I>) {
        if (i < 0) {
            using Unsigned = std::make_unsigned_t<I>;
            const Unsigned mag = static_cast<Unsigned>(-(i + 1)) + 1;
            if (mag > size) [[unlikely]] arrayIndexPanic(index, size);
            i = static_cast<I>(size - mag);
        }
    }
    if (!integerIndexInRange(i, size)) [[unlikely]] arrayIndexPanic(index, size);
    (*a)[static_cast<std::size_t>(i)] = value;
}

// The fixed-extent stack spelling (`std::array<E, N>*`, the proven-local
// array form) writes through the same checked paths with size N.
template <class E, std::size_t N>
void arrayWriteAt(std::array<E, N>* a, double index, const E& value) {
    double i = index;
    if (std::trunc(i) == i && i < 0.0) i += static_cast<double>(N);
    if (!indexInRange(i, N)) arrayIndexPanic(index, N);
    (*a)[static_cast<std::size_t>(i)] = value;
}

template <class E, std::size_t N, class I,
          std::enable_if_t<std::is_integral_v<I>, int> = 0>
void arrayWriteAt(std::array<E, N>* a, I index, const E& value) {
    if constexpr (std::is_same_v<std::remove_cv_t<I>, bool>) {
        if (static_cast<std::size_t>(index) < N) [[likely]] {
            (*a)[static_cast<std::size_t>(index)] = value;
            return;
        }
    } else if constexpr (std::is_signed_v<I>) {
        if (index >= 0 && static_cast<std::make_unsigned_t<I>>(index) < N) [[likely]] {
            (*a)[static_cast<std::size_t>(index)] = value;
            return;
        }
    } else {
        if (static_cast<std::make_unsigned_t<I>>(index) < N) [[likely]] {
            (*a)[static_cast<std::size_t>(index)] = value;
            return;
        }
    }
    I i = index;
    if constexpr (std::is_signed_v<I>) {
        if (i < 0) {
            using Unsigned = std::make_unsigned_t<I>;
            const Unsigned mag = static_cast<Unsigned>(-(i + 1)) + 1;
            if (mag > N) [[unlikely]] arrayIndexPanic(index, N);
            i = static_cast<I>(N - mag);
        }
    }
    if (!integerIndexInRange(i, N)) [[unlikely]] arrayIndexPanic(index, N);
    (*a)[static_cast<std::size_t>(i)] = value;
}

// The value-returning form of `arrayWriteAt`: an assignment expression used
// as a value (`y = arr[i] = v`) must yield the stored element, exactly like
// C++ `arr[i] = v`. Same index adjustment, bounds check and panic as the
// void form; the only difference is the returned reference.
template <class E>
decltype(auto) arrayWriteAtValue(const Array<E>& a, double index,
                                 const E& value) {
    double i = index;
    if (std::trunc(i) == i && i < 0.0) i += static_cast<double>(a->size());
    if (!indexInRange(i, a->size())) arrayIndexPanic(index, a->size());
    return (*a)[static_cast<std::size_t>(i)] = value;
}

template <class E, class I, std::enable_if_t<std::is_integral_v<I>, int> = 0>
decltype(auto) arrayWriteAtValue(const Array<E>& a, I index,
                                 const E& value) {
    const std::size_t size = a->size();
    if constexpr (std::is_same_v<std::remove_cv_t<I>, bool>) {
        if (static_cast<std::size_t>(index) < size) [[likely]] {
            return (*a)[static_cast<std::size_t>(index)] = value;
        }
    } else if constexpr (std::is_signed_v<I>) {
        if (index >= 0 && static_cast<std::make_unsigned_t<I>>(index) < size) [[likely]] {
            return (*a)[static_cast<std::size_t>(index)] = value;
        }
    } else {
        if (static_cast<std::make_unsigned_t<I>>(index) < size) [[likely]] {
            return (*a)[static_cast<std::size_t>(index)] = value;
        }
    }
    I i = index;
    if constexpr (std::is_signed_v<I>) {
        if (i < 0) {
            using Unsigned = std::make_unsigned_t<I>;
            const Unsigned mag = static_cast<Unsigned>(-(i + 1)) + 1;
            if (mag > size) [[unlikely]] arrayIndexPanic(index, size);
            i = static_cast<I>(size - mag);
        }
    }
    if (!integerIndexInRange(i, size)) [[unlikely]] arrayIndexPanic(index, size);
    return (*a)[static_cast<std::size_t>(i)] = value;
}

template <class E, std::size_t N>
decltype(auto) arrayWriteAtValue(std::array<E, N>* a, double index,
                                 const E& value) {
    double i = index;
    if (std::trunc(i) == i && i < 0.0) i += static_cast<double>(N);
    if (!indexInRange(i, N)) arrayIndexPanic(index, N);
    return (*a)[static_cast<std::size_t>(i)] = value;
}

template <class E, std::size_t N, class I,
          std::enable_if_t<std::is_integral_v<I>, int> = 0>
decltype(auto) arrayWriteAtValue(std::array<E, N>* a, I index,
                                 const E& value) {
    if constexpr (std::is_same_v<std::remove_cv_t<I>, bool>) {
        if (static_cast<std::size_t>(index) < N) [[likely]] {
            return (*a)[static_cast<std::size_t>(index)] = value;
        }
    } else if constexpr (std::is_signed_v<I>) {
        if (index >= 0 && static_cast<std::make_unsigned_t<I>>(index) < N) [[likely]] {
            return (*a)[static_cast<std::size_t>(index)] = value;
        }
    } else {
        if (static_cast<std::make_unsigned_t<I>>(index) < N) [[likely]] {
            return (*a)[static_cast<std::size_t>(index)] = value;
        }
    }
    I i = index;
    if constexpr (std::is_signed_v<I>) {
        if (i < 0) {
            using Unsigned = std::make_unsigned_t<I>;
            const Unsigned mag = static_cast<Unsigned>(-(i + 1)) + 1;
            if (mag > N) [[unlikely]] arrayIndexPanic(index, N);
            i = static_cast<I>(N - mag);
        }
    }
    if (!integerIndexInRange(i, N)) [[unlikely]] arrayIndexPanic(index, N);
    return (*a)[static_cast<std::size_t>(i)] = value;
}

template <class E>
Array<E> arrayFromArray(const Array<E>& src) {
    return makeArray<E>(*src);
}

template <class Tag>
Array<double> arrayFromTyped(const TypedArray<Tag>& src) {
    auto values = makeArray<double>();
    values->reserve(src->length);
    for (std::size_t i = 0; i < src->length; ++i) {
        values->push_back(Tag::read(src->load(i)));
    }
    return values;
}

// -----------------------------------------------------------------------------
// The method surface (docs/language-spec/09-arrays-strings.md): mutation,
// callback iteration, searching and slicing over regular arrays.
// -----------------------------------------------------------------------------

// `a.push(v)`: in place; returns the new length (JS).
template <class E>
double arrayPush(const Array<E>& a, const E& value) {
    a->push_back(value);
    return static_cast<double>(a->size());
}

// A freshly constructed element (`a.push(new C())` / `a.push({...})`) is moved
// into the vector: the temporary would be destroyed right after the call, so
// the handle copy (and its atomic increment) is unobservable.
template <class E>
double arrayPush(const Array<E>& a, E&& value) {
    a->push_back(std::move(value));
    return static_cast<double>(a->size());
}

template <class E>
double arrayPush(std::vector<E>* a, const E& value) {
    a->push_back(value);
    return static_cast<double>(a->size());
}

template <class E>
double arrayPush(std::vector<E>* a, E&& value) {
    a->push_back(std::move(value));
    return static_cast<double>(a->size());
}

template <class ArrayHandle, class E>
double arrayInsertItems(const ArrayHandle& array, std::vector<E> items, bool atFront) {
    const auto position = atFront ? array->begin() : array->end();
    array->insert(position, std::make_move_iterator(items.begin()),
                  std::make_move_iterator(items.end()));
    return static_cast<double>(array->size());
}

inline double countedPushMultiples(__int128 first, __int128 bound,
                                   std::uint32_t period, bool inclusive) {
    // Both endpoints came from at most 64-bit integers. Widen before
    // subtracting one, including at the minimum signed counter.
    const __int128 last = inclusive ? bound : bound - 1;
    if (first > last) return 0.0;
    const auto floorDiv = [period](__int128 value) {
        return value / period - (value % period < 0 ? 1 : 0);
    };
    return static_cast<double>(floorDiv(last) - floorDiv(first - 1));
}

// A capacity hint for a counted push loop (codegen: emit/push_reserve.cpp).
// Capacity is not an observable cp3 value, so this can never change a program's
// result: it only reserves room for the pushes the loop is about to perform.
// The reservation is capped at 256 MiB of element storage so an unrelated huge
// loop bound cannot commit an unreasonable amount, and a failed reservation is
// ignored because ordinary push growth is always correct.
//
// Over-reserve instead of exact-fitting `size + count`: codegen also emits
// this hint inside nested push loops (once per outer row), and an exact-fit
// reservation then reallocates and copies the whole prefix on every further
// row (quadratic traffic; the embedding-generation shape measured ~32.8 GB
// of copies). Doubling the current capacity makes growth geometric, so
// reallocations are logarithmic in the final size and total copying is
// O(final size) amortized. The 256 MiB cap still applies to the ASK count
// exactly as before (an over-cap ask is ignored entirely); the headroom is
// internal only and is clamped to the same count cap, never below the
// exact ask.
template <class E>
void arrayReservePush(const Array<E>& a, double count) {
    if (!(count > 0.0) || !std::isfinite(count)) return;
    constexpr double kCapBytes = 268435456.0;  // 256 MiB
    const double cap = kCapBytes / static_cast<double>(sizeof(E));
    const std::size_t current = a->size();
    if (static_cast<double>(current) >= cap) return;
    if (count > cap - static_cast<double>(current)) return;
    const std::size_t add = static_cast<std::size_t>(count);
    if (add == 0) return;
    const std::size_t total = detail::saturatingAdd(current, add);
    const std::size_t capacity = a->capacity();
    if (total <= capacity) return;
    const std::size_t doubled = detail::saturatingAdd(capacity, capacity);
    std::size_t target = std::max(total, doubled);
    const std::size_t capCount = static_cast<std::size_t>(cap);
    if (target > capCount) target = std::max(total, capCount);
    try {
        a->reserve(target);
    } catch (...) {
        // The hint is optional: pushes still grow the vector normally.
    }
}

template <class E>
void arrayReservePush(std::vector<E>* a, double count) {
    if (!(count > 0.0) || !std::isfinite(count)) return;
    constexpr double kCapBytes = 268435456.0;
    const double cap = kCapBytes / static_cast<double>(sizeof(E));
    const std::size_t current = a->size();
    if (static_cast<double>(current) >= cap) return;
    if (count > cap - static_cast<double>(current)) return;
    const std::size_t add = static_cast<std::size_t>(count);
    if (add == 0) return;
    const std::size_t total = detail::saturatingAdd(current, add);
    const std::size_t capacity = a->capacity();
    if (total <= capacity) return;
    const std::size_t doubled = detail::saturatingAdd(capacity, capacity);
    std::size_t target = std::max(total, doubled);
    const std::size_t capCount = static_cast<std::size_t>(cap);
    if (target > capCount) target = std::max(total, capCount);
    try {
        a->reserve(target);
    } catch (...) {
    }
}

// `a.pop()`: removes and returns the last element; an empty array yields
// `undefined` (an empty optional), matching JS.
template <class E>
std::optional<E> arrayPop(const Array<E>& a) {
    if (a->empty()) return std::nullopt;
    E value = a->back();
    a->pop_back();
    return value;
}

template <class E>
std::optional<E> arrayPop(std::vector<E>* a) {
    if (a->empty()) return std::nullopt;
    E value = a->back();
    a->pop_back();
    return value;
}

// `a.shift()`: removes and returns the first element; empty -> `undefined`.
template <class E>
std::optional<E> arrayShift(const Array<E>& a) {
    if (a->empty()) return std::nullopt;
    E value = a->front();
    a->erase(a->begin());
    return value;
}

// `a.unshift(v)`: inserts at the front; returns the new length.
template <class E>
double arrayUnshift(const Array<E>& a, const E& value) {
    a->insert(a->begin(), value);
    return static_cast<double>(a->size());
}

// A JS-style array callback accepts the element, its index and the receiver.
// cp3 lets the callback declare any prefix of that shape, so the adapter picks
// the widest call the lambda is invocable with. The `if constexpr` branches
// are discarded at instantiation time, which keeps one-parameter callbacks
// compiling exactly as before.
template <class E, class F>
decltype(auto) callArrayCallback(F& fn, const E& value, std::size_t index,
                                 const Array<E>& array) {
    if constexpr (std::is_invocable_v<F&, const E&, double, const Array<E>&>) {
        return fn(value, static_cast<double>(index), array);
    } else if constexpr (std::is_invocable_v<F&, const E&, double>) {
        return fn(value, static_cast<double>(index));
    } else if constexpr (std::is_invocable_v<F&, const E&>) {
        return fn(value);
    } else {
        return fn();
    }
}

// A reduce callback accepts `(accumulator, value, index, array)`; the same
// prefix rule applies.
template <class E, class F, class R>
decltype(auto) callArrayReduceCallback(F& fn, R& accumulator, const E& value,
                                       std::size_t index,
                                       const Array<E>& array) {
    if constexpr (std::is_invocable_v<F&, R&, const E&, double,
                                      const Array<E>&>) {
        return fn(accumulator, value, static_cast<double>(index), array);
    } else if constexpr (std::is_invocable_v<F&, R&, const E&, double>) {
        return fn(accumulator, value, static_cast<double>(index));
    } else {
        return fn(accumulator, value);
    }
}

// `a.map(fn)`: a fresh array of the callback results.
template <class R, class E, class F>
Array<R> arrayMap(const Array<E>& a, F fn) {
    auto out = makeArray<R>();
    out->reserve(a->size());
    for (std::size_t i = 0; i < a->size(); ++i) {
        out->push_back(callArrayCallback<E>(fn, (*a)[i], i, a));
    }
    return out;
}

// `a.flatMap(fn)`: map, then flatten one level.
template <class R, class E, class F>
Array<R> arrayFlatMap(const Array<E>& a, F fn) {
    auto out = makeArray<R>();
    for (std::size_t i = 0; i < a->size(); ++i) {
        Array<R> mapped = callArrayCallback<E>(fn, (*a)[i], i, a);
        out->insert(out->end(), mapped->begin(), mapped->end());
    }
    return out;
}

// `a.forEach(fn)`: the callback is called for its effects; the result is
// discarded, matching JS.
template <class E, class F>
void arrayForEach(const Array<E>& a, F fn) {
    for (std::size_t i = 0; i < a->size(); ++i) {
        (void)callArrayCallback<E>(fn, (*a)[i], i, a);
    }
}

// `a.filter(pred)`: a fresh array of the elements the predicate accepts.
template <class E, class F>
Array<E> arrayFilter(const Array<E>& a, F pred) {
    auto out = makeArray<E>();
    for (std::size_t i = 0; i < a->size(); ++i) {
        if (callArrayCallback<E>(pred, (*a)[i], i, a)) out->push_back((*a)[i]);
    }
    return out;
}

// `a.reduce(fn, initial)`: left fold over the initial value.
template <class R, class E, class F>
R arrayReduce(const Array<E>& a, F fn, const R& initial) {
    R acc = initial;
    for (std::size_t i = 0; i < a->size(); ++i) {
        acc = callArrayReduceCallback<E>(fn, acc, (*a)[i], i, a);
    }
    return acc;
}

// A fused eager map/filter/reduce pipeline. The compiler selects this only
// when each callback is proven pure. A thrown error must still come from the
// first failing phase in eager evaluation order.
template <class R, class I, class Get, class M, class P, class F>
R mapFilterReduceIndexed(I start, I end, Get at, M& map, P& pred, F& reduce,
                         const R& initial) {
    const auto finishEarlierPhases = [&](I i, bool checkFilter) {
        std::exception_ptr filterFailure;
        for (; i < end; ++i) {
            auto mapped = map(at(i));
            if (checkFilter && !filterFailure) {
                try {
                    (void)pred(mapped);
                } catch (...) {
                    filterFailure = std::current_exception();
                }
            }
        }
        if (filterFailure) std::rethrow_exception(filterFailure);
    };
    R acc = initial;
    for (I i = start; i < end; ++i) {
        auto mapped = map(at(i));
        bool keep;
        try {
            keep = pred(mapped);
        } catch (...) {
            finishEarlierPhases(i + 1, false);
            throw;
        }
        if (!keep) continue;
        try {
            acc = reduce(acc, mapped);
        } catch (...) {
            finishEarlierPhases(i + 1, true);
            throw;
        }
    }
    return acc;
}

template <class R, class E, class M, class P, class F>
R arrayMapFilterReduce(const Array<E>& a, M map, P pred, F reduce,
                       const R& initial) {
    return mapFilterReduceIndexed(std::size_t{0}, a->size(),
        [&](std::size_t i) -> decltype(auto) { return (*a)[i]; },
        map, pred, reduce, initial);
}

template <class R, class M, class P, class F>
R rangeMapFilterReduce(std::int64_t start, std::int64_t end, M map, P pred,
                       F reduce, const R& initial) {
    return mapFilterReduceIndexed(start, end, [](std::int64_t i) { return i; },
                                  map, pred, reduce, initial);
}

// `a.reduce(fn)` with no initial value (JS): the accumulator starts as the
// first element and an empty array is an error (JS throws; cp3 panics like the
// other runtime preconditions). The docs leave the no-initial form open
// (tests/areas/executions/SPEC-RESOLUTIONS.md, reduce_no_initial), so this follows JS.
template <class E, class F>
E arrayReduceNoInit(const Array<E>& a, F fn) {
    if (a->empty()) typedArrayPanic("reduce of empty array with no initial value");
    E acc = a->front();
    for (std::size_t i = 1; i < a->size(); ++i) {
        acc = callArrayReduceCallback<E>(fn, acc, (*a)[i], i, a);
    }
    return acc;
}

// `a.reduceRight(fn, initial)`: right fold over the initial value.
template <class R, class E, class F>
R arrayReduceRight(const Array<E>& a, F fn, const R& initial) {
    R acc = initial;
    for (std::size_t i = a->size(); i-- > 0;) {
        acc = callArrayReduceCallback<E>(fn, acc, (*a)[i], i, a);
    }
    return acc;
}

// `a.reduceRight(fn)` with no initial value (JS): the accumulator starts as
// the last element and an empty array is an error.
template <class E, class F>
E arrayReduceRightNoInit(const Array<E>& a, F fn) {
    if (a->empty()) typedArrayPanic("reduceRight of empty array with no initial value");
    E acc = a->back();
    for (std::size_t i = a->size() - 1; i-- > 0;) {
        acc = callArrayReduceCallback<E>(fn, acc, (*a)[i], i, a);
    }
    return acc;
}

// `a.lastIndexOf(x, from?)`: the last index equal to x, else -1. A negative
// from counts from the end; a positive from past the end is clamped.
template <class E>
double arrayLastIndexOf(const Array<E>& a, const E& value, double from = -1.0) {
    const std::size_t n = a->size();
    if (n == 0) return -1.0;
    double i = std::isnan(from) || from >= static_cast<double>(n)
                   ? static_cast<double>(n) - 1.0
                   : (from >= 0.0 ? std::trunc(from)
                                  : static_cast<double>(n) + std::trunc(from));
    for (std::ptrdiff_t k = static_cast<std::ptrdiff_t>(i); k >= 0; --k) {
        if ((*a)[static_cast<std::size_t>(k)] == value)
            return static_cast<double>(k);
    }
    return -1.0;
}

// `a.splice(start, deleteCount, ...items)`: mutating; returns the removed
// elements as a fresh array. Negative start counts from the end.
template <class E>
Array<E> arraySplice(const Array<E>& a, double start, double deleteCount,
                     std::vector<E> items) {
    const std::size_t at = startIndex(start, a->size());
    double dc = std::isnan(deleteCount) ? 0.0 : std::trunc(deleteCount);
    if (dc < 0.0) dc = 0.0;
    const std::size_t count =
        at >= a->size() ? 0 : std::min<std::size_t>(
                                   static_cast<std::size_t>(dc), a->size() - at);
    auto removed = makeArray<E>(a->begin() + static_cast<std::ptrdiff_t>(at),
                                a->begin() + static_cast<std::ptrdiff_t>(at + count));
    a->erase(a->begin() + static_cast<std::ptrdiff_t>(at),
             a->begin() + static_cast<std::ptrdiff_t>(at + count));
    a->insert(a->begin() + static_cast<std::ptrdiff_t>(at), items.begin(),
              items.end());
    return removed;
}

// `a.concat(...items)`: a fresh array; array arguments are spread.
template <class E>
Array<E> arrayConcat(const Array<E>& a, std::vector<E> rest) {
    auto out = makeArray<E>(*a);
    out->insert(out->end(), rest.begin(), rest.end());
    return out;
}

// `a.toSpliced(start, deleteCount, ...items)`: a fresh array with the
// splice applied; the receiver is untouched.
template <class E>
Array<E> arrayToSpliced(const Array<E>& a, double start, double deleteCount,
                        std::vector<E> items) {
    const std::size_t at = startIndex(start, a->size());
    double dc = std::isnan(deleteCount) ? 0.0 : std::trunc(deleteCount);
    if (dc < 0.0) dc = 0.0;
    const std::size_t count =
        at >= a->size() ? 0 : std::min<std::size_t>(
                                   static_cast<std::size_t>(dc), a->size() - at);
    auto out = makeArray<E>(*a);
    out->erase(out->begin() + static_cast<std::ptrdiff_t>(at),
               out->begin() + static_cast<std::ptrdiff_t>(at + count));
    out->insert(out->begin() + static_cast<std::ptrdiff_t>(at), items.begin(),
                items.end());
    return out;
}

// `a.with(index, value)`: a fresh array with one slot replaced. Negative
// indices count from the end; an out-of-range index leaves the copy equal
// to the receiver (JS throws, but cp3's arrays are the typed family - the
// copy keeps the value rather than failing the program).
template <class E>
Array<E> arrayWith(const Array<E>& a, double index, const E& value) {
    Array<E> out = makeArray<E>(*a);
    const std::size_t at = startIndex(index, a->size());
    if (at < out->size()) (*out)[at] = value;
    return out;
}

// `a.copyWithin(target, start, end?)`: mutating; copies elements from
// [start, end) onto `target`, handling overlap by snapshotting the source
// slice first. Returns the receiver.
template <class E>
Array<E> arrayCopyWithin(const Array<E>& a, double target, double start,
                         std::optional<double> end = std::nullopt) {
    const std::size_t to = startIndex(target, a->size());
    const std::size_t from = startIndex(start, a->size());
    const std::size_t bound = endIndex(end, a->size());
    if (to >= a->size() || from >= bound) return a;
    const std::size_t count =
        std::min(bound - from, a->size() - to);
    // Ordinary scalar arrays have contiguous, live elements. memmove
    // preserves snapshot semantics even when the ranges overlap.
    if constexpr ((std::is_arithmetic_v<E> || std::is_enum_v<E>) &&
                  !std::is_same_v<E, bool>) {
        std::memmove(a->data() + to, a->data() + from, count * sizeof(E));
    } else {
        const std::vector<E> snapshot(a->begin() + static_cast<std::ptrdiff_t>(from),
                                      a->begin() +
                                          static_cast<std::ptrdiff_t>(from + count));
        for (std::size_t i = 0; i < count; ++i) (*a)[to + i] = snapshot[i];
    }
    return a;
}

// `a.reverse()`: mutating; reverses in place and returns the receiver.
template <class E>
Array<E> arrayReverse(const Array<E>& a) {
    std::reverse(a->begin(), a->end());
    return a;
}

// `a.keys()`: the indices as a fresh usize array.
template <class E>
Array<std::size_t> arrayKeys(const Array<E>& a) {
    auto out = makeArray<std::size_t>();
    out->reserve(a->size());
    for (std::size_t i = 0; i < a->size(); ++i) out->push_back(i);
    return out;
}

// `a.values()`: a fresh copy of the elements.
template <class E>
Array<E> arrayValues(const Array<E>& a) {
    return makeArray<E>(*a);
}

// `a.entries()`: `[index, value]` pairs as a fresh array.
template <class E>
Array<std::tuple<std::size_t, E>> arrayEntries(const Array<E>& a) {
    std::vector<std::tuple<std::size_t, E>> out;
    out.reserve(a->size());
    for (std::size_t i = 0; i < a->size(); ++i) {
        out.emplace_back(i, (*a)[i]);
    }
    return makeArray<std::tuple<std::size_t, E>>(std::move(out));
}

// `a.find(pred)`: the first matching element, or `undefined`.
template <class E, class F>
std::optional<E> arrayFind(const Array<E>& a, F pred) {
    for (std::size_t i = 0; i < a->size(); ++i) {
        if (callArrayCallback<E>(pred, (*a)[i], i, a)) return (*a)[i];
    }
    return std::nullopt;
}

// `a.findLast(pred)`: the last matching element, or `undefined`.
template <class E, class F>
std::optional<E> arrayFindLast(const Array<E>& a, F pred) {
    for (std::size_t i = a->size(); i-- > 0;) {
        if (callArrayCallback<E>(pred, (*a)[i], i, a)) return (*a)[i];
    }
    return std::nullopt;
}

// `a.findIndex(pred)`: the first matching index, or -1.
template <class E, class F>
double arrayFindIndex(const Array<E>& a, F pred) {
    for (std::size_t i = 0; i < a->size(); ++i) {
        if (callArrayCallback<E>(pred, (*a)[i], i, a)) {
            return static_cast<double>(i);
        }
    }
    return -1.0;
}

// `a.findLastIndex(pred)`: the last matching index, or -1.
template <class E, class F>
double arrayFindLastIndex(const Array<E>& a, F pred) {
    for (std::size_t i = a->size(); i-- > 0;) {
        if (callArrayCallback<E>(pred, (*a)[i], i, a)) {
            return static_cast<double>(i);
        }
    }
    return -1.0;
}

// `a.some(pred)` / `a.every(pred)`: short-circuiting, so the call count and
// order match JS (the corpus pins both).
template <class E, class F>
bool arraySome(const Array<E>& a, F pred) {
    for (std::size_t i = 0; i < a->size(); ++i) {
        if (callArrayCallback<E>(pred, (*a)[i], i, a)) return true;
    }
    return false;
}

template <class E, class F>
bool arrayEvery(const Array<E>& a, F pred) {
    for (std::size_t i = 0; i < a->size(); ++i) {
        if (!callArrayCallback<E>(pred, (*a)[i], i, a)) return false;
    }
    return true;
}

// `a.at(index)`: a relative index accessor; negative indices count from the
// end, out-of-range indices produce `undefined`.
template <class E>
std::optional<E> arrayElementAt(const Array<E>& a, double index) {
    if (std::isnan(index)) index = 0.0;
    double i = std::trunc(index);
    if (i < 0.0) i += static_cast<double>(a->size());
    if (!(i >= 0.0) || i >= static_cast<double>(a->size())) {
        return std::nullopt;
    }
    return (*a)[static_cast<std::size_t>(i)];
}

// `a.indexOf(x, from?)`: the first index equal to x, else -1.
template <class E>
double arrayIndexOf(const Array<E>& a, const E& value, double from = 0.0) {
    const std::size_t start = startIndex(from, a->size());
    for (std::size_t i = start; i < a->size(); ++i) {
        if ((*a)[i] == value) return static_cast<double>(i);
    }
    return -1.0;
}

// `a.includes(x, from?)`: SameValueZero (the double instantiation finds NaN
// and treats +0/-0 as equal, matching JS).
template <class E>
bool arrayIncludes(const Array<E>& a, const E& value, double from = 0.0) {
    const std::size_t start = startIndex(from, a->size());
    for (std::size_t i = start; i < a->size(); ++i) {
        if (sameValueZero((*a)[i], value)) return true;
    }
    return false;
}

// `a.slice(start?, end?)`: a shallow copy; negative indices count from the
// end (the same relative-index rule the typed views and `fill` use).
template <class E>
Array<E> arraySlice(const Array<E>& a, double start = 0.0,
                    std::optional<double> end = std::nullopt) {
    const std::size_t from = startIndex(start, a->size());
    const std::size_t to = endIndex(end, a->size());
    std::vector<E> out;
    if (to > from) {
        out.assign(a->begin() + static_cast<std::ptrdiff_t>(from),
                   a->begin() + static_cast<std::ptrdiff_t>(to));
    }
    return makeArray<E>(std::move(out));
}

// `a.flat()`: one level, a fresh array.
template <class E>
Array<E> arrayFlat(const Array<Array<E>>& a) {
    std::vector<E> out;
    for (const Array<E>& inner : *a) {
        out.insert(out.end(), inner->begin(), inner->end());
    }
    return makeArray<E>(std::move(out));
}

// `a.unique()`: in place; removes adjacent duplicates (`std::unique`).
template <class E>
Array<E> arrayUnique(const Array<E>& a) {
    a->erase(std::unique(a->begin(), a->end()), a->end());
    return a;
}

// `a.shuffle()`: in place Fisher-Yates with a seeded engine.
template <class E>
Array<E> arrayShuffle(const Array<E>& a) {
    static thread_local std::mt19937 engine(std::random_device{}());
    std::shuffle(a->begin(), a->end(), engine);
    return a;
}

// `a.binarySearch(target)`: `std::lower_bound` over a sorted array (the first
// equal slot), or -1 when the target is absent. A debug build checks the
// sorted precondition with a panic (docs 09: unsorted is a footgun, not an
// error, so release skips the check).
template <class E>
double arrayBinarySearch(const Array<E>& a, const E& target) {
#ifndef NDEBUG
    if (!std::is_sorted(a->begin(), a->end())) {
        typedArrayPanic("binarySearch on an unsorted array");
    }
#endif
    const auto it = std::lower_bound(a->begin(), a->end(), target);
    if (it == a->end() || !(*it == target)) return -1.0;
    return static_cast<double>(it - a->begin());
}

// A value-union slot (`(number | string)[]` -> `std::variant`): `===` only
// matches when the union currently holds the same alternative (exact
// type+value, TS-style).
template <class... Ts, class V>
bool unionStrictEquals(const std::variant<Ts...>& value, const V& other) {
    if (const V* held = std::get_if<V>(&value)) return *held == other;
    return false;
}

// JS ToNumber over the primitive alternatives of a value union (spec 05: the
// loose `==` coerces, the strict `===` does not). Booleans are 0/1; a string
// parses whole-text after JS whitespace trimming, empty is 0 and anything
// malformed is NaN so the comparison is false.
inline double looseToNumber(double v) { return v; }
inline double looseToNumber(bool v) { return v ? 1.0 : 0.0; }
inline double looseToNumber(const std::string& text) {
    const char* first = text.c_str();
    while (*first == ' ' || *first == '\t' || *first == '\n' ||
           *first == '\r' || *first == '\f' || *first == '\v') {
        ++first;
    }
    if (*first == '\0') return 0.0;
    char* last = nullptr;
    const double value = std::strtod(first, &last);
    while (*last == ' ' || *last == '\t' || *last == '\n' || *last == '\r' ||
           *last == '\f' || *last == '\v') {
        ++last;
    }
    if (*last != '\0') return std::numeric_limits<double>::quiet_NaN();
    return value;
}

// The loose form (`==`): a different alternative compares by JS abstract
// equality, so `1 == "1"` and `1 == true` hold for a union-held value.
template <class... Ts, class V>
bool unionLooseEquals(const std::variant<Ts...>& value, const V& other) {
    if (const V* held = std::get_if<V>(&value)) return *held == other;
    return std::visit(
        [&](const auto& held) {
            return looseToNumber(held) == looseToNumber(other);
        },
        value);
}

}  // namespace cp3::runtime
