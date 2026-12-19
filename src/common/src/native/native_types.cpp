// =============================================================================
// cp3/native_types.cpp - the native type-name table (v0.3.0 two modes).
//
// See cp3/native_types.hpp. The table is data, not a pair of ad-hoc switches:
// sema and codegen resolve the same spelling to the same canonical id, so the
// C++ spelling a program runs with is exactly the type sema checked.
//
// v0.3.0: the Rust and C++ plain-name vocabularies are replaced by one native
// vocabulary (i8..i128/u8..u128/isize/usize/f32/f64/bool), and the implicit
// conversion / integral-promotion machinery is gone: native mode has no
// implicit numeric conversions at all.
// =============================================================================
#include "cp3/host/native_types.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace cp3 {
namespace {

using NC = NativeClass;

// The supported native value types. `bits` uses sizeof for the platform-width
// C++ types so the table agrees with the C++ compiler that builds the generated
// program (isize/usize are 64-bit on every supported x86_64 target).
constexpr int kPtrBits = static_cast<int>(sizeof(std::ptrdiff_t) * 8);

const NativeTypeInfo kInfos[] = {
    {"i8", "std::int8_t", NC::Integer, 8, true, 10},
    {"i16", "std::int16_t", NC::Integer, 16, true, 20},
    {"i32", "std::int32_t", NC::Integer, 32, true, 30},
    {"i64", "std::int64_t", NC::Integer, 64, true, 50},
    {"i128", "__int128", NC::Integer, 128, true, 70},
    {"isize", "std::ptrdiff_t", NC::Integer, kPtrBits, true, 60},
    {"u8", "std::uint8_t", NC::Integer, 8, false, 10},
    {"u16", "std::uint16_t", NC::Integer, 16, false, 20},
    {"u32", "std::uint32_t", NC::Integer, 32, false, 30},
    {"u64", "std::uint64_t", NC::Integer, 64, false, 50},
    {"u128", "unsigned __int128", NC::Integer, 128, false, 70},
    {"usize", "std::size_t", NC::Integer, kPtrBits, false, 60},
    {"f32", "float", NC::Float, 32, true, 60},
    {"f128", "::cp3::runtime::F128", NC::Float, 128, true, 80},
};

std::string normalizeSpelling(const std::string& raw) {
    std::string out;
    bool pendingSpace = false;
    for (char c : raw) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            pendingSpace = !out.empty();
            continue;
        }
        if (pendingSpace) {
            out.push_back(' ');
            pendingSpace = false;
        }
        out.push_back(c);
    }
    return out;
}

NativeNameResult ok(Type type) {
    NativeNameResult out;
    out.status = NativeNameStatus::Ok;
    out.type = std::move(type);
    return out;
}

NativeNameResult fail(NativeNameStatus status, std::string message) {
    NativeNameResult out;
    out.status = status;
    out.error = std::move(message);
    return out;
}

// The largest magnitude an integer row can hold: 2^(bits-1) for a signed type,
// 2^bits for an unsigned one (one past the maximum, so a strict comparison
// against it is the range check).
unsigned __int128 integerLimit(const NativeTypeInfo& row) {
    const unsigned __int128 one = 1;
    const unsigned shift = row.isSigned ? static_cast<unsigned>(row.bits - 1)
                                        : static_cast<unsigned>(row.bits);
    return one << shift;
}

}  // namespace

const NativeTypeInfo* nativeById(const std::string& id) noexcept {
    for (const NativeTypeInfo& row : kInfos) {
        if (row.id == id) return &row;
    }
    return nullptr;
}

bool isNativeType(const Type& t) noexcept {
    return t.kind == TypeKind::Native;
}

bool isNativeInteger(const Type& t) noexcept {
    if (!isNativeType(t)) return false;
    const NativeTypeInfo* row = nativeById(t.name);
    return row != nullptr && row->cls == NC::Integer;
}

bool isNativeFloat(const Type& t) noexcept {
    if (!isNativeType(t)) return false;
    const NativeTypeInfo* row = nativeById(t.name);
    return row != nullptr && row->cls == NC::Float;
}

// v0.3.0 contract §1.3: the prefixes are removed. The parser still builds a
// PrefixedType node for `r_'i32'` so the diagnostic can point at the exact
// spelling; resolution always fails with the migration text.
NativeNameResult resolveNativeTypeName(const std::string& prefix,
                                       const std::string& spelling) {
    (void)spelling;
    return fail(NativeNameStatus::Unsupported,
                std::string("the ") + prefix + "_'...' type prefix was removed. "
                "Use a plain CP3 type such as i32, u64, f64, or bool.");
}

NativeNameResult resolvePlainNativeTypeName(const std::string& spelling) {
    const std::string name = normalizeSpelling(spelling);
    if (name == "bool") return ok(Type::boolean());
    if (name == "f64") return ok(Type::f64());
    if (name == "string" || name == "String") return ok(Type::string());
    if (const auto* row = nativeById(name)) return ok(Type::native(row->id));
    return fail(NativeNameStatus::Unknown, "unknown native type name '" + name + "'");
}

bool isCppTypeContinuation(const std::string& current, const std::string& next) {
    (void)current;
    (void)next;
    return false;  // the C++ multi-word spellings are gone with the vocabulary
}

bool nativeCanRepresentLiteral(const Type& native, double value) {
    if (!isNativeType(native)) return false;
    const NativeTypeInfo* row = nativeById(native.name);
    if (row == nullptr) return false;
    if (row->cls == NC::Float) return std::isfinite(value);
    if (!std::isfinite(value) || std::floor(value) != value) return false;
    // 128-bit bounds are outside the exact range of a double; compare in long
    // double (64-bit mantissa on x86) so the boundary itself is exact.
    const long double magnitude = std::ldexp(1.0L, row->isSigned ? row->bits - 1
                                                                : row->bits);
    const long double v = static_cast<long double>(value);
    if (row->isSigned) return v >= -magnitude && v < magnitude;
    return v >= 0.0L && v < magnitude;
}

bool parseExactIntegerLiteral(const std::string& raw, bool& negative,
                              unsigned __int128& magnitude) {
    std::size_t i = 0;
    negative = false;
    if (i < raw.size() && (raw[i] == '+' || raw[i] == '-')) {
        negative = raw[i] == '-';
        ++i;
    }
    int base = 10;
    if (i + 1 < raw.size() && raw[i] == '0') {
        const char prefix = raw[i + 1];
        if (prefix == 'x' || prefix == 'X') {
            base = 16;
            i += 2;
        } else if (prefix == 'b' || prefix == 'B') {
            base = 2;
            i += 2;
        } else if (prefix == 'o' || prefix == 'O') {
            base = 8;
            i += 2;
        }
    }
    bool sawDigit = false;
    unsigned __int128 value = 0;
    const unsigned __int128 limit = ~(static_cast<unsigned __int128>(0));
    for (; i < raw.size(); ++i) {
        const char c = raw[i];
        if (c == '_') continue;
        int digit = -1;
        if (c >= '0' && c <= '9') {
            digit = c - '0';
        } else if (c >= 'a' && c <= 'f') {
            digit = c - 'a' + 10;
        } else if (c >= 'A' && c <= 'F') {
            digit = c - 'A' + 10;
        }
        if (digit < 0 || digit >= base) return false;
        const unsigned __int128 d = static_cast<unsigned>(digit);
        const unsigned __int128 b = static_cast<unsigned>(base);
        if (value > (limit - d) / b) return false;  // above 2^128-1
        value = value * b + d;
        sawDigit = true;
    }
    if (!sawDigit) return false;
    magnitude = value;
    return true;
}

bool nativeCanRepresentLiteral(const Type& native, const Type& literal) {
    if (!literal.isLiteral() || literal.literalBase != TypeKind::F64) {
        return false;
    }
    const NativeTypeInfo* row =
        isNativeType(native) ? nativeById(native.name) : nullptr;
    if (row == nullptr) return false;
    bool negative = false;
    unsigned __int128 magnitude = 0;
    if (!literal.numberRaw.empty() &&
        parseExactIntegerLiteral(literal.numberRaw, negative, magnitude)) {
        if (row->cls == NC::Float) return std::isfinite(literal.numberValue);
        return nativeCanRepresentExact(native, negative, magnitude);
    }
    return nativeCanRepresentLiteral(native, literal.numberValue);
}

bool nativeCanRepresentExact(const Type& native, bool negative,
                             unsigned __int128 magnitude) {
    const NativeTypeInfo* row =
        isNativeType(native) ? nativeById(native.name) : nullptr;
    if (row == nullptr || row->cls != NC::Integer) return false;
    if (negative && magnitude != 0 && !row->isSigned) return false;
    // u128: every 128-bit magnitude fits (the parse already rejected any
    // larger one), and 1 << 128 is not a representable shift count.
    if (!row->isSigned && row->bits >= 128) return true;
    const unsigned __int128 limit = integerLimit(*row);
    if (row->isSigned) {
        return negative ? magnitude <= limit : magnitude < limit;
    }
    return magnitude < limit;
}

}  // namespace cp3
