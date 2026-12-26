// =============================================================================
// cp3/std/math.hpp - `Math` (std/math) backing: JS-semantics scalar helpers.
//
// OWNERSHIP: the std/math family (src/std/math/**). Additive to the generated-code
// ABI (D14): all functions are `inline`, header-only, and mirror the STDLIB docs
// §04 Math signature table one-to-one.
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT
// -----------------------------------------------------------------------------
//   `Math.<fn>(args)` -> `::cp3::runtime::math::<fn>(args)` for the unary and
//   binary helpers; the variadic `min`/`max` take an initializer_list, so a
//   call lowers to `::cp3::runtime::math::min({a, b})`. `Math.PI`/`Math.E`
//   lower to `::cp3::runtime::math::kPi`/`kE`.
//
// -----------------------------------------------------------------------------
// SEMANTICS (pinned by tests/areas/executions/cases/stdlib/math)
// -----------------------------------------------------------------------------
//   * round(x) is JS Math.round: half toward +Infinity (floor(x + 0.5)), so
//     round(-0.5) is -0 (prints "0") and round(-1.5) is -1.
//   * min/max accept any argument count and propagate NaN; min() is +Infinity
//     and max() is -Infinity (ECMAScript).
//   * random() returns [0, 1).
//   * gcd/lcm operate on `number` (docs §04): std::gcd/std::lcm over the
//     truncated magnitude, so gcd(0, 5) == 5 and lcm(0, 5) == 0.
//   * Everything else maps onto <cmath> directly.
// =============================================================================
#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <numeric>
#include <random>

namespace cp3::runtime::math {

inline constexpr double kPi = 3.14159265358979323846264338327950288;
inline constexpr double kE = 2.71828182845904523536028747135266250;
inline constexpr double kLn2 = 0.693147180559945309417232121458176568;
inline constexpr double kLn10 = 2.30258509299404568401799145468436421;
inline constexpr double kLog2e = 1.44269504088896340735992468100189214;
inline constexpr double kLog10e = 0.434294481903251827651128918916605082;
inline constexpr double kSqrt1_2 = 0.707106781186547524400844362104849039;
inline constexpr double kSqrt2 = 1.41421356237309504880168872420969808;

// xoshiro256+ by David Blackman and Sebastiano Vigna, seeded with SplitMix64.
// Each thread converts the high 53 output bits exactly to a double in [0, 1).
inline double random() {
    static thread_local auto state = [] {
        std::random_device entropy;
        std::uint64_t seed = static_cast<std::uint64_t>(entropy()) << 32;
        seed |= entropy();
        std::array<std::uint64_t, 4> words{};
        for (auto& word : words) {
            std::uint64_t value = (seed += 0x9e3779b97f4a7c15ULL);
            value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
            value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
            word = value ^ (value >> 31);
        }
        return words;
    }();
    auto& [a, b, c, d] = state;
    const std::uint64_t output = a + d;
    const std::uint64_t carry = b << 17;
    c ^= a;
    d ^= b;
    b ^= c;
    a ^= d;
    c ^= carry;
    d = std::rotl(d, 45);
    return static_cast<double>(output >> 11) * 0x1.0p-53;
}

inline double sqrt(double x) { return std::sqrt(x); }
inline double cbrt(double x) {
    // Toolchains differ by an ulp on exact integer roots (LLVM expands
    // llvm.cbrt to a polynomial that lands cbrt(27) on 3.0000000000000004
    // where glibc/MSVC libm return exactly 3). JavaScript promises the exact
    // root; when the cube of the nearest integer equals the input exactly,
    // snap to it.
    const double root = std::cbrt(x);
    const double nearest = std::nearbyint(root);
    if (nearest * nearest * nearest == x) return nearest;
    return root;
}
inline double pow(double base, double exponent) {
    // Squaring is exactly the same IEEE-754 operation as the integral power
    // case and avoids dispatching to the general-purpose libm pow routine in
    // tight numeric loops.
    if (exponent == 2.0) return base * base;
    return std::pow(base, exponent);
}
inline double abs(double x) { return std::fabs(x); }
inline double floor(double x) { return std::floor(x); }
inline double ceil(double x) { return std::ceil(x); }

// JS Math.round: half toward +Infinity (not C's half-away-from-zero).
inline double round(double x) { return std::floor(x + 0.5); }

inline double trunc(double x) { return std::trunc(x); }
inline double log(double x) { return std::log(x); }
inline double log2(double x) { return std::log2(x); }
inline double log10(double x) { return std::log10(x); }
inline double sin(double x) { return std::sin(x); }
inline double cos(double x) { return std::cos(x); }
inline double tan(double x) { return std::tan(x); }
inline double asin(double x) { return std::asin(x); }
inline double acos(double x) { return std::acos(x); }
inline double atan(double x) { return std::atan(x); }
inline double atan2(double y, double x) { return std::atan2(y, x); }
inline double sinh(double x) { return std::sinh(x); }
inline double cosh(double x) { return std::cosh(x); }
inline double tanh(double x) { return std::tanh(x); }
inline double asinh(double x) { return std::asinh(x); }
inline double acosh(double x) { return std::acosh(x); }
inline double atanh(double x) { return std::atanh(x); }
inline double exp(double x) { return std::exp(x); }
inline double log1p(double x) { return std::log1p(x); }

// JS Math.sign: NaN and either zero are returned unchanged.
inline double sign(double x) {
    if (std::isnan(x) || x == 0.0) return x;
    return x < 0.0 ? -1.0 : 1.0;
}

// JS Math.hypot: no arguments is 0; infinities and NaNs propagate through
// std::hypot exactly as the scalar helper does.
inline double hypot(std::initializer_list<double> values) {
    double result = 0.0;
    for (double value : values) result = std::hypot(result, value);
    return result;
}

// Variadic min/max (ECMAScript): any NaN makes the result NaN; otherwise the
// smallest/largest argument wins. Empty input is +Infinity / -Infinity.
inline double min(std::initializer_list<double> values) {
    double result = std::numeric_limits<double>::infinity();
    for (double value : values) {
        if (std::isnan(value)) return value;
        if (value < result) result = value;
    }
    return result;
}

inline double max(std::initializer_list<double> values) {
    double result = -std::numeric_limits<double>::infinity();
    for (double value : values) {
        if (std::isnan(value)) return value;
        if (value > result) result = value;
    }
    return result;
}

namespace detail {

inline double max2(double a, double b) {
    if (std::isnan(a)) return a;
    if (std::isnan(b)) return b;
    if (a == 0.0 && b == 0.0) {
        return std::signbit(a) && std::signbit(b) ? -0.0 : 0.0;
    }
    return a > b ? a : b;
}

inline double min2(double a, double b) {
    if (std::isnan(a)) return a;
    if (std::isnan(b)) return b;
    if (a == 0.0 && b == 0.0) {
        return std::signbit(a) || std::signbit(b) ? -0.0 : 0.0;
    }
    return a < b ? a : b;
}

// A finite `double` truncated toward zero as a 64-bit integer; values outside
// the int64 range (or non-finite ones) are rejected.
inline bool toInt64(double x, std::int64_t& out) {
    if (!std::isfinite(x) || std::fabs(x) > 9.2e18) return false;
    out = static_cast<std::int64_t>(std::trunc(x));
    return true;
}

}  // namespace detail

inline double gcd(double a, double b) {
    std::int64_t ia = 0;
    std::int64_t ib = 0;
    if (!detail::toInt64(a, ia) || !detail::toInt64(b, ib)) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return static_cast<double>(std::gcd(ia, ib));
}

inline double lcm(double a, double b) {
    std::int64_t ia = 0;
    std::int64_t ib = 0;
    if (!detail::toInt64(a, ia) || !detail::toInt64(b, ib)) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return static_cast<double>(std::lcm(ia, ib));
}

// JS-equivalent to min(max(x, low), high): NaN propagates from any argument.
inline double clamp(double x, double low, double high) {
    return detail::min2(detail::max2(x, low), high);
}

inline double lerp(double start, double end, double t) {
    return start + (end - start) * t;
}

}  // namespace cp3::runtime::math
