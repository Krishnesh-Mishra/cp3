// =============================================================================
// cp3/src/core/runtime.cpp - the value/formatting surface of the generated-code ABI
// (see cp3/core/runtime.hpp): `Undefined`, the D9 number formatter, toString, print/
// println, and provenance.
// =============================================================================
#include "cp3/core/runtime.hpp"
#include "cp3/core/value.hpp"
// Dragonbox 1.1.3, BSL-1.0, commit 3053a74ac81099591a12a55341a203d9688fbb92.
#include "cp3/third_party/dragonbox.h"

#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>

namespace cp3 {

AggregateError::AggregateError()
    : AggregateError(nullptr, "All promises were rejected") {}

AggregateError::AggregateError(runtime::Array<std::shared_ptr<Error>> errors,
                               std::string message, std::shared_ptr<Error> cause)
    : Error(std::move(message), std::move(cause), SkipStack{}),
      errors(errors ? std::move(errors) : runtime::makeArray<std::shared_ptr<Error>>()) {
    name = "AggregateError";
    refreshStack();
}

}  // namespace cp3

namespace cp3::runtime {
namespace {

// ECMAScript Number::toString step 10: choose the decimal point / exponent
// position for a value equal to `0.digits * 10^n`, writing into `out` and
// returning the number of chars written. `out` must have room for the widest
// branch for the digits given (see the buffer bound in `numberToString`).
// Branch conditions, segment order, and index math are exactly the former
// string-building version; segment bytes are copied with memcpy/memset
// instead of being appended to a temporary std::string.
std::size_t placeDecimalPoint(char* out, std::string_view digits, int n) {
    const int k = static_cast<int>(digits.size());
    if (k <= n && n <= 21) {
        // Integer with trailing zeros: 18, 100, 1.2345678901234568e20.
        std::memcpy(out, digits.data(), static_cast<std::size_t>(k));
        std::memset(out + k, '0', static_cast<std::size_t>(n - k));
        return static_cast<std::size_t>(n);
    }
    if (0 < n && n <= 21) {
        // Decimal point inside the digits: 1.5, 123.456.
        std::memcpy(out, digits.data(), static_cast<std::size_t>(n));
        out[n] = '.';
        std::memcpy(out + n + 1, digits.data() + n, static_cast<std::size_t>(k - n));
        return static_cast<std::size_t>(k) + 1;
    }
    if (-6 < n && n <= 0) {
        // Leading "0." with padding zeros: 0.5, 0.001.
        out[0] = '0';
        out[1] = '.';
        std::memset(out + 2, '0', static_cast<std::size_t>(-n));
        std::memcpy(out + 2 - n, digits.data(), static_cast<std::size_t>(k));
        return static_cast<std::size_t>(2 - n + k);
    }
    // Exponential form with an explicit sign: 1e+21, 1e-7.
    std::size_t pos = 0;
    out[pos++] = digits[0];
    if (k > 1) {
        out[pos++] = '.';
        std::memcpy(out + pos, digits.data() + 1, static_cast<std::size_t>(k - 1));
        pos += static_cast<std::size_t>(k - 1);
    }
    out[pos++] = 'e';
    const int e = n - 1;
    out[pos++] = (e >= 0 ? '+' : '-');
    // `e` lies in [-324, 308] for double ([-45, 38] for float) in this branch,
    // so the negation cannot overflow; the digits match `std::to_string` of
    // the magnitude (no leading zeros), without its temporary std::string.
    const unsigned int magnitude =
        e >= 0 ? static_cast<unsigned int>(e) : static_cast<unsigned int>(-e);
    char expDigits[12];
    const auto expEnd =
        std::to_chars(expDigits, expDigits + sizeof(expDigits), magnitude).ptr;
    const std::size_t expLen = static_cast<std::size_t>(expEnd - expDigits);
    std::memcpy(out + pos, expDigits, expLen);
    return pos + expLen;
}

// The shortest round-tripping decimal of a finite, positive `value`, formatted
// as ECMAScript would (no sign; written at `out`, length returned). The float
// specialisation keeps the shortest spelling of the `float` value: promoting
// `0.1f` to double first would print its longer double expansion.
template <typename Float>
std::size_t positiveNumberToString(char* out, Float value) {
    const auto decimal = jkj::dragonbox::to_decimal(value, jkj::dragonbox::policy::sign::ignore);
    char digits[20];  // A 64-bit unsigned significand fits in 20 digits.
    const auto end = std::to_chars(digits, digits + sizeof(digits), decimal.significand).ptr;
    const std::string_view text(digits, static_cast<std::size_t>(end - digits));
    return placeDecimalPoint(out, text, static_cast<int>(text.size()) + decimal.exponent);
}

// ECMAScript Number::toString(value, 10) - DECISIONS D9.
template <typename Float>
std::string numberToString(Float value) {
    if (std::isnan(value)) {
        return "NaN";
    }
    if (value == 0.0) {
        return "0";  // +0 and -0 both print "0"
    }
    const bool negative = value < 0.0;
    if (negative) {
        value = -value;
    }
    if (std::isinf(value)) {
        return negative ? "-Infinity" : "Infinity";
    }
    // Single stack assembly, then a single std::string construction.
    // 40 chars bounds every branch even under loose independent maxima:
    // k <= 20 (digits[20] above), n <= 21 outside the exponent branch,
    // -n <= 5 in the leading-zero branch, at most 10 digits for an int
    // exponent, plus at most one sign char.
    char buffer[40];
    std::size_t len = 0;
    if (negative) {
        buffer[len++] = '-';
    }
    len += positiveNumberToString(buffer + len, value);
    return std::string(buffer, len);
}

}  // namespace

std::string toString(double value) { return numberToString(value); }
std::string toString(float value) { return numberToString(value); }
std::string toString(const std::string& value) { return value; }
std::string toString(bool value) { return value ? "true" : "false"; }
std::string toString(std::nullptr_t) { return "null"; }
std::string toString(Undefined) { return "undefined"; }

// `toLocaleString` (see runtime.hpp): the D9 `toString` spelling with en-US
// grouping inserted into its integer part. NaN/Infinity/-0 keep their
// `toString` spellings ("NaN", "Infinity", "0") and exponent forms are
// unchanged — `addThousandsGrouping` is a no-op for all of them.
std::string toLocaleString(double value) {
    return addThousandsGrouping(toString(value));
}
std::string toLocaleString(float value) {
    return addThousandsGrouping(toString(value));
}

double parseInt(const std::string& text) {
    const char* p = text.c_str();
    while (std::isspace(static_cast<unsigned char>(*p)) != 0) ++p;
    bool negative = false;
    if (*p == '+' || *p == '-') {
        negative = *p == '-';
        ++p;
    }
    int base = 10;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        base = 16;
        p += 2;
    }
    double value = 0.0;
    bool any = false;
    for (; *p != '\0'; ++p) {
        int digit = -1;
        if (*p >= '0' && *p <= '9') {
            digit = *p - '0';
        } else if (base == 16 && *p >= 'a' && *p <= 'f') {
            digit = *p - 'a' + 10;
        } else if (base == 16 && *p >= 'A' && *p <= 'F') {
            digit = *p - 'A' + 10;
        }
        if (digit < 0 || digit >= base) break;
        value = value * static_cast<double>(base) + static_cast<double>(digit);
        any = true;
    }
    if (!any) return std::numeric_limits<double>::quiet_NaN();
    return negative ? -value : value;
}

double toNumber(double value) { return value; }
double toNumber(bool value) { return value ? 1.0 : 0.0; }
double toNumber(std::nullptr_t) { return 0.0; }
double toNumber(Undefined) {
    return std::numeric_limits<double>::quiet_NaN();
}
double toNumber(const std::string& value) {
    // ECMAScript Number(string): trims whitespace, then the whole thing must
    // be a numeric literal (or empty -> 0); a partial literal is NaN.
    const char* p = value.c_str();
    while (std::isspace(static_cast<unsigned char>(*p))) ++p;
    const char* end = p + std::strlen(p);
    while (end > p && std::isspace(static_cast<unsigned char>(*(end - 1)))) --end;
    if (p == end) return 0.0;
    const std::string trimmed(p, end);
    if (trimmed == "Infinity" || trimmed == "+Infinity") {
        return std::numeric_limits<double>::infinity();
    }
    if (trimmed == "-Infinity") {
        return -std::numeric_limits<double>::infinity();
    }
    char* stop = nullptr;
    const double result = std::strtod(trimmed.c_str(), &stop);
    if (stop != nullptr && *stop != '\0') {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return result;
}
bool toBoolean(double value) {
    // NaN, 0 and -0 are falsy.
    return value != 0.0 && !std::isnan(value);
}
bool toBoolean(bool value) { return value; }
bool toBoolean(std::nullptr_t) { return false; }
bool toBoolean(Undefined) { return false; }
bool toBoolean(const std::string& value) { return !value.empty(); }
bool isNaN(double value) { return std::isnan(value); }
bool isFiniteNumber(double value) { return std::isfinite(value); }

double parseFloat(const std::string& text) {
    const char* p = text.c_str();
    while (std::isspace(static_cast<unsigned char>(*p)) != 0) ++p;
    const char* start = p;
    if (*p == '+' || *p == '-') ++p;
    bool anyDigit = false;
    while (*p >= '0' && *p <= '9') {
        ++p;
        anyDigit = true;
    }
    if (*p == '.') {
        ++p;
        while (*p >= '0' && *p <= '9') {
            ++p;
            anyDigit = true;
        }
    }
    if (!anyDigit) return std::numeric_limits<double>::quiet_NaN();
    const char* end = p;
    if (*p == 'e' || *p == 'E') {
        const char* q = p + 1;
        if (*q == '+' || *q == '-') ++q;
        bool exponentDigit = false;
        while (*q >= '0' && *q <= '9') {
            ++q;
            exponentDigit = true;
        }
        if (exponentDigit) end = q;
    }
    return std::strtod(std::string(start, end).c_str(), nullptr);
}

// print/println write through C stdio rather than std::cout on purpose: the
// iostream objects are initialized by a static initializer in every TU that
// includes <iostream>, and that machinery (plus the locale facets it builds) is
// pure startup cost for a program that only prints. std::cout with the default
// sync_with_stdio(true) is a stdio_sync_filebuf, so these calls land in exactly
// the same stdout buffer with the same ordering semantics.
void print(const std::string& text) {
    std::fwrite(text.data(), 1, text.size(), stdout);
}

void println(const std::string& text) {
    std::fwrite(text.data(), 1, text.size(), stdout);
    std::fputc('\n', stdout);
}

const char* name() noexcept {
    return "cp3-runtime";
}

std::string version() {
    return "0.3.1";
}

}  // namespace cp3::runtime
