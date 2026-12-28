// =============================================================================
// cp3/core/number.hpp - floating-point formatting for numeric methods.
// =============================================================================
#pragma once

#include <algorithm>
#include <cmath>
#include <charconv>
#include <limits>
#include <string>

namespace cp3::runtime::numbers {

namespace detail {

inline std::string cleanupExponent(std::string text) {
    const std::size_t e = text.find('e');
    if (e == std::string::npos || e + 2 >= text.size()) return text;
    const std::size_t digits = e + 1;
    if (text[digits] != '+' && text[digits] != '-') return text;
    std::size_t first = digits + 1;
    while (first + 1 < text.size() && text[first] == '0') ++first;
    if (first > digits + 1) text.erase(digits + 1, first - (digits + 1));
    return text;
}

inline int digitCount(double digits, double fallback, double maximum) {
    if (std::isnan(digits)) return static_cast<int>(fallback);
    if (digits < 0.0) return 0;
    if (digits > maximum) return static_cast<int>(maximum);
    return static_cast<int>(std::trunc(digits));
}

inline std::string nonFinite(double value) {
    if (std::isnan(value)) return "NaN";
    return value < 0.0 ? "-Infinity" : "Infinity";
}

// All callers clamp precision to 100 digits (105 for small fixed
// fractions in toPrecision). Even max double in fixed notation fits
// with the sign, 309 integer digits, decimal point and that fraction.
inline std::string decimal(double value, std::chars_format style, int precision) {
    char buf[std::numeric_limits<double>::max_exponent10 + 112];
    const auto result = std::to_chars(buf, buf + sizeof(buf), value, style, precision);
    return std::string(buf, result.ptr);
}

}  // namespace detail

// `(1.2345).toFixed(2)` -> "1.23". JavaScript returns the plain decimal
// spelling for |value| >= 1e21 instead of a fixed expansion.
inline std::string toFixed(double value, double digits = 0.0) {
    if (!std::isfinite(value)) return detail::nonFinite(value);
    const int precision = detail::digitCount(digits, 0.0, 100.0);
    if (std::abs(value) >= 1e21) {
        return detail::decimal(value, std::chars_format::general, 6);
    }
    return detail::decimal(value, std::chars_format::fixed, precision);
}

// `(1234.5).toExponential(2)` -> "1.23e+3". The exponent is normalized to
// JavaScript's spelling (no leading zero in a two-digit exponent).
inline std::string toExponential(double value, double digits = 6.0) {
    if (!std::isfinite(value)) return detail::nonFinite(value);
    const int precision = detail::digitCount(digits, 6.0, 100.0);
    return detail::cleanupExponent(
        detail::decimal(value, std::chars_format::scientific, precision));
}

// `(1234.5).toPrecision(3)` -> "1.23e+3"; `(12.34).toPrecision(3)` -> "12.3".
// Fixed notation is used while the decimal exponent lies in [-6, precision).
inline std::string toPrecision(double value, double precision) {
    if (!std::isfinite(value)) return detail::nonFinite(value);
    const int p = detail::digitCount(precision, 6.0, 100.0);
    if (p == 0) return "0";
    if (value == 0.0) {
        return detail::decimal(value, std::chars_format::fixed, p - 1);
    }
    const int exponent =
        static_cast<int>(std::floor(std::log10(std::abs(value))));
    if (exponent < -6 || exponent >= p) {
        return detail::cleanupExponent(
            detail::decimal(value, std::chars_format::scientific, p - 1));
    }
    return detail::decimal(value, std::chars_format::fixed, p - 1 - exponent);
}

// `(255).toString(16)` -> "ff". Only radixes 2-36 are legal; anything else
// (or a non-integer) is the empty string in JS (RangeError in the source).
// Non-finite values spell NaN/Infinity like toString(10).
inline std::string toString(double value, double radix = 10.0) {
    if (!std::isfinite(value)) return detail::nonFinite(value);
    const int base = static_cast<int>(radix);
    if (radix != static_cast<double>(base) || base < 2 || base > 36) {
        return "";
    }
    if (base == 10) {
        return detail::decimal(value, std::chars_format::general, 6);
    }
    // Non-decimal radix: only integers have a spelling; fractions truncate.
    double intPart;
    const double fraction = std::modf(value, &intPart);
    if (std::abs(fraction) > 0.0) {
        // JS: non-integers in other radixes still spell (with a fraction).
        // For v0.2: truncate toward zero, matching the integer fast path.
    }
    bool negative = intPart < 0.0;
    double v = std::abs(intPart);
    if (v == 0.0) return "0";
    const char* digits = "0123456789abcdefghijklmnopqrstuvwxyz";
    std::string result;
    while (v > 0.0) {
        const int digit = static_cast<int>(std::fmod(v, base));
        result.push_back(digits[digit]);
        v = std::floor(v / base);
    }
    if (negative) result.push_back('-');
    std::reverse(result.begin(), result.end());
    return result;
}

}  // namespace cp3::runtime::numbers
