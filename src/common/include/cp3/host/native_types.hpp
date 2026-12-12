// =============================================================================
// cp3/native_types.hpp - the native type-name vocabulary (spec 03, D65; v0.3.0).
//
// Native mode ("typeSystem": "native") has exactly one fixed-width numeric
// vocabulary: i8 i16 i32 i64 i128 isize / u8 u16 u32 u64 u128 usize /
// f32 f64 / bool. The canonical identity lives in `Type::name`
// (TypeKind::Native); this header owns the spelling table shared by sema
// (resolution, literal checks) and codegen (the exact C++ spelling).
//
// v0.3.0 removals: the `r_'`/`c_'`/`ts_'` prefixes and the Rust/C++ plain-name
// vocabularies are gone. `resolvePlainNativeTypeName(TypeSystem::Native, s)`
// resolves the native spelling; a TypeScript project resolves nothing here.
//
// The table is deliberately closed: a spelling that is not listed gets a
// precise diagnostic from `resolvePlainNativeTypeName` / the sema caller, never
// a silent `unknown`.
// =============================================================================
#pragma once

#include <optional>
#include <string>

#include "cp3/host/options.hpp"
#include "cp3/core/types.hpp"

namespace cp3 {

// How a native value behaves in arithmetic.
enum class NativeClass { Integer, Float };

// One supported native value type. `id` is the canonical Type::name; `cpp` is
// the exact spelling codegen emits.
struct NativeTypeInfo {
    std::string id;
    std::string cpp;
    NativeClass cls = NativeClass::Integer;
    int bits = 0;       // value bits (platform-width types resolved at build time)
    bool isSigned = false;
    int rank = 0;       // ordering rank (kept for diagnostics / future use)
};

// Why a spelling did not resolve.
enum class NativeNameStatus {
    Ok,
    Unknown,      // no such type name in that vocabulary
    Unsupported,  // a real type name, but with no cp3/C++ value representation
};

// The result of resolving one spelling. `type` is set only for Ok; `error`
// carries a complete diagnostic message (including a did-you-mean) otherwise.
struct NativeNameResult {
    NativeNameStatus status = NativeNameStatus::Unknown;
    std::optional<Type> type;
    std::string error;
};

// The table row for a canonical native id, or nullptr for an unknown id.
const NativeTypeInfo* nativeById(const std::string& id) noexcept;

bool isNativeType(const Type& t) noexcept;
bool isNativeInteger(const Type& t) noexcept;
bool isNativeFloat(const Type& t) noexcept;

// Platform-sized aliases can denote the same C++ type as a fixed-width field.
inline bool isNativeTaggedUnionMember(const Type& type) noexcept {
    if (type.isNumber() || type.kind == TypeKind::Boolean) return true;
    if (!type.isNative() || type.name == "isize" || type.name == "usize") return false;
    const NativeTypeInfo* native = nativeById(type.name);
    return native != nullptr && native->bits <= 64;
}

// v0.3.0: the `r_'`/`c_'`/`ts_'` prefixes were removed. Kept only so the
// parser/sema can emit the removal diagnostic; it always fails.
NativeNameResult resolveNativeTypeName(const std::string& prefix,
                                       const std::string& spelling);

// Resolves a plain native type name. Only meaningful for TypeSystem::Native;
// a TypeScript project resolves nothing here (its ordinary names win).
NativeNameResult resolvePlainNativeTypeName(TypeSystem ts,
                                             const std::string& spelling);

// v0.3.0: the C++ multi-word name support (`long long`) is gone with the C++
// vocabulary. Always false.
bool isCppTypeContinuation(const std::string& current, const std::string& next);

// True when the literal `value` can be stored in `native` without losing its
// value: an integral value for an integer type (range-checked), any finite
// value for a float.
bool nativeCanRepresentLiteral(const Type& native, double value);

// The same check for a literal `Type`, using its exact source spelling when
// available. 64/128-bit boundaries initialize exactly.
bool nativeCanRepresentLiteral(const Type& native, const Type& literal);

// v0.3.0: native mode has no implicit conversions, so the old
// `nativeArithmeticResult`/`promote` common-type machinery is gone.

// Parses an integer literal spelling (decimal, 0x/0b/0o, `_` separators and
// an optional leading sign) into an exact 128-bit magnitude. Returns false for
// a fractional/exponent form or a magnitude above 2^128-1.
bool parseExactIntegerLiteral(const std::string& raw, bool& negative,
                              unsigned __int128& magnitude);

// v0.3.0: exact range check of a parsed magnitude against a native integer
// type (shared by the literal-defaulting and the parseTo literal check so the
// two never disagree at the 128-bit boundaries).
bool nativeCanRepresentExact(const Type& native, bool negative,
                             unsigned __int128 magnitude);

}  // namespace cp3
