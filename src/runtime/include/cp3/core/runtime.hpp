// =============================================================================
// cp3/core/runtime.hpp - the generated-code runtime ABI.
//
// FROZEN INTERFACE (Beta One, frozen by the contracts pass - DECISIONS D14).
//
// This is the surface that *emitted C++* calls into; codegen and the runtime
// owner both obey it. Keeping it small and stable is the point: generated code
// includes this header and links `cp3_runtime`.
//
// Value representations used by M1 codegen (must match cp3/types.hpp):
//   * cp3 `number`    -> `double`
//   * cp3 `string`    -> `std::string`
//   * cp3 `boolean`   -> `bool`
//   * cp3 `null`      -> `std::nullptr_t`   (the value `nullptr`)
//   * cp3 `undefined` -> `cp3::runtime::Undefined` (the singleton `undefined`)
//
// `console.log`/`print` back onto toString + println (DECISIONS D11: standard
// C++ only; no fmt in M1). Number formatting is DECISIONS D9 (ECMAScript
// Number::toString) and is exact - tests compare stdout byte-for-byte.
// =============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <cerrno>
#include <cfloat>
#include <cstddef>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>
#include <initializer_list>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace cp3::runtime {

// Ordinary class handles carry the stamp on the object. CycleRef has a
// more specific overload in cycle.hpp for stamps in the control block.
template <class Handle>
std::uint32_t classTypeId(const Handle& ref) {
    return ref->cp3_type_id;
}

template <class E>
class ArrayElements;

// Arrays are reference types. Copying a handle aliases the elements.
template <class E>
using Array = std::shared_ptr<ArrayElements<E>>;

}

namespace cp3 {

// The cp3 Error hierarchy. Every thrown value is one of these classes (or a
// user subclass), so a `catch (e)` binding has one static representation:
// `Ref<Error>`. The fields are plain data, not runtime metadata: `name` and
// `message` are ordinary strings, `cause` is an ordinary reference handle, and
// `stack` is captured when the error is constructed.
class Error : public std::exception {
public:
    std::string message;
    std::string name = "Error";
    std::string stack;
    std::shared_ptr<Error> cause;

    Error() { refreshStack(); }
    explicit Error(std::string message,
                   std::shared_ptr<Error> cause = nullptr)
        : message(std::move(message)), cause(std::move(cause)) {
        refreshStack();
    }

    const char* what() const noexcept override { return message.c_str(); }

    virtual std::string toString() const {
        if (message.empty()) return name;
        return name + ": " + message;
    }

    // `Error.captureStackTrace(error, fn?)`: refreshes `stack` from the
    // current representation. cp3 captures no true JS stack in v0.2: the
    // first line is the error's `name: message`, followed by a single
    // `at <fn>` frame when a function name is given (V8's API shapes the
    // `stack` format, not the frames). The handle is shared, so a copy
    // still mutates the caller's error.
    static void captureStackTrace(std::shared_ptr<Error> target,
                                  const std::string& fnName = "") {
        if (!target) return;
        std::string text = target->toString();
        if (!fnName.empty()) text += "\n    at " + fnName;
        target->stack = text;
    }

protected:
    // Builtin subclasses set `name` and refresh the stack exactly once at the
    // end of their own construction; this tag keeps the base constructor from
    // building (and discarding) a stack under the base `name` first (v0.4 lazy
    // stack work: one build per error instead of two). The public `stack`
    // field is still filled eagerly before any user code can read it, so
    // `.stack` bytes are unchanged; capturing on first *read* would need the
    // field itself to become lazy, which generated field reads (`e->stack`)
    // cannot observe through an accessor.
    struct SkipStack {};
    Error(SkipStack) {}
    Error(std::string messageIn, std::shared_ptr<Error> causeIn, SkipStack)
        : message(std::move(messageIn)), cause(std::move(causeIn)) {}

    void refreshStack() {
        stack = toString();
    }
};

// The standard subclasses. Their only behavior is the default `name` and, for
// AggregateError, the contained error list.
class TypeError : public Error {
public:
    TypeError() : Error(SkipStack{}) { name = "TypeError"; refreshStack(); }
    explicit TypeError(std::string message,
                       std::shared_ptr<Error> cause = nullptr)
        : Error(std::move(message), std::move(cause), SkipStack{}) {
        name = "TypeError";
        refreshStack();
    }
};

class RangeError : public Error {
public:
    RangeError() : Error(SkipStack{}) { name = "RangeError"; refreshStack(); }
    explicit RangeError(std::string message,
                        std::shared_ptr<Error> cause = nullptr)
        : Error(std::move(message), std::move(cause), SkipStack{}) {
        name = "RangeError";
        refreshStack();
    }
};

class SyntaxError : public Error {
public:
    SyntaxError() : Error(SkipStack{}) { name = "SyntaxError"; refreshStack(); }
    explicit SyntaxError(std::string message,
                         std::shared_ptr<Error> cause = nullptr)
        : Error(std::move(message), std::move(cause), SkipStack{}) {
        name = "SyntaxError";
        refreshStack();
    }
};

class ReferenceError : public Error {
public:
    ReferenceError() : Error(SkipStack{}) { name = "ReferenceError"; refreshStack(); }
    explicit ReferenceError(std::string message,
                            std::shared_ptr<Error> cause = nullptr)
        : Error(std::move(message), std::move(cause), SkipStack{}) {
        name = "ReferenceError";
        refreshStack();
    }
};

class EvalError : public Error {
public:
    EvalError() : Error(SkipStack{}) { name = "EvalError"; refreshStack(); }
    explicit EvalError(std::string message,
                       std::shared_ptr<Error> cause = nullptr)
        : Error(std::move(message), std::move(cause), SkipStack{}) {
        name = "EvalError";
        refreshStack();
    }
};

class URIError : public Error {
public:
    URIError() : Error(SkipStack{}) { name = "URIError"; refreshStack(); }
    explicit URIError(std::string message,
                      std::shared_ptr<Error> cause = nullptr)
        : Error(std::move(message), std::move(cause), SkipStack{}) {
        name = "URIError";
        refreshStack();
    }
};

class AggregateError : public Error {
public:
    // cp3 arrays are reference values (`Array<Error>`), so the list is shared
    // just like any other cp3 array; codegen's field read yields this handle.
    runtime::Array<std::shared_ptr<Error>> errors;

    AggregateError();
    AggregateError(runtime::Array<std::shared_ptr<Error>> errors,
                   std::string message = {},
                   std::shared_ptr<Error> cause = nullptr);
};

}  // namespace cp3

namespace cp3::runtime {

// The runtime representation of cp3 `undefined` (distinct from `null`, which is
// `std::nullptr_t`). An empty value type with a single shared instance.
struct Undefined {
    friend constexpr bool operator==(Undefined, Undefined) noexcept { return true; }
    friend constexpr bool operator!=(Undefined, Undefined) noexcept { return false; }
};

// The one cp3 `undefined` value. Generated code refers to this.
inline constexpr Undefined undefined{};

// --- formatting (the toString family used by console.log/print) --------------
//
// `toString(double)` implements DECISIONS D9: ECMAScript Number::toString -
// integers print with no decimal point, `-0` prints `"0"`,
// Infinity/-Infinity/NaN print as those words, and finite values use the
// shortest round-tripping decimal.
std::string toString(double value);
std::string toString(float value);  // f32: shortest spelling for the float value
std::string toString(const std::string& value);
std::string toString(bool value);
std::string toString(std::nullptr_t);   // -> "null"
std::string toString(Undefined);        // -> "undefined"

#if defined(__SIZEOF_FLOAT128__) || LDBL_MANT_DIG == 113
#if defined(__SIZEOF_FLOAT128__)
using F128 = __float128;
extern "C" int quadmath_snprintf(char*, std::size_t, const char*, ...);
extern "C" F128 strtoflt128(const char*, char**);
#else
using F128 = long double;
#endif

inline std::string toString(F128 value) {
    if (value == 0) return "0";
    if (value != value) return "NaN";
    char text[128];
#if defined(__SIZEOF_FLOAT128__)
    const int length = quadmath_snprintf(text, sizeof(text), "%.36Qg", value);
#else
    const int length = std::snprintf(text, sizeof(text), "%.36Lg", value);
#endif
    if (length < 0 || length >= static_cast<int>(sizeof(text))) throw RangeError("cannot format f128");
    const std::string result(text, static_cast<std::size_t>(length));
    if (result == "inf") return "Infinity";
    if (result == "-inf") return "-Infinity";
    return result;
}

inline F128 parseF128(const std::string& text) {
    char* end = nullptr;
    errno = 0;
#if defined(__SIZEOF_FLOAT128__)
    const F128 value = strtoflt128(text.c_str(), &end);
#else
    const F128 value = std::strtold(text.c_str(), &end);
#endif
    if (end == text.c_str()) throw SyntaxError("invalid f128 value");
    while (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r' || *end == '\f' || *end == '\v') ++end;
    if (end != text.c_str() + text.size()) throw SyntaxError("invalid f128 value");
    if (errno == ERANGE || !__builtin_isfinite(value)) throw RangeError("value is out of range for f128");
    return value;
}

template <class Target>
Target narrowF128(F128 value) {
    if constexpr (std::numeric_limits<Target>::is_integer) {
        constexpr int digits = std::numeric_limits<Target>::digits;
        const F128 limit = static_cast<F128>(std::ldexp(1.0, digits));
        const F128 minimum = std::numeric_limits<Target>::is_signed ? -limit : 0;
        if (!(value >= minimum && value < limit)) throw RangeError("f128 value is out of range for integer");
        const auto converted = static_cast<Target>(value);
        if (static_cast<F128>(converted) != value) throw RangeError("f128 value is not an exact integer");
        return converted;
    } else {
        const auto converted = static_cast<Target>(value);
        if (__builtin_isfinite(value) && !std::isfinite(converted)) throw RangeError("f128 value is out of range");
        return converted;
    }
}

template <class Source>
F128 widenF128(Source value) {
    const auto converted = static_cast<F128>(value);
    if constexpr (std::numeric_limits<Source>::is_integer && !std::is_same_v<Source, bool>) {
        if (narrowF128<Source>(converted) != value) throw RangeError("integer is not exactly representable as f128");
    }
    return converted;
}
#endif

// Integer formatting for the native numeric types: going through `double`
// would lose precision above 2^53, so `parseTo(i64Value, string)` formats the
// integer directly. The non-template overloads above stay preferred for
// `bool` and the nullish singletons.
template <typename T, std::enable_if_t<std::is_integral<T>::value, int> = 0>
std::string toString(T value) {
    // Stack buffer + `std::to_chars` instead of `std::to_string` (which is
    // specified as an `sprintf` conversion: format parsing and the C locale
    // lock on every call). `to_chars` is locale-independent and lock-free.
    // The value is widened to a 64-bit carrier first, preserving the exact
    // digits `std::to_string` produced through its argument promotion: small
    // types (including `char`, which prints its numeric value, and `bool`
    // in explicit template instantiation) keep their promoted value, and
    // 64-bit types keep every digit (never a `double` round-trip).
    using Promoted = std::conditional_t<std::is_signed<T>::value, long long,
                                        unsigned long long>;
    char buffer[32];  // 20 digits + sign is the widest 64-bit spelling.
    const auto end = std::to_chars(buffer, buffer + sizeof(buffer),
                                   static_cast<Promoted>(value))
                         .ptr;
    return std::string(buffer, static_cast<std::size_t>(end - buffer));
}

// 128-bit integers have no `std::to_string` overload: format the exact decimal
// digits by hand (v0.3.0 §3.6 - i128/u128 keep their exact value, never a
// `double` round-trip).
inline std::string toString(__int128 value) {
    const bool negative = value < 0;
    // `-(value + 1) + 1` avoids overflowing the most negative value.
    unsigned __int128 magnitude = negative
        ? static_cast<unsigned __int128>(-(value + 1)) + 1u
        : static_cast<unsigned __int128>(value);
    char buffer[48];
    int pos = static_cast<int>(sizeof(buffer));
    if (magnitude == 0) buffer[--pos] = '0';
    while (magnitude > 0) {
        buffer[--pos] = static_cast<char>('0' + static_cast<int>(magnitude % 10));
        magnitude /= 10;
    }
    if (negative) buffer[--pos] = '-';
    return std::string(buffer + pos, sizeof(buffer) - static_cast<std::size_t>(pos));
}

inline std::string toString(unsigned __int128 value) {
    char buffer[40];
    int pos = static_cast<int>(sizeof(buffer));
    if (value == 0) buffer[--pos] = '0';
    while (value > 0) {
        buffer[--pos] = static_cast<char>('0' + static_cast<int>(value % 10));
        value /= 10;
    }
    return std::string(buffer + pos, sizeof(buffer) - static_cast<std::size_t>(pos));
}

// --- locale grouping (Number/Native `toLocaleString`) ------------------------
//
// CP3 has no i18n locale data, so `toLocaleString` is en-US-style thousands
// grouping only: a comma every three digits in the integer part (1234567 ->
// "1,234,567"). The spelling being grouped is the exact `toString` output
// above (D9 for `number`/`f32`, exact decimal for native integers), so the
// fractional part is preserved untouched and exponent forms are unchanged
// (their integer part is a single digit, so grouping would be a no-op
// anyway). `NaN`/`Infinity`/`-Infinity` carry no digit run and pass through
// unchanged, as does `0` (including `-0`, which spells "0"). The JS
// `locale`/`options` arguments are accepted by sema typing and dropped by
// codegen: this surface takes the receiver only. There is deliberately no
// `bool` overload — grouping is numeric-only (the codegen hook accepts
// `Number`/`Native` receivers only).
inline std::string addThousandsGrouping(const std::string& plain) {
    if (plain.find_first_of("eE") != std::string::npos) return plain;
    std::size_t start = 0;
    if (!plain.empty() && (plain[0] == '-' || plain[0] == '+')) start = 1;
    const std::size_t dot = plain.find('.', start);
    const std::size_t intEnd = dot == std::string::npos ? plain.size() : dot;
    if (intEnd <= start) return plain;
    for (std::size_t i = start; i < intEnd; ++i) {
        if (plain[i] < '0' || plain[i] > '9') return plain;  // NaN/Infinity
    }
    const std::size_t digits = intEnd - start;
    if (digits <= 3) return plain;
    std::string out;
    out.reserve(plain.size() + digits / 3);
    out.append(plain, 0, start);
    for (std::size_t i = start; i < intEnd; ++i) {
        if (i > start && (digits - (i - start)) % 3 == 0) out.push_back(',');
        out.push_back(plain[i]);
    }
    out.append(plain, intEnd, std::string::npos);
    return out;
}

std::string toLocaleString(double value);
std::string toLocaleString(float value);  // f32: shortest spelling, grouped
#if defined(__SIZEOF_FLOAT128__) || LDBL_MANT_DIG == 113
inline std::string toLocaleString(F128 value) { return addThousandsGrouping(toString(value)); }
#endif

// Native integers group their exact decimal spelling (never through
// `double`, so u64/i64 above 2^53 keep every digit). The template mirrors
// `toString(T)` above, minus `bool`.
template <typename T,
          std::enable_if_t<std::is_integral<T>::value &&
                               !std::is_same<T, bool>::value,
                           int> = 0>
std::string toLocaleString(T value) {
    return addThousandsGrouping(toString(value));
}

inline std::string toLocaleString(__int128 value) {
    return addThousandsGrouping(toString(value));
}

inline std::string toLocaleString(unsigned __int128 value) {
    return addThousandsGrouping(toString(value));
}

// --- native scalar string form -------------------------------------------------
//
// `v.toString()` on a native scalar (codegen src/emit/std/common.cpp): every
// supported width formats through the exact overloads above, never through
// `double`, so u64/i64 above 2^53 keep their exact digits. `char` prints its
// numeric value (the integer promotion in `toString(T)` above), not a glyph,
// which matches printing a native integer of any other width.
namespace scalar {

// One `String.fromCharCode` byte: JS truncates the code and reduces it modulo
// 256; a non-finite code contributes a zero byte. A negative code reduces to
// its low byte (`-1` -> 255), exactly as the double overload below does with
// `fmod` + the sign correction. Native integer codes never pass through
// `double`: `static_cast<unsigned char>` is itself the modulo-256 reduction,
// so 256 -> 0, 257 -> 1 and -1 -> 255 without any precision loss at u64.
inline unsigned char byteOf(double code) {
    double byte = 0.0;
    if (std::isfinite(code)) {
        byte = std::fmod(std::trunc(code), 256.0);
        if (byte < 0.0) byte += 256.0;
    }
    return static_cast<unsigned char>(byte);
}

template <typename T,
          std::enable_if_t<std::is_integral<T>::value &&
                               !std::is_same<T, bool>::value,
                           int> = 0>
inline unsigned char byteOf(T value) {
    // The unsigned-char conversion is modulo 256 by definition, so signed
    // negatives reduce to their low byte (-1 -> 255) at every width.
    return static_cast<unsigned char>(value);
}

// The `String.fromCharCode(...)` byte surface for argument lists that carry
// native integers (plain `number` arguments keep the std string path): each
// code was already reduced by `byteOf`, so this is a straight byte copy.
inline std::string fromCharCodeBytes(
    std::initializer_list<unsigned char> bytes) {
    std::string out;
    out.reserve(bytes.size());
    for (unsigned char byte : bytes) out.push_back(static_cast<char>(byte));
    return out;
}

}  // namespace scalar

// --- coercion: Number(x) / Boolean(x) / isNaN / isFinite --------------------
// ECMAScript conversion semantics for the global constructors (STDLIB docs §03):
//   Number(undefined) -> NaN, Number(null) -> 0, Number(true) -> 1,
//   Number("42") -> 42, Number("  ") -> 0, Number("abc") -> NaN.
//   Boolean("") -> false, Boolean(0) -> false, Boolean(NaN) -> false,
//   Boolean(null/undefined) -> false, everything else -> true.
double toNumber(double value);
double toNumber(const std::string& value);
double toNumber(bool value);
double toNumber(std::nullptr_t);
double toNumber(Undefined);
bool toBoolean(double value);
bool toBoolean(const std::string& value);
bool toBoolean(bool value);
bool toBoolean(std::nullptr_t);
bool toBoolean(Undefined);
bool isNaN(double value);
bool isFiniteNumber(double value);

// --- native interop (spec 19) ------------------------------------------------
//
// A native function that returns a `const char*` yields a cp3 `string`. A null
// pointer is the empty string: the C++ contract of `std::string(nullptr)` is
// undefined behavior, and a native library that reports "no result" must not
// take the program down.
inline std::string nativeString(const char* text) {
    return text == nullptr ? std::string() : std::string(text);
}

inline std::size_t nativeStringLength(const char* text) {
    return text == nullptr ? 0 : std::strlen(text);
}

template <class Signature, class Pointer>
Signature wrapNativeFunction(Pointer pointer);

template <class Pointer, class Signature>
Pointer unwrapNativeFunction(const Signature& function);

template <class Expected, class Actual>
Expected nativeCallbackValue(Actual value) {
    if constexpr (std::is_function_v<std::remove_pointer_t<Actual>>) {
        return wrapNativeFunction<Expected>(value);
    } else if constexpr (std::is_same_v<Expected, std::string> && std::is_convertible_v<Actual, const char*>) {
        return nativeString(value);
    } else {
        return static_cast<Expected>(value);
    }
}

template <class... Expected, class Callback>
auto adaptNativeCallback(Callback callback) {
    return [callback = std::move(callback)](auto... values) mutable -> decltype(auto) {
        return callback(nativeCallbackValue<Expected>(values)...);
    };
}

template <class Native, class Value>
decltype(auto) nativeFunctionArgument(Value& value) {
    if constexpr (std::is_function_v<std::remove_pointer_t<Native>>) {
        return unwrapNativeFunction<Native>(value);
    } else if constexpr (std::is_same_v<std::remove_cvref_t<Value>, std::string> &&
                  std::is_same_v<Native, const char*>) {
        return value.c_str();
    } else if constexpr (std::is_pointer_v<Native> && requires { value.data(); }) {
        return static_cast<Native>(value.data());
    } else {
        return static_cast<Native>(value);
    }
}

template <class Signature, class Pointer>
struct NativeFunctionTarget;

template <class R, class... Args, class NativeResult, class... NativeArgs>
struct NativeFunctionTarget<std::function<R(Args...)>, NativeResult (*)(NativeArgs...)> {
    using Pointer = NativeResult (*)(NativeArgs...);
    Pointer pointer;

    R operator()(Args... args) const {
        if (pointer == nullptr) throw TypeError("cannot call a null native function pointer");
        if constexpr (std::is_void_v<R>) {
            pointer(nativeFunctionArgument<NativeArgs>(args)...);
        } else {
            return nativeCallbackValue<R>(pointer(nativeFunctionArgument<NativeArgs>(args)...));
        }
    }
};

template <class Signature>
struct NativeFunctionAdapter;

template <class R, class... Args>
struct NativeFunctionAdapter<std::function<R(Args...)>> {
    template <class Pointer>
    static std::function<R(Args...)> wrap(Pointer pointer) {
        if (pointer == nullptr) return {};
        return NativeFunctionTarget<std::function<R(Args...)>, Pointer>{pointer};
    }
};

template <class Pointer, class Signature>
Pointer unwrapNativeFunction(const Signature& function) {
    if (!function) return nullptr;
    const auto* target = function.template target<NativeFunctionTarget<Signature, Pointer>>();
    if (!target) throw TypeError("native function pointer has a different C ABI signature");
    return target->pointer;
}

template <class Signature, class Pointer>
Signature wrapNativeFunction(Pointer pointer) {
    return NativeFunctionAdapter<Signature>::wrap(pointer);
}

template <class Length>
Length nativeLength(std::size_t length) {
    if constexpr (std::numeric_limits<Length>::digits < std::numeric_limits<std::size_t>::digits) {
        if (length > static_cast<std::size_t>((std::numeric_limits<Length>::max)())) {
            throw RangeError("native array length does not fit its C parameter");
        }
    }
    return static_cast<Length>(length);
}

// Borrow the storage of an immutable, call-scoped scalar when its machine
// type agrees with a read-only C parameter. Other cases keep the independent
// native input slot, so writing through a C pointer cannot change a CP3 scalar.
template <class Pointer, class Source>
class NativeConstScalarInput {
    using Native = std::remove_cv_t<std::remove_pointer_t<Pointer>>;
    static constexpr bool borrows = std::is_const_v<std::remove_pointer_t<Pointer>> &&
                                    std::is_same_v<Native, std::remove_cv_t<Source>>;
public:
    explicit NativeConstScalarInput(const Source& source) {
        if constexpr (borrows) {
            pointer_ = std::addressof(source);
        } else {
            converted_ = static_cast<Native>(source);
            pointer_ = std::addressof(converted_);
        }
    }
    NativeConstScalarInput(const NativeConstScalarInput&) = delete;
    NativeConstScalarInput& operator=(const NativeConstScalarInput&) = delete;
    Pointer data() const noexcept { return pointer_; }
private:
    Native converted_{};
    Pointer pointer_ = nullptr;
};

inline void nativeRequireArraySize(std::size_t actual, std::size_t minimum) {
    if (actual < minimum) throw RangeError("native array is shorter than its declared minimum length");
}

// Borrowed storage remains owned by the SDK. A bounded view adds a checked
// length without copying or extending the native allocation's lifetime.
template <class Native, class Element, bool Bounded>
class NativePointer {
public:
    NativePointer() = default;
    explicit NativePointer(Native* data) : data_(data) {}
    template <class Count>
    NativePointer(Native* data, Count count) : data_(data), length_(checkedSize(count)) {
        if (data_ == nullptr && length_ != 0) throw RangeError("null native pointer with nonzero length");
    }

    template <class Count>
    auto asArray(Count count) const {
        const auto size = checkedSize(count);
        if constexpr (Bounded) {
            if (size > length_) throw RangeError("native array view exceeds its known length");
        }
        return NativePointer<Native, Element, true>(data_, size).keepAlive(owner_);
    }

    template <class Index>
    NativePointer offset(Index index) const {
        const auto count = checkedSize(index);
        if (data_ == nullptr && count != 0) throw RangeError("cannot offset a null native pointer");
        if constexpr (Bounded) {
            if (count > length_) throw RangeError("native pointer offset is out of bounds");
            return NativePointer(count == 0 ? data_ : data_ + count, length_ - count).keepAlive(owner_);
        } else {
            return NativePointer(count == 0 ? data_ : data_ + count).keepAlive(owner_);
        }
    }

    NativePointer keepAlive(std::shared_ptr<const void> owner) && {
        owner_ = std::move(owner);
        return std::move(*this);
    }

    bool isNull() const { return data_ == nullptr; }
    Native* data() const { return data_; }
    std::size_t size() const requires Bounded { return length_; }

    template <class Index>
    Element read(Index index) const {
        return nativeCallbackValue<Element>(at(index));
    }

    template <class Index>
    Element write(Index index, Element value) const requires (!std::is_const_v<Native>) {
        if constexpr (requires { value.data(); }) at(index) = static_cast<Native>(value.data());
        else at(index) = static_cast<Native>(value);
        return value;
    }

    template <class Target, class TargetElement>
    auto cast() const {
        using Qualified = std::conditional_t<std::is_const_v<Native>, const Target, Target>;
        auto* pointer = reinterpret_cast<Qualified*>(data_);
        if (pointer && reinterpret_cast<std::uintptr_t>(pointer) % alignof(Target) != 0) {
            throw RangeError("native pointer cast is misaligned");
        }
        return NativePointer<Qualified, TargetElement, false>(pointer).keepAlive(owner_);
    }

private:
    template <class Count>
    static std::size_t checkedSize(Count count) {
        if constexpr (std::numeric_limits<Count>::is_integer) {
            if (static_cast<unsigned __int128>(count) <= (std::numeric_limits<std::size_t>::max)()) {
                return static_cast<std::size_t>(count);
            }
        } else if (count >= 0 && count < std::ldexp(1.0, std::numeric_limits<std::size_t>::digits) &&
                   std::trunc(count) == count) {
            return static_cast<std::size_t>(count);
        }
        throw RangeError("native pointer index or length is out of range");
    }

    template <class Index>
    Native& at(Index index) const {
        const auto offset = checkedSize(index);
        if (data_ == nullptr) throw RangeError("cannot index a null native pointer");
        if constexpr (Bounded) {
            if (offset >= length_) throw RangeError("native array index is out of bounds");
        }
        return data_[offset];
    }

    Native* data_ = nullptr;
    std::size_t length_ = 0;
    std::shared_ptr<const void> owner_;
};

template <class Native, class Element, class Opaque>
auto castOpaqueNativePointer(Opaque* address) {
    using Qualified = std::conditional_t<std::is_const_v<Opaque>, const Native, Native>;
    auto* pointer = reinterpret_cast<Qualified*>(address);
    if (pointer && reinterpret_cast<std::uintptr_t>(pointer) % alignof(Native) != 0) {
        throw RangeError("native pointer cast is misaligned");
    }
    return NativePointer<Qualified, Element, false>(pointer);
}

template <class T>
T* requireNativeRecord(T* pointer) {
    if (pointer == nullptr) throw TypeError("cannot access a null native record");
    return pointer;
}

template <class Native, std::size_t Size, class E>
void initNativeArray(Native (&target)[Size], const Array<E>& source) {
    if (source->size() != Size) throw RangeError("native array field initializer has the wrong length");
    for (std::size_t i = 0; i < Size; ++i) target[i] = static_cast<Native>((*source)[i]);
}

// Temporary C arguments must survive later argument evaluation and reentrant
// calls. Reserve a bounded amount of stack space for common short lists.
template <class T, std::size_t Inline>
class NativeCallStorage {
public:
    explicit NativeCallStorage(std::size_t size)
        : overflow_(size > Inline ? new T[size] : nullptr) {}
    T* data() noexcept { return overflow_ ? overflow_.get() : local_.data(); }
private:
    std::array<T, Inline> local_;
    std::unique_ptr<T[]> overflow_;
};

template <class T, bool Writable = false>
class NativeHandleTable {
public:
    template <class E>
    explicit NativeHandleTable(const Array<E>& source, std::size_t minimum)
        : slots_(source->size()), count_(source->size()) {
        nativeRequireArraySize(source->size(), minimum);
        if (count_) std::copy(source->begin(), source->end(), slots_.data());
        if constexpr (Writable) source_ = source;
    }
    ~NativeHandleTable() {
        if constexpr (Writable) std::copy_n(slots_.data(), (std::min)(count_, source_->size()), source_->begin());
    }
    T* data() noexcept { return count_ ? slots_.data() : nullptr; }
private:
    NativeCallStorage<T, 16> slots_;
    std::size_t count_;
    Array<T> source_;
};

// Keep the owners of bounded and unbounded views alive even if the caller
// replaces an element while evaluating another argument. Never dereference
// the pointees here: a table may contain device addresses.
template <class View>
class NativePointerTable {
    using Pointer = decltype(std::declval<View>().data());
public:
    NativePointerTable(const Array<View>& source, std::size_t minimum)
        : views_(source->size()), slots_(source->size()), count_(source->size()) {
        nativeRequireArraySize(count_, minimum);
        for (std::size_t i = 0; i < count_; ++i) {
            views_.data()[i] = (*source)[i];
            slots_.data()[i] = views_.data()[i].data();
        }
    }
    Pointer const* data() noexcept { return count_ ? slots_.data() : nullptr; }
private:
    NativeCallStorage<View, 8> views_;
    NativeCallStorage<Pointer, 8> slots_;
    std::size_t count_;
};

// Store one snapshot of the text in contiguous storage. A pointer into
// the source array could dangle if another argument changes that array.
template <class Strings>
class NativeStringTable {
    static std::size_t byteCount(const Strings& strings, std::size_t minimum) {
        nativeRequireArraySize(strings.size(), minimum);
        std::size_t bytes = 0;
        for (const auto& s : strings) {
            if (s.size() >= (std::numeric_limits<std::size_t>::max)() - bytes)
                throw RangeError("native string list is too large");
            bytes += s.size() + 1;
        }
        return bytes;
    }
public:
    NativeStringTable(const Strings& strings, std::size_t minimum)
        : bytes_(byteCount(strings, minimum)), slots_(strings.size()), empty_(strings.empty()) {
        auto* dst = bytes_.data();
        auto** slot = slots_.data();
        for (const auto& s : strings) {
            *slot++ = dst;
            std::memcpy(dst, s.c_str(), s.size() + 1);
            dst += s.size() + 1;
        }
    }
    NativeStringTable(const NativeStringTable&) = delete;
    NativeStringTable& operator=(const NativeStringTable&) = delete;
    const char* const* data() noexcept { return empty_ ? nullptr : slots_.data(); }
private:
    NativeCallStorage<char, 256> bytes_;
    NativeCallStorage<const char*, 16> slots_;
    bool empty_;
};

// CP3 holds record references. C needs adjacent records, and writable
// elements must update the original objects even if the list changes.
template <class Pointer>
class NativeRecordArray {
    using Record = std::remove_pointer_t<Pointer>;
    using T = std::remove_const_t<Record>;
    static constexpr bool writable = !std::is_const_v<Record>;
    static constexpr std::size_t slots = sizeof(T) <= 64 ? 8 : 512 / sizeof(T);
    static_assert(std::is_trivially_copyable_v<T>);
public:
    explicit NativeRecordArray(const Array<std::shared_ptr<T>>& source, std::size_t minimum)
        : count_(source->size()), records_(count_), owners_(writable ? count_ : 0) {
        nativeRequireArraySize(count_, minimum);
        for (std::size_t i = 0; i < count_; ++i) {
            const auto& item = (*source)[i];
            if (!item) throw TypeError("native record array element is null");
            records_.data()[i] = *item;
            if constexpr (writable) owners_.data()[i] = item;
        }
    }
    ~NativeRecordArray() {
        if constexpr (writable) {
            for (std::size_t i = 0; i < count_; ++i) *owners_.data()[i] = records_.data()[i];
        }
    }
    Pointer data() noexcept { return count_ ? records_.data() : nullptr; }
private:
    std::size_t count_;
    NativeCallStorage<T, slots> records_;
    NativeCallStorage<std::shared_ptr<T>, writable ? 8 : 0> owners_;
};

// A CP3 array and a C array may have equal-width but distinct element types
// (for example long and int on Windows). Only alias storage for identical
// types; otherwise use real objects of the C type and write back on return.
template <class Pointer, class E>
class NativeNumberArray {
    using Native = std::remove_cv_t<std::remove_pointer_t<Pointer>>;
public:
    explicit NativeNumberArray(Array<E> source) : source_(std::move(source)) {
        if constexpr (!std::is_same_v<E, Native>) {
            values_.reserve(source_->size());
            for (const auto& value : *source_) values_.push_back(static_cast<Native>(value));
        }
    }
    NativeNumberArray(const NativeNumberArray&) = delete;
    NativeNumberArray& operator=(const NativeNumberArray&) = delete;
    ~NativeNumberArray() {
        if constexpr (!std::is_same_v<E, Native> &&
                      !std::is_const_v<std::remove_pointer_t<Pointer>>) {
            const auto count = (std::min)(source_->size(), values_.size());
            for (std::size_t i = 0; i < count; ++i) (*source_)[i] = static_cast<E>(values_[i]);
        }
    }
    Pointer data() {
        if constexpr (std::is_same_v<E, Native>) return source_->data();
        else return values_.data();
    }
    std::size_t size() const {
        if constexpr (std::is_same_v<E, Native>) return source_->size();
        else return values_.size();
    }
private:
    Array<E> source_;
    std::vector<Native> values_;
};

// Bridges documented synchronous callbacks on the calling thread. Distinct
// trampoline addresses support simultaneous and nested calls of one signature.
template <class Pointer>
class NativeCallback;

template <class R, class... Args>
class NativeCallback<R (*)(Args...)> {
public:
    explicit NativeCallback(std::function<R(Args...)> call)
        : call_(std::move(call)) {
        for (std::size_t i = 0; i < active_.size(); ++i) {
            if (active_[i] == nullptr) {
                slot_ = i;
                active_[i] = this;
                return;
            }
        }
        throw TypeError("too many simultaneous native callbacks with this signature");
    }

    NativeCallback(const NativeCallback&) = delete;
    NativeCallback& operator=(const NativeCallback&) = delete;
    ~NativeCallback() { active_[slot_] = nullptr; }

    auto pointer() const { return trampolines_[slot_]; }

    void rethrowIfFailed() const {
        if (error_) std::rethrow_exception(error_);
    }

private:
    template <std::size_t Index>
    static R invoke(Args... args) {
        auto* bridge = active_[Index];
        if (bridge != nullptr && !bridge->error_) {
            try {
                return bridge->call_(std::forward<Args>(args)...);
            } catch (...) {
                bridge->error_ = std::current_exception();
            }
        }
        if constexpr (!std::is_void_v<R>) return R{};
    }

    static constexpr std::size_t kSlots = 32;
    using Pointer = R (*)(Args...);
    template <std::size_t... Index>
    static constexpr auto trampolines(std::index_sequence<Index...>) {
        return std::array<Pointer, sizeof...(Index)>{&invoke<Index>...};
    }
    static inline thread_local std::array<NativeCallback*, kSlots> active_{};
    static inline constexpr auto trampolines_ = trampolines(std::make_index_sequence<kSlots>{});
    std::size_t slot_ = 0;
    std::function<R(Args...)> call_;
    std::exception_ptr error_;
};

// --- object utilities (spec 15.2) --------------------------------------------
//
// `Object.assign` lowers to explicit field copying in the generated unit and
// `Object.freeze` is a no-op on shared handles; the only ABI helper is
// `Object.is`, which follows JS exactly: `NaN === NaN`, `-0 !== +0`, and
// reference handles compare by identity.
inline bool cp3_object_is(double a, double b) {
    // Object.is: NaN equals NaN (unlike ==), and -0 is not equal to +0.
    if (std::isnan(a) || std::isnan(b)) return std::isnan(a) && std::isnan(b);
    const bool sa = std::signbit(a);
    const bool sb = std::signbit(b);
    return a == b && sa == sb;
}
inline bool cp3_object_is(const std::string& a, const std::string& b) {
    return a == b;
}
inline bool cp3_object_is(bool a, bool b) { return a == b; }
// The reference-handle overload lives in value.hpp (which includes this
// header), so it can name `Ref<T>` without a cycle.

// --- stdout -----------------------------------------------------------------
//
// print: writes exactly the string, no trailing newline.
// println: writes the string followed by a newline.
void print(const std::string& text);
void println(const std::string& text);

// A fatal runtime error: the program cannot continue (a call whose arguments
// do not fit the callee). The message follows the std families' spec-
// violation path: a diagnostic line on stderr and exit code 1.
[[noreturn]] inline void fatalError(const char* message) {
    std::fprintf(stderr, "cp3: Error: %s\n", message);
    std::fflush(stderr);
    std::exit(1);
}

// --- provenance (unchanged) --------------------------------------------------
//
// Identifies the runtime support library (for diagnostics / provenance).
// Stable within a build.
const char* name() noexcept;

// Human-readable runtime version, independent of the compiler version.
std::string version();

}  // namespace cp3::runtime

// The three-way nullish value (`T | null | undefined`). Included last: it
// builds on the `Undefined` value and `toString` declarations above. Additive
// to the frozen surface (no existing signature changed).
#include "cp3/core/maybe.hpp"
#include "cp3/core/native_callback.hpp"
