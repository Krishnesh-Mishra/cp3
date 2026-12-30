// =============================================================================
// cp3/core/checked.hpp - checked numeric conversions for explicit casts.
//
// `parseTo<T>(value)` and `value as T` are the explicit conversion forms. A
// conversion that narrows a runtime value checks the value and throws a cp3
// Error instead of silently truncating or invoking undefined behaviour:
//
//   * a fractional value cannot become an integer;
//   * a value outside the target's range throws (64/128-bit bounds are checked
//     against 2^63 / 2^64 / 2^127 / 2^128, since `double` cannot represent
//     MAX exactly);
//   * a floating target keeps C++'s ordinary conversion (including `f32`
//     rounding).
//
// Widening conversions pass through the same helper unchanged, so callers do
// not need to distinguish widening from narrowing at the emission site.
//
// v0.3.0 §3.6: a numeric conversion never loses information silently. A value
// out of range (or a fraction into an integer slot) throws a `RangeError`; text
// that is not a valid number at all throws a `SyntaxError`. The exact integer
// text parser (`integerFromText`) backs `parseTo` on a runtime string and the
// package-boundary string -> integer conversion.
// =============================================================================
#pragma once

#include <cmath>
#include <cerrno>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string>
#include <string_view>
#include <type_traits>

#ifdef CP3_CHECKED_FAST_FLOAT
#include <cfenv>
#include <fast_float/fast_float.h>
#endif

#include "cp3/core/error.hpp"

namespace cp3::runtime::checked {

// Forward declaration: the exact text parser below is the 128-bit-safe
// narrowing path (a 128-bit source cannot go through `double` without loss).
template <typename T>
T integerFromText(const std::string& text, const char* target);

namespace detail {

// The exact "value <text> is out of range for <target>" report. v0.3.0: a
// `RangeError` handle (so a cp3 `try { } catch (e)` sees `e.name` ==
// "RangeError"), not the bare `Error` the old helper threw.
[[noreturn]] inline void outOfRange(const std::string& value,
                                     const char* target) {
    throw ::cp3::runtime::Thrown::makeError(
        ::cp3::runtime::makeRef<::cp3::RangeError>(
            "value " + value + " is out of range for " + target));
}

[[noreturn]] inline void outOfRange(double value, const char* target) {
    outOfRange(::cp3::runtime::toString(value), target);
}

// The "not valid text" report: a `SyntaxError` handle.
[[noreturn]] inline void badText(const std::string& text, const char* target) {
    throw ::cp3::runtime::Thrown::makeError(
        ::cp3::runtime::makeRef<::cp3::SyntaxError>(
            "cannot parse '" + text + "' as " + target));
}

template <typename T>
bool fitsInteger(double value) noexcept {
    if (!std::isfinite(value) || std::trunc(value) != value) return false;
    if constexpr (sizeof(T) > 8) {
        // 128-bit integer: compare in long double so the boundary itself is
        // exact (a double cannot represent 2^127).
        const long double magnitude =
            std::ldexp(1.0L, std::is_signed_v<T> ? 127 : 128);
        const long double v = static_cast<long double>(value);
        if constexpr (std::is_signed_v<T>) {
            return v >= -magnitude && v < magnitude;
        } else {
            return v >= 0.0L && v < magnitude;
        }
    } else if constexpr (std::is_signed_v<T>) {
        if constexpr (sizeof(T) >= 8) {
            // [-2^63, 2^63): the upper bound is exclusive because 2^63 is
            // representable as a double but not as an int64_t.
            return value >= -9223372036854775808.0 &&
                   value < 9223372036854775808.0;
        } else {
            return value >= static_cast<double>(std::numeric_limits<T>::min()) &&
                   value <= static_cast<double>(std::numeric_limits<T>::max());
        }
    } else {
        if constexpr (sizeof(T) >= 8) {
            return value >= 0.0 && value < 18446744073709551616.0;
        } else {
            return value >= 0.0 &&
                   value <= static_cast<double>(std::numeric_limits<T>::max());
        }
    }
}

// The exclusive upper bound of an integer type's magnitude: 2^(bits-1) for a
// signed type (the positive limit + 1), 2^bits for an unsigned one. The 128-bit
// unsigned case is handled by the caller (1 << 128 is not representable).
inline unsigned __int128 integerLimitBits(int bits, bool isSigned) noexcept {
    const unsigned __int128 one = 1;
    return one << static_cast<unsigned>(isSigned ? bits - 1 : bits);
}

}  // namespace detail

/// Convert a `double` to `T`, throwing a `RangeError` when an integral target
/// cannot represent it.
template <typename T>
T narrow(double value, const char* target) {
    if constexpr (std::is_integral_v<T>) {
        if (!detail::fitsInteger<T>(value)) [[unlikely]] detail::outOfRange(value, target);
    } else if constexpr (sizeof(T) < sizeof(double)) {
        if (std::isfinite(value) && static_cast<double>(static_cast<T>(value)) != value) [[unlikely]] {
            detail::outOfRange(value, target);
        }
    }
    return static_cast<T>(value);
}

// ---------------------------------------------------------------------------
// Checked native integer arithmetic (v0.3.0 §3.3: overflow traps in every
// mode). Codegen emits these for native integer operands; `T` is the semantic
// result type (no promotions - `u8 + u8` is checked as `u8`).
// ---------------------------------------------------------------------------

// [[gnu::cold]] on the always-throwing helper: its body leaves the hot path
// (mirrors the CP3_NOINLINE guard shape in cp3/core/arith.hpp).
#if defined(__GNUC__) || defined(__clang__)
#define CP3_CHECKED_NORETURN_COLD [[noreturn, gnu::cold]]
#else
#define CP3_CHECKED_NORETURN_COLD [[noreturn]]
#endif

CP3_CHECKED_NORETURN_COLD inline void overflow(const char* op) {
    throw Thrown::make(std::string("integer overflow in '") + op + "'");
}

[[noreturn]] inline void divideByZero() {
    throw Thrown::make(std::string("integer division by zero"));
}

template <typename T, typename A, typename B>
T add(A a, B b) {
    const T x = static_cast<T>(a);
    const T y = static_cast<T>(b);
#if defined(__GNUC__) || defined(__clang__)
    T result;
    if (__builtin_add_overflow(x, y, &result)) [[unlikely]] overflow("+");
    return result;
#else
    if constexpr (std::is_signed_v<T>) {
        if ((y > 0 && x > std::numeric_limits<T>::max() - y) ||
            (y < 0 && x < std::numeric_limits<T>::min() - y)) [[unlikely]] {
            overflow("+");
        }
    } else {
        if (x > std::numeric_limits<T>::max() - y) [[unlikely]] overflow("+");
    }
    return static_cast<T>(x + y);
#endif
}

// The emitter admits only pure, non-throwing projections from a regular
// array element to the same integer type. Bound every prefix, including
// the first one, before letting the optimizer reassociate the additions.
template <class E, class Range, class Acc, class Project>
void wideningSum(const Range& values, Acc& total, Project project) {
    using Limits = std::numeric_limits<Acc>;
    using U = std::make_unsigned_t<Acc>;
    static_assert(std::is_integral_v<E> && std::is_integral_v<Acc>);
    static_assert(sizeof(E) < sizeof(Acc) && sizeof(Acc) >= 4);
    static_assert(!std::is_signed_v<E> || std::is_signed_v<Acc>);
    const auto n = values.size();
    if (n == 0) return;

    // Unsigned subtraction computes the exact distance even from INT_MIN
    // to INT_MAX. Both divisors are compile-time constants.
    const U up = static_cast<U>(Limits::max()) - static_cast<U>(total);
    bool safe = n <= up / static_cast<U>(std::numeric_limits<E>::max());
    if constexpr (std::is_signed_v<E>) {
        const U down = static_cast<U>(total) - static_cast<U>(Limits::min());
        constexpr U magnitude = U{0} - static_cast<U>(std::numeric_limits<E>::min());
        safe = safe && n <= down / magnitude;
    }
    if (safe) {
        Acc sum = total;
        for (E item : values) sum += static_cast<Acc>(project(item));
        total = sum;
    } else {
        // Publish every successful prefix. A catch can observe the sum
        // immediately before the failing addition.
        for (E item : values) total = add<Acc>(total, project(item));
    }
}

template <typename T, typename A, typename B>
T sub(A a, B b) {
    const T x = static_cast<T>(a);
    const T y = static_cast<T>(b);
#if defined(__GNUC__) || defined(__clang__)
    T result;
    if (__builtin_sub_overflow(x, y, &result)) [[unlikely]] overflow("-");
    return result;
#else
    if constexpr (std::is_signed_v<T>) {
        if ((y < 0 && x > std::numeric_limits<T>::max() + y) ||
            (y > 0 && x < std::numeric_limits<T>::min() + y)) [[unlikely]] {
            overflow("-");
        }
    } else {
        if (x < y) [[unlikely]] overflow("-");
    }
    return static_cast<T>(x - y);
#endif
}

template <typename T, typename A, typename B>
T mul(A a, B b) {
    const T x = static_cast<T>(a);
    const T y = static_cast<T>(b);
#if defined(__GNUC__) || defined(__clang__)
    T result;
    if (__builtin_mul_overflow(x, y, &result)) [[unlikely]] overflow("*");
    return result;
#else
    if (x == 0 || y == 0) return 0;
    if constexpr (std::is_signed_v<T>) {
        if ((x == -1 && y == std::numeric_limits<T>::min()) ||
            (y == -1 && x == std::numeric_limits<T>::min())) [[unlikely]] {
            overflow("*");
        }
        if (y > 0) {
            if (x > std::numeric_limits<T>::max() / y ||
                x < std::numeric_limits<T>::min() / y) [[unlikely]] {
                overflow("*");
            }
        } else {
            if (x > std::numeric_limits<T>::min() / y ||
                x < std::numeric_limits<T>::max() / y) [[unlikely]] {
                overflow("*");
            }
        }
    } else {
        if (x > std::numeric_limits<T>::max() / y) [[unlikely]] overflow("*");
    }
    return static_cast<T>(x * y);
#endif
}

template <typename T, typename A, typename B>
T div(A a, B b) {
    const T x = static_cast<T>(a);
    const T y = static_cast<T>(b);
    if (y == 0) [[unlikely]] divideByZero();
    if constexpr (std::is_signed_v<T>) {
        if (x == std::numeric_limits<T>::min() && y == -1) [[unlikely]] overflow("/");
    }
    return static_cast<T>(x / y);
}

template <typename T, typename A, typename B>
T mod(A a, B b) {
    const T x = static_cast<T>(a);
    const T y = static_cast<T>(b);
    if (y == 0) [[unlikely]] divideByZero();
    if constexpr (std::is_signed_v<T>) {
        if (x == std::numeric_limits<T>::min() && y == -1) return 0;
    }
    return static_cast<T>(x % y);
}

// ---------------------------------------------------------------------------
// Explicitly wrapping arithmetic (v0.3.0 §3.3): the escape hatch for hash
// functions such as FNV that rely on modulo-2^N arithmetic. Checked `+ - *`
// stay the default. Each wraps at the receiver's width and never traps.
// ---------------------------------------------------------------------------

template <typename T, typename A, typename B>
T wrappingAdd(A a, B b) {
    using U = std::make_unsigned_t<T>;
    return static_cast<T>(static_cast<U>(static_cast<T>(a)) +
                          static_cast<U>(static_cast<T>(b)));
}

template <typename T, typename A, typename B>
T wrappingSub(A a, B b) {
    using U = std::make_unsigned_t<T>;
    return static_cast<T>(static_cast<U>(static_cast<T>(a)) -
                          static_cast<U>(static_cast<T>(b)));
}

template <typename T, typename A, typename B>
T wrappingMul(A a, B b) {
    using U = std::make_unsigned_t<T>;
    return static_cast<T>(static_cast<U>(static_cast<T>(a)) *
                          static_cast<U>(static_cast<T>(b)));
}

template <typename T, typename A>
T neg(A a) {
    const T x = static_cast<T>(a);
    if constexpr (std::is_signed_v<T>) {
        if (x == std::numeric_limits<T>::min()) [[unlikely]] overflow("unary -");
    } else {
        if (x != 0) [[unlikely]] overflow("unary -");
    }
    return static_cast<T>(-x);
}

// ---------------------------------------------------------------------------
// Checked integer -> integer narrowing (v0.3.0 §3.6). A `double` source goes
// through `narrow(double)`; an integral source is range-checked exactly:
//   * if the target range contains the source range, the cast is plain;
//   * otherwise, up to 64 bits on both sides the check compares in
//     `__int128` (exact for every 64-bit integer, either sign);
//   * a 128-bit side is checked through the exact decimal text parser, so a
//     128-bit value never loses precision and never truncates.
// An integral source into `double` takes a plain cast when |value| <= 2^53
// (always for <=32-bit sources); larger values keep the round-trip check.
// ---------------------------------------------------------------------------
template <typename T, typename A,
          std::enable_if_t<std::is_integral_v<A> &&
                               !std::is_same_v<A, bool>, int> = 0>
T narrow(A value, const char* target) {
    // The fast paths below never read `target` in some instantiations.
    (void)target;
    if constexpr (std::is_floating_point_v<T>) {
        // The round-trip check, kept unchanged for every case the fast
        // paths do not prove exact (f32 targets, 128-bit sources, and
        // |value| > 2^53, some of which are still exact).
        [[maybe_unused]] const auto checkedConvert = [&]() -> T {
            const T converted = static_cast<T>(value);
            // Check the round trip only after ruling out an out-of-range
            // cast back to A. This also works for u128 where long double
            // can round.
            if (!detail::fitsInteger<A>(static_cast<double>(converted)) ||
                static_cast<A>(converted) != value) [[unlikely]] {
                detail::outOfRange(::cp3::runtime::toString(value), target);
            }
            return converted;
        };
        if constexpr (std::is_same_v<T, double> && sizeof(A) <= 4) {
            // Every <=32-bit integer is exactly representable in double.
            return static_cast<T>(value);
        } else if constexpr (std::is_same_v<T, double> && sizeof(A) == 8) {
            // |value| <= 2^53 is exactly representable in double; test the
            // bound with 64-bit integer compares only (identical admission
            // set to the __int128 form: 2^53 is exact, 2^53+1 is not).
            if constexpr (std::is_signed_v<A>) {
                if (value >= -(std::int64_t{1} << 53) &&
                    value <= (std::int64_t{1} << 53)) {
                    return static_cast<T>(value);
                }
            } else {
                if (value <= (std::uint64_t{1} << 53)) {
                    return static_cast<T>(value);
                }
            }
            return checkedConvert();
        } else {
            return checkedConvert();
        }
    } else if constexpr (sizeof(A) <= 8 && sizeof(T) <= 8) {
        constexpr int aBits = static_cast<int>(sizeof(A) * 8);
        constexpr int tBits = static_cast<int>(sizeof(T) * 8);
        constexpr bool aSigned = std::is_signed_v<A>;
        constexpr bool tSigned = std::is_signed_v<T>;
        // The target range contains the whole source range: same
        // signedness and wider-or-equal, or unsigned -> signed strictly
        // wider (u32 -> i64, but not u64 -> i64). Signed -> unsigned never
        // contains the negatives.
        constexpr bool alwaysInRange =
            (aSigned == tSigned && tBits >= aBits) ||
            (!aSigned && tSigned && tBits > aBits);
        if constexpr (alwaysInRange) {
            return static_cast<T>(value);
        } else {
            // Exact check in signed __int128: every <=64-bit integer
            // (signed or unsigned) fits exactly, so one compare handles
            // all sign combinations. The bounds are the sizeof-based
            // ranges of the old check: [-2^(n-1), 2^(n-1)) signed,
            // [0, 2^n) unsigned.
            const __int128 v = static_cast<__int128>(value);
            if constexpr (tSigned) {
                const __int128 limit =
                    static_cast<__int128>(1) << (tBits - 1);
                if (v < -limit || v >= limit) [[unlikely]] {
                    detail::outOfRange(::cp3::runtime::toString(value), target);
                }
            } else {
                const __int128 limit = static_cast<__int128>(1) << tBits;
                if (v < 0 || v >= limit) [[unlikely]] {
                    detail::outOfRange(::cp3::runtime::toString(value), target);
                }
            }
            return static_cast<T>(value);
        }
    } else {
        // Preserve all digits on the 128-bit path.
        return integerFromText<T>(::cp3::runtime::toString(value), target);
    }
}

// ---------------------------------------------------------------------------
// String -> integer (v0.3.0 §3.6): the exact text parser behind `parseTo`.
//
//   * text that is not a valid integer literal (empty, a stray character, a
//     trailing fraction/exponent for an integer target) throws `SyntaxError`;
//   * a value outside the target's range throws `RangeError` naming the text
//     and the target;
//   * a fraction/exponent is an inexact conversion and throws `RangeError`.
//
// Accepted: optional surrounding ASCII whitespace, an optional `+`/`-` sign,
// and decimal / `0x` / `0b` / `0o` digits with `_` separators (the same
// spellings cp3's own integer literals accept).
// ---------------------------------------------------------------------------
template <typename T>
T integerFromText(const std::string& text, const char* target) {
    static_assert(std::is_integral_v<T> && !std::is_same_v<T, bool>,
                  "integerFromText<T> requires an integer T");
    std::size_t i = 0;
    const auto isSpace = [](char c) {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' ||
               c == '\v';
    };
    while (i < text.size() && isSpace(text[i])) ++i;
    bool negative = false;
    if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
        negative = text[i] == '-';
        ++i;
    }
    int base = 10;
    if (i + 1 < text.size() && text[i] == '0') {
        const char p = text[i + 1];
        if (p == 'x' || p == 'X') { base = 16; i += 2; }
        else if (p == 'b' || p == 'B') { base = 2; i += 2; }
        else if (p == 'o' || p == 'O') { base = 8; i += 2; }
    }
    bool sawDigit = false;
    unsigned __int128 value = 0;
    const unsigned __int128 kMax128 = ~(static_cast<unsigned __int128>(0));
    // Consume a decimal prefix without a 128-bit division per digit. Resume
    // at any suffix for the usual separator, whitespace and error handling.
    // On uint64 overflow, restart at the first digit with full precision.
    if (base == 10) {
        std::uint64_t magnitude = 0;
        const char* begin = text.data();
        const auto parsed = std::from_chars(begin + i, begin + text.size(), magnitude);
        if (parsed.ec == std::errc{}) {
            value = magnitude;
            sawDigit = true;
            i = static_cast<std::size_t>(parsed.ptr - begin);
        }
    }
    for (; i < text.size(); ++i) {
        const char c = text[i];
        if (isSpace(c)) {
            // Trailing whitespace is allowed only after the digits.
            if (!sawDigit) detail::badText(text, target);
            bool restSpace = true;
            for (std::size_t j = i; j < text.size(); ++j) {
                if (!isSpace(text[j])) { restSpace = false; break; }
            }
            if (!restSpace) detail::badText(text, target);
            break;
        }
        if (c == '_') continue;
        if (base == 10 && (c == '.' || c == 'e' || c == 'E')) {
            // Validate the complete decimal syntax before reporting loss.
            std::string decimal;
            for (const char item : text) if (item != '_') decimal += item;
            const char* begin = decimal.c_str();
            char* end = nullptr;
            std::strtod(begin, &end);
            if (end == begin) detail::badText(text, target);
            while (end != begin + decimal.size() && isSpace(*end)) ++end;
            if (end != begin + decimal.size()) detail::badText(text, target);
            detail::outOfRange(text, target);
        }
        int digit = -1;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        if (digit < 0 || digit >= base) detail::badText(text, target);
        const unsigned __int128 d = static_cast<unsigned>(digit);
        const unsigned __int128 b = static_cast<unsigned>(base);
        if (value > (kMax128 - d) / b) {
            detail::outOfRange(text, target);  // above 2^128-1
        }
        value = value * b + d;
        sawDigit = true;
    }
    if (!sawDigit) detail::badText(text, target);
    // Range-check against T's exact limits.
    if constexpr (sizeof(T) > 8) {
        if (negative && value != 0 && !std::is_signed_v<T>) {
            detail::outOfRange(text, target);
        }
        if constexpr (std::is_signed_v<T>) {
            const unsigned __int128 limit =
                static_cast<unsigned __int128>(1) << 127;
            if (negative ? value > limit : value >= limit) {
                detail::outOfRange(text, target);
            }
        } else {
            if (value > kMax128) detail::outOfRange(text, target);
        }
    } else {
        if constexpr (std::is_signed_v<T>) {
            const unsigned __int128 limit = detail::integerLimitBits(
                static_cast<int>(sizeof(T) * 8), true);
            if (negative ? value > limit : value >= limit) {
                detail::outOfRange(text, target);
            }
        } else {
            if (negative && value != 0) detail::outOfRange(text, target);
            const unsigned __int128 limit = detail::integerLimitBits(
                static_cast<int>(sizeof(T) * 8), false);
            if (value >= limit) detail::outOfRange(text, target);
        }
    }
    if (negative) {
        if (value == 0) return static_cast<T>(0);
        return static_cast<T>(static_cast<T>(-value));
    }
    return static_cast<T>(value);
}

// Package boundaries accept signed decimal text, the same representation
// emitted for a DecimalString on the other side of the boundary.
template <typename T>
T parseDecimalInt(const std::string& text, const char* target) {
    const auto first = text.find_first_not_of(" \t\n\r\f\v");
    const auto last = text.find_last_not_of(" \t\n\r\f\v");
    if (first == std::string::npos) detail::badText(text, target);
    const auto digits = first + (text[first] == '+' || text[first] == '-');
    if (digits > last || text.find_first_not_of("0123456789", digits) <= last) {
        detail::badText(text, target);
    }
    return integerFromText<T>(text, target);
}

// ---------------------------------------------------------------------------
// String -> float (v0.3.0 §3.6): the exact text parser behind `parseTo` for an
// f32/f64 target. Bad text throws `SyntaxError`; a magnitude beyond the
// target's range throws `RangeError`.
// ---------------------------------------------------------------------------
template <typename T>
T floatingFromText(const std::string& text, const char* target) {
    const auto first = text.find_first_not_of(" \t\n\r\f\v");
    if (first == std::string::npos) detail::badText(text, target);
    const bool negative = text[first] == '-';
    const std::size_t start = first + (negative || text[first] == '+');
    if (start + 1 < text.size() && text[start] == '0') {
        const char prefix = text[start + 1];
        if (prefix == 'b' || prefix == 'B' || prefix == 'o' || prefix == 'O') {
            const auto magnitude = integerFromText<unsigned __int128>(text.substr(start), target);
            const T value = narrow<T>(magnitude, target);
            return negative ? -value : value;
        }
    }
    const auto last = text.find_last_not_of(" \t\n\r\f\v");
    const char* begin = text.c_str();
    double parsed = 0.0;
#ifdef CP3_CHECKED_FAST_FLOAT
    // Parse to double even for f32. The existing conversion rounds twice.
    // Defer partial matches (including hex), zero/underflow and non-default
    // rounding modes to the original parser and its error classification.
    if (start <= last && ((text[start] >= '0' && text[start] <= '9') ||
                          text[start] == '.') && std::fegetround() == FE_TONEAREST) {
        const auto end = begin + last + 1;
        const auto result = fast_float::from_chars(begin + (negative ? first : start),
                                                   end, parsed);
        if (result.ec != std::errc{} || result.ptr != end) parsed = 0.0;
    }
    if (parsed == 0.0)
#endif
    {
        char* finish = nullptr;
        errno = 0;
        parsed = std::strtod(begin, &finish);
        const bool underflow = parsed == 0.0 && errno == ERANGE;
        if (finish == begin || finish != begin + last + 1) detail::badText(text, target);
        if (underflow) detail::outOfRange(text, target);
    }
    if (!std::isfinite(parsed)) detail::outOfRange(text, target);
    const T narrowed = static_cast<T>(parsed);
    if (!std::isfinite(static_cast<double>(narrowed)) || (parsed != 0 && narrowed == 0)) {
        detail::outOfRange(text, target);
    }
    // A decimal integer can be compared exactly to the formatted floating
    // result. Decimal fractions use the usual rounding of the target width.
    if (start <= last && text.find_first_not_of("0123456789", start) > last) {
        auto nonzero = text.find_first_not_of('0', start);
        if (nonzero <= last) {
            char exact[320];
            const auto out = std::to_chars(exact, exact + sizeof(exact),
                                           std::abs(static_cast<double>(narrowed)),
                                           std::chars_format::fixed, 0);
            if (out.ec != std::errc{} || std::string_view(exact, out.ptr - exact) !=
                    std::string_view(text).substr(nonzero, last - nonzero + 1)) {
                detail::outOfRange(text, target);
            }
        }
    }
    return narrowed;
}

}  // namespace cp3::runtime::checked
