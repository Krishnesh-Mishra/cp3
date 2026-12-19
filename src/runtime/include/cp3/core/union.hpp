// =============================================================================
// cp3/core/union.hpp - primitive cp3 unions at the generated-code ABI.
//
// ADDITIVE to the generated-code ABI (D14): header-only, every entry inline or
// a template. A cp3 union over primitives (`number | string`, and the wider
// `number | string | boolean`) lowers to `std::variant<double, std::string,
// bool>` (canonical member order; only the members present are emitted). A
// general heterogeneous union (classify arm (e): exact native widths, `f32`,
// class handles, ...) lowers to `std::variant<...>` over the exact member
// spellings (lexicographic, `double` last); every helper below is a
// `std::visit` template, so such a variant works wherever the primitive
// variants do. These
// helpers are what `typeof`, `===`/`==` and truthiness of such a value go
// through:
//   * `typeof` reports the held alternative;
//   * `===` requires the held alternative to match (no coercion);
//   * `==` coerces through ToNumber (ECMAScript §7.2.14) - the corpus pins
//     `x == "1"` true while `x === "1"` is false when x holds the number 1;
//   * truthiness follows the held alternative.
//
// ToNumber of a string is the usual simplification of ES §7.1.4.1: the string
// is trimmed, then parsed by strtod with full consumption (so `"1"` is 1,
// `""`/whitespace is 0, `"0x10"` is 16, and anything with trailing junk is
// NaN). The ES-only spellings that differ from strtod (`"Infinity"` only,
// no sign before a hex prefix, no `inf`/`nan` words) are not distinguished;
// no corpus case depends on them.
// =============================================================================
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

#include "cp3/core/value.hpp"

namespace cp3::runtime::unions {

template <class T>
inline constexpr bool numericAlternative =
    std::is_arithmetic_v<T> && !std::is_same_v<T, bool>;

// ToNumber: a double is itself, a boolean is 1/0, a string goes through the
// trimmed strtod parse above.
inline double toNumber(double v) { return v; }
template <class T> requires numericAlternative<T>
inline double toNumber(T v) { return static_cast<double>(v); }
inline double toNumber(bool v) { return v ? 1.0 : 0.0; }

inline double toNumber(const std::string& raw) {
    const char* const whitespace = " \t\n\r\f\v";
    const std::size_t begin = raw.find_first_not_of(whitespace);
    if (begin == std::string::npos) return 0.0;  // empty / whitespace-only
    const std::size_t end = raw.find_last_not_of(whitespace);
    const std::string text = raw.substr(begin, end - begin + 1);
    const char* const first = text.c_str();
    char* last = nullptr;
    const double value = std::strtod(first, &last);
    if (last == first || *last != '\0') {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return value;
}

// `typeof` of a union value: report the held alternative under its exact
// native name (the GLOBAL correction: widths spell themselves, `double` is
// "f64", `float` is "f32", `bool` is "bool", a null slot is "null"). The
// i64/u64 int64_t/size_t aliases share the C++ type `std::int64_t` /
// `std::uint64_t` (`std::ptrdiff_t` is the same type on LP64, `std::size_t`
// likewise), so an `isize`/`usize` alternative held in a variant reads
// "i64"/"u64" here - the C++ type carries no bit of information that could
// distinguish the two spellings (sema guards the `isize`/`usize` names on
// the static side, where they are known).
//
// The fallback for every other alternative keeps the scalar runtime answer
// when one exists (`::cp3::runtime::typeOf`: handles and references are
// "object", `Undefined` is "undefined"); a `std::function` alternative is
// "function", and anything else with no scalar answer is a reference-like
// "object". An enum-class alternative is a `long long` at this layer, so it
// reads "i64" (a string-backed enum is indistinguishable from a
// number-backed one by C++ type alone; codegen's static typeof arm knows
// the backing and answers there).
template <class T>
inline constexpr bool isStdFunction = false;
template <class Sig>
inline constexpr bool isStdFunction<std::function<Sig>> = true;

template <class... Ts>
inline std::string typeOf(const std::variant<Ts...>& v) {
    return std::visit([](const auto& held) -> std::string {
        using Held = std::decay_t<decltype(held)>;
        if constexpr (std::is_same_v<Held, bool>) {
            return "bool";
        } else if constexpr (std::is_same_v<Held, double>) {
            return "f64";
        } else if constexpr (std::is_same_v<Held, float>) {
            return "f32";
#if defined(__SIZEOF_FLOAT128__) || LDBL_MANT_DIG == 113
        } else if constexpr (std::is_same_v<Held, F128>) {
            return "f128";
#endif
        } else if constexpr (std::is_same_v<Held, long double>) {
            return "f64";
        } else if constexpr (std::is_same_v<Held, std::int8_t>) {
            return "i8";
        } else if constexpr (std::is_same_v<Held, std::int16_t>) {
            return "i16";
        } else if constexpr (std::is_same_v<Held, std::int32_t>) {
            return "i32";
        } else if constexpr (std::is_same_v<Held, std::int64_t> ||
                             std::is_same_v<Held, long long>) {
            return "i64";
        } else if constexpr (std::is_same_v<Held, std::uint8_t>) {
            return "u8";
        } else if constexpr (std::is_same_v<Held, std::uint16_t>) {
            return "u16";
        } else if constexpr (std::is_same_v<Held, std::uint32_t>) {
            return "u32";
        } else if constexpr (std::is_same_v<Held, std::uint64_t> ||
                             std::is_same_v<Held, unsigned long long>) {
            return "u64";
        } else if constexpr (std::is_same_v<Held, __int128>) {
            return "i128";
        } else if constexpr (std::is_same_v<Held, unsigned __int128>) {
            return "u128";
        } else if constexpr (std::is_same_v<Held, std::string>) {
            return "string";
        } else if constexpr (std::is_same_v<Held, std::nullptr_t>) {
            return "null";
        } else if constexpr (std::is_same_v<Held, Undefined>) {
            return "undefined";
        } else if constexpr (std::is_enum_v<Held>) {
            return "i64";
        } else if constexpr (isStdFunction<Held>) {
            return "function";
        } else if constexpr (requires { ::cp3::runtime::typeOf(held); }) {
            return ::cp3::runtime::typeOf(held);
        } else {
            // Handles and references (`Ref<T>`, `LocalRef<T>`, `CycleRef<T>`,
            // arrays, collections, class instances) are "object"; a callable
            // box with no scalar answer (`Listener`) is "function".
            if constexpr (requires(const Held& h) { h(); }) {
                return "function";
            } else {
                return "object";
            }
        }
    }, v);
}

// Rendering of one alternative: the generated object-shape renderer visits the
// variant with this and each alternative renders through its own formatter.
inline std::string textOf(double v) { return ::cp3::runtime::toString(v); }
template <class T> requires numericAlternative<T>
inline std::string textOf(T v) { return ::cp3::runtime::toString(v); }
inline std::string textOf(const std::string& v) {
    return ::cp3::runtime::toString(v);
}
inline std::string textOf(bool v) { return ::cp3::runtime::toString(v); }
// A reference-object alternative renders through its pointee.
template <class T>
inline auto textOf(const Ref<T>& v) -> decltype(v->cp3ToText()) {
    return v->cp3ToText();
}

// The wider alternatives of a general heterogeneous union (classify arm (e)):
// a counted/cyclic handle renders through its pointee exactly like `Ref<T>`
// (the generic handle forms below subsume `LocalRef<T>`/`CycleRef<T>` and
// any other `->cp3ToText()` handle; the `Ref<T>` overload above stays the
// more-specialized choice for `std::shared_ptr` alternatives). A null handle
// renders "null" instead of dereferencing. A plain value struct with a
// `cp3ToText()` member renders itself, an enum alternative renders its
// underlying number, the nullish singletons render their literals, and a
// callable alternative renders "fn" (the object-shape renderer's spelling
// for a function field).
template <class T>
    requires requires(const T& v) {
        { v->cp3ToText() } -> std::convertible_to<std::string>;
    }
inline std::string textOf(const T& v) {
    return v ? v->cp3ToText() : std::string("null");
}
template <class T>
    requires requires(const T& v) {
        { v.cp3ToText() } -> std::convertible_to<std::string>;
    }
inline std::string textOf(const T& v) {
    return v.cp3ToText();
}
template <class T>
    requires std::is_enum_v<T>
inline std::string textOf(T v) {
    return std::to_string(static_cast<long long>(v));
}
inline std::string textOf(std::nullptr_t) {
    return ::cp3::runtime::toString(nullptr);
}
inline std::string textOf(Undefined) { return ::cp3::runtime::toString(Undefined{}); }
template <class Sig>
inline std::string textOf(const std::function<Sig>&) {
    return "fn";
}

// JS truthiness of one alternative (the generated `cp3_truthy` cannot be named
// here: it lives in the generated unit's anonymous namespace).
inline bool jsTruthy(double v) { return v != 0.0 && !std::isnan(v); }
inline bool jsTruthy(const std::string& v) { return !v.empty(); }
inline bool jsTruthy(bool v) { return v; }
template <class T> requires numericAlternative<T>
inline bool jsTruthy(T v) {
    if constexpr (std::is_floating_point_v<T>) return v != 0 && !std::isnan(v);
    return v != 0;
}
// The wider alternatives of a general heterogeneous union: the nullish
// singletons are falsy, an enum tests its underlying number, a counted
// handle tests its null state. Every other handle/reference alternative is
// handled by the generic fallback in `truthy` below.
inline bool jsTruthy(std::nullptr_t) { return false; }
inline bool jsTruthy(Undefined) { return false; }
template <class T>
    requires std::is_enum_v<T>
inline bool jsTruthy(T v) {
    return static_cast<long long>(v) != 0;
}
template <class T>
inline bool jsTruthy(const LocalRef<T>& v) {
    return static_cast<bool>(v);
}

template <class... Ts>
inline bool truthy(const std::variant<Ts...>& v) {
    return std::visit(
        [](const auto& held) -> bool {
            using Held = std::decay_t<decltype(held)>;
            if constexpr (requires { jsTruthy(held); }) {
                return jsTruthy(held);
            } else if constexpr (requires(const Held& h) {
                                     static_cast<bool>(h);
                                 }) {
                // `Ref<T>`, `CycleRef<T>`, `OptionalHandle<H>`, an engaged
                // `std::function`, ...: a null/empty handle is falsy.
                return static_cast<bool>(held);
            } else if constexpr (requires(const Held& h) {
                                     { h->cp3Truthy() } -> std::convertible_to<bool>;
                                 }) {
                return held->cp3Truthy();
            } else if constexpr (requires(const Held& h) {
                                     { h.cp3Truthy() } -> std::convertible_to<bool>;
                                 }) {
                return held.cp3Truthy();
            } else {
                // A plain object/value alternative with no truthiness hook
                // is truthy (JS objects always are).
                return true;
            }
        },
        v);
}

// The supported native numeric union carries its exact width, while both
// alternatives participate in equality as numbers.
template <class Integer, class Float>
inline bool integerEqualsFloat(Integer integer, Float floating) {
    const Float upper = std::ldexp(Float{1}, std::numeric_limits<Integer>::digits);
    const Float lower = std::is_signed_v<Integer> ? -upper : Float{0};
    return floating >= lower && floating < upper && std::trunc(floating) == floating &&
           integer == static_cast<Integer>(floating);
}

template <class A, class B>
inline bool numericEqual(A a, B b) {
    if constexpr (std::is_integral_v<A> && std::is_integral_v<B>) return std::cmp_equal(a, b);
    else if constexpr (std::is_integral_v<A>) return integerEqualsFloat(a, b);
    else if constexpr (std::is_integral_v<B>) return integerEqualsFloat(b, a);
    else return a == b;
}

// ToNumber for the loose-equality fallback, extended over the wider
// alternatives of a general heterogeneous union: the scalar cases are
// exactly `toNumber` above (identical behavior for the existing primitive
// variant shapes); an enum coerces through its underlying number, `null`
// coerces to 0 and `undefined` to NaN (ECMAScript), and every other
// alternative (a handle, a reference, a callable) has no numeric coercion
// here and coerces to NaN - NaN equals nothing, so the loose comparison is
// simply false, matching the fixed-type path's type-mismatch answer.
template <class T>
inline double unionToNumber(const T& v) {
    using Held = std::decay_t<T>;
    if constexpr (std::is_same_v<Held, double> || numericAlternative<Held> ||
                  std::is_same_v<Held, bool> ||
                  std::is_same_v<Held, std::string>) {
        return toNumber(v);
    } else if constexpr (std::is_enum_v<Held>) {
        return static_cast<double>(static_cast<long long>(v));
    } else if constexpr (std::is_same_v<Held, std::nullptr_t>) {
        return 0.0;
    } else {
        return std::numeric_limits<double>::quiet_NaN();
    }
}

// `===`: the alternatives must match; comparing a double against a string is
// false even when the string spells the same numeral.
template <class... Ts, class T>
inline bool strictEq(const std::variant<Ts...>& v, const T& other) {
    return std::visit(
        [&other](const auto& held) -> bool {
            using Held = std::decay_t<decltype(held)>;
            if constexpr (numericAlternative<Held> && numericAlternative<std::decay_t<T>>) {
                return numericEqual(held, other);
            } else if constexpr (std::is_same_v<Held, std::decay_t<T>>) {
                return held == other;
            } else {
                return false;
            }
        },
        v);
}

// `==`: same alternative compares directly, otherwise both sides are coerced
// with ToNumber (NaN never equals anything, so a non-numeric string is false
// against any number).
template <class... Ts, class T>
inline bool looseEq(const std::variant<Ts...>& v, const T& other) {
    return std::visit(
        [&other](const auto& held) -> bool {
            using Held = std::decay_t<decltype(held)>;
            if constexpr (numericAlternative<Held> && numericAlternative<std::decay_t<T>>) {
                return numericEqual(held, other);
            } else if constexpr (std::is_same_v<Held, std::decay_t<T>>) {
                return held == other;
            } else {
                return unionToNumber(held) == unionToNumber(other);
            }
        },
        v);
}

// `==` / `===` between two unions whose alternative sets differ (`number |
// string` against `number | boolean`): the two held alternatives decide the
// answer, exactly as the one-sided helpers above do.
//
// A strict comparison (`===`) needs the same alternative on both sides; a
// loose one (`==`) coerces the two held values with ToNumber when they are
// not the same alternative (ECMAScript abstract equality).
template <class... Ts, class... Us>
inline bool variantEq(const std::variant<Ts...>& a, const std::variant<Us...>& b,
                       bool strict) {
    return std::visit(
        [&b, strict](const auto& x) -> bool {
            return std::visit(
                [&x, strict](const auto& y) -> bool {
                    using X = std::decay_t<decltype(x)>;
                    using Y = std::decay_t<decltype(y)>;
                    if constexpr (numericAlternative<X> && numericAlternative<Y>) {
                        return numericEqual(x, y);
                    } else if constexpr (std::is_same_v<X, Y>) {
                        return x == y;
                    } else if (strict) {
                        return false;
                    } else {
                        return unionToNumber(x) == unionToNumber(y);
                    }
                },
                b);
        },
        a);
}

}  // namespace cp3::runtime::unions
