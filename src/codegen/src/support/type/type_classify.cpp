// =============================================================================
// src/codegen/src/support/type_classify.cpp - Type -> CppInfo classification.
//
// The value-shape mapping shared by every emit unit: primitives, native
// Rust/C++ value types (D65), nullish options, primitive unions, object value
// shapes and the class families. `type_map.cpp` owns the AST side
// (`typeFromTypeNode`) and the shared helpers.
// =============================================================================
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "cp3/host/native_types.hpp"
#include "cp3/host/native_bindings.hpp"

#include "detail/generator/cpp_writer.h"
#include "detail/generator/mangle.h"
#include "detail/parallel/parallel.h"
#include "detail/generator/type_map.h"

namespace cp3 {
namespace detail {

bool isTupleType(const Type& t) {
    // `$mapEntry` (std/collections `entries()`) is the std::pair the runtime
    // hands back - it destructures and indexes like a 2-tuple.
    return t.kind == TypeKind::Object &&
           (t.name.rfind("$t", 0) == 0 || t.name == "$mapEntry");
}

// The C++ spelling of a tuple's element list (`std::tuple<A, B>`), when every
// element carries one; used for generic tuple signatures (emit/decl.cpp).
// A `$mapEntry` spells as the `std::pair<K, V>` the runtime returns.
bool tupleCpp(const Type& t, std::string& out) {
    if (t.kind == TypeKind::Object && t.name == "$mapEntry") {
        if (t.parts.size() != 2) return false;
        const CppInfo key = classify(t.parts[0]);
        const CppInfo value = classify(t.parts[1]);
        if (!key.representable || !value.representable) return false;
        out = "std::pair<" + key.cpp + ", " + value.cpp + ">";
        return true;
    }
    std::string cpp = "std::tuple<";
    for (std::size_t i = 0; i < t.parts.size(); ++i) {
        const CppInfo ec = classify(t.parts[i]);
        if (!ec.representable) return false;
        if (i != 0) cpp += ", ";
        cpp += ec.cpp;
    }
    out = std::move(cpp) + ">";
    return true;
}

// `Promise<T>` -> `::cp3::runtime::Promise<T>` (cp3/async/promise.hpp). The
// promise carries a value of type `T`, so every representable value type has
// a spelling: a class handle, an object, a tuple, an optional, ... The one
// exception is a promise of a promise (`Promise<Promise<T>>` has no cp3
// meaning). Implementation detail of `classify`.
CppInfo classifyPromise(const Type& t) {
    CppInfo info;
    const Type inner = promiseValue(t);
    if (inner.isVoid()) {
        info.shape = Shape::Promise; info.representable = true;
        info.cpp = "::cp3::runtime::Promise<void>";
        return info;
    }
    const CppInfo ic = classify(inner);
    if (ic.representable && ic.shape != Shape::Promise) {
        info.shape = Shape::Promise; info.representable = true;
        info.cpp = "::cp3::runtime::Promise<" + ic.cpp + ">";
    }
    return info;
}

// The wide `Promise<T>` spelling: the runtime promise is a template over the
// value type, so every value type cp3 can represent (a primitive, an array,
// an object shape, a class handle) has one. `classify` keeps the
// primitive-only rule for the places that need a primitive value; the promise
// combinators and the array-element gate use this form.
CppInfo classifyPromiseValue(const Type& t) {
    CppInfo info;
    const Type inner = promiseValue(t);
    if (inner.isVoid()) {
        info.shape = Shape::Promise; info.representable = true;
        info.cpp = "::cp3::runtime::Promise<void>";
        return info;
    }
    const CppInfo ic = classify(inner);
    if (ic.representable && ic.shape != Shape::Void) {
        info.shape = Shape::Promise; info.representable = true;
        info.cpp = "::cp3::runtime::Promise<" + ic.cpp + ">";
    }
    return info;
}

// A counted handle: the nullable-handle spelling whose empty state is the
// null handle itself (`OptionalHandle<H>`: no engaged-null state), as opposed
// to `std::optional<H>` for primitives, value structs, type parameters and
// raw native pointers (never counted: their spelling has no handle prefix).
// Mirrors `countedHandleShape` in support/type/value_shapes.cpp (the
// nullish-union arm spells the same way). Array and typed-array handles are
// the runtime's Ref-shaped aliases, collections handles are `Ref<Data>`
// aliases, and a ClassRef counts only behind a `Ref<` / `LocalRef<` /
// `CycleRef<` spelling prefix.
static bool countedHandleShape(const CppInfo& inner) {
    if (inner.shape == Shape::Array || inner.shape == Shape::TypedArray ||
        inner.shape == Shape::Collections) {
        return true;
    }
    if (inner.shape != Shape::ClassRef) return false;
    return inner.cpp.rfind("::cp3::runtime::Ref<", 0) == 0 ||
           inner.cpp.rfind("::cp3::runtime::LocalRef<", 0) == 0 ||
           inner.cpp.rfind("::cp3::runtime::CycleRef<", 0) == 0;
}

// The single-member nullable over a primitive or a class/object handle:
// `T | null`, `T | undefined` and the `T?` shorthand all lower to an
// optional<T> spelling (`std::optional<T>`, or `OptionalHandle<T>` for a
// counted handle; the flavor is kept in `emptyKind`). Implementation
// detail of `classify`.
static void classifyNullable(const Type& t, CppInfo& info) {
    if (t.parts.size() != 1) return;
    const CppInfo inner = classify(t.parts.front());
    if (!inner.representable) return;
    if (!isPrimitiveShape(inner.shape) && inner.shape != Shape::ClassRef &&
        inner.shape != Shape::Object && inner.shape != Shape::Enum &&
        inner.shape != Shape::TypeParam && inner.shape != Shape::Collections &&
        inner.shape != Shape::Array && inner.shape != Shape::TypedArray) {
        return;
    }
    info.shape = Shape::Optional;
    info.representable = true;
    // A counted handle spells `OptionalHandle<H>` (empty == null handle);
    // everything else keeps `std::optional<H>`.
    info.cpp = countedHandleShape(inner)
                   ? "::cp3::runtime::OptionalHandle<" + inner.cpp + ">"
                   : "std::optional<" + inner.cpp + ">";
    info.emptyKind = NullishKind::Mixed;
}

// The Function-kind arm of `classify`: a void function over non-representable
// parameters is the boxed Listener (D74); every other function is a
// `std::function` built from the recursive shapes of its parts.
//
// A generic function type - one whose signature mentions a type parameter
// (the arrow's own `<T>`, spec §16) - has no `std::function` spelling: a
// template cannot be stored in a `std::function`. Such a value is a C++
// generic lambda, whose template parameters are its own; the shape is still
// `Function` (the value is callable), but it has no type spelling, so a
// binding of that shape is deduced (`auto`).
static CppInfo classifyFunctionValue(const Type& t) {
    CppInfo info;
    info.type = t;
    if (t.parts.empty()) return info;
    for (const Type& part : t.parts) {
        if (part.kind != TypeKind::TypeParam) continue;
        info.shape = Shape::Function;
        return info;
    }
    // A void-returning (the retired `void` spelling resolves to `undefined`,
    // so both spellings count here) function whose parameters have no value
    // shape (an event handler's `object` payload) is the boxed `Listener`
    // (D74): every copy shares one identity. A value-returning (or
    // representable-parameter) function is a plain `std::function`
    // built from the recursive shapes of its parts. A zero-parameter
    // function is not a Listener either: it carries no erased arguments.
    bool listener = t.parts.size() > 1 &&
                    (t.parts.back().isVoid() || t.parts.back().isUndefined());
    for (std::size_t i = 0; i + 1 < t.parts.size(); ++i) {
        if (classify(t.parts[i]).representable) {
            listener = false;
            break;
        }
    }
    if (listener) {
        info.shape = Shape::Listener;
        info.representable = true;
        info.cpp = "::cp3::runtime::Listener";
        return info;
    }
    std::vector<std::string> params;
    for (std::size_t i = 0; i + 1 < t.parts.size(); ++i) {
        const CppInfo part = classify(t.parts[i]);
        if (!part.representable) return info;
        params.push_back(part.cpp);
    }
    const CppInfo ret = classify(t.parts.back());
    if (!ret.representable) return info;
    info.shape = Shape::Function;
    info.representable = true;
    info.cpp = "std::function<" + ret.cpp + "(" +
               joinStrings(params, ", ") + ")>";
    return info;
}

// Arm (e): a general heterogeneous union (`i32 | string`, `u64 | f32 |
// bool`, a class handle beside a native width, ...), tried only after the
// tagged-scalar arm (a), the value-union arm (b), the nullish-single arm (c)
// and the nullish-scalar arm (d) have all declined, so every grandfathered
// shape keeps its exact spelling. Eligibility (all required):
//   * the union node carries `perfAcked` (sema's perf-cost acknowledgement;
//     without it the shape stays unrepresentable exactly like every other
//     ineligible union - no diagnostic is raised here);
//   * at least two non-nullish parts, and at most one nullish flavor
//     (`null` XOR undefined; a Void part reads as the undefined flavor, the
//     `void`-as-undefined precedent of `classifyFunctionValue`); both
//     flavors together have no single-flavor optional spelling and stay
//     unrepresentable;
//   * every non-nullish part classify-representable with a spelling, and no
//     part is itself a Union or a Nullable (a nested optional/union member
//     would make the variant member set ambiguous);
//   * the parts' C++ spellings are distinct after deduplication (sema
//     rejects spelling collisions earlier; the dedup here is defensive and
//     a union collapsing below two members stays unrepresentable).
// The spelling mirrors the tagged arm's canonicalization (lexicographic
// sort, `double` rotated last); with one nullish flavor the variant sits
// inside `std::optional<...>` exactly like arm (d).
static void classifyGeneralUnion(const Type& t, CppInfo& info) {
    if (!t.perfAcked) return;
    bool hasNull = false, hasUndefined = false;
    std::vector<Type> nonNullish;
    for (const Type& part : t.parts) {
        if (part.isNull()) {
            hasNull = true;
        } else if (part.isUndefined() || part.isVoid()) {
            hasUndefined = true;
        } else {
            nonNullish.push_back(part);
        }
    }
    if ((hasNull && hasUndefined) || nonNullish.size() < 2) return;
    std::vector<std::string> members;
    for (const Type& part : nonNullish) {
        if (part.kind == TypeKind::Union || part.kind == TypeKind::Nullable) {
            return;
        }
        const CppInfo member = classify(part);
        if (!member.representable || member.cpp.empty() ||
            member.cpp == "void" || member.shape == Shape::Union ||
            member.shape == Shape::Optional || member.shape == Shape::Maybe ||
            member.shape == Shape::Void || member.shape == Shape::Unknown ||
            member.shape == Shape::Unsupported) {
            return;
        }
        if (std::find(members.begin(), members.end(), member.cpp) ==
            members.end()) {
            members.push_back(member.cpp);
        }
    }
    if (members.size() < 2) return;
    std::sort(members.begin(), members.end());
    // Preserve the tagged arm's `double`-last canonicalization.
    const auto number = std::find(members.begin(), members.end(), "double");
    if (number != members.end()) std::rotate(number, number + 1, members.end());
    const std::string variant =
        "std::variant<" + joinStrings(members, ", ") + ">";
    info.type = t;
    info.representable = true;
    if (hasNull || hasUndefined) {
        info.shape = Shape::Optional;
        info.cpp = "std::optional<" + variant + ">";
        info.emptyKind = hasNull ? NullishKind::Null : NullishKind::Undefined;
    } else {
        info.shape = Shape::Union;
        info.cpp = variant;
    }
}

CppInfo classify(const Type& raw) {
    CppInfo info;
    Type t = raw;
    if (t.isLiteral()) {
        t = t.literalBaseType();
    }
    info.type = t;
    // The parallel.run result marker must be caught before the Array arm:
    // classifyFamily keys on the element type alone and would spell it
    // `Array<double>`. Keeping it non-representable leaves the binding `auto`.
    if (isParallelRunType(t)) {
        info.shape = Shape::Unknown;
        return info;
    }
    switch (t.kind) {
        case TypeKind::F64:
            info.shape = Shape::Number; info.representable = true; info.cpp = "double";
            return info;
        case TypeKind::String:
            info.shape = Shape::String; info.representable = true; info.cpp = "std::string";
            return info;
        case TypeKind::Boolean:
            info.shape = Shape::Bool; info.representable = true; info.cpp = "bool";
            return info;
        case TypeKind::Native: {
            // A declared Rust/C++ numeric value (D65): the exact C++ spelling
            // the table resolved, never a double round-trip.
            const NativeTypeInfo* row = nativeById(t.name);
            if (row == nullptr) return info;
            info.shape = Shape::Native;
            info.representable = true;
            info.cpp = row->cpp;
            return info;
        }
        case TypeKind::Undefined:
            info.shape = Shape::Undefined; info.representable = true;
            info.cpp = "cp3::runtime::Undefined";
            return info;
        case TypeKind::Null:
            info.shape = Shape::Null; info.representable = true; info.cpp = "std::nullptr_t";
            return info;
        case TypeKind::Void:
            info.shape = Shape::Void; info.representable = true; info.cpp = "void";
            return info;
        case TypeKind::Unknown:
        case TypeKind::Error:
            info.shape = Shape::Unknown; info.representable = false;
            return info;
        case TypeKind::Nullable:
            classifyNullable(t, info);
            return info;
        case TypeKind::Union:
            if (t.parts.size() > 1 &&
                std::all_of(t.parts.begin(), t.parts.end(), isNativeTaggedUnionMember) &&
                std::any_of(t.parts.begin(), t.parts.end(), [](const Type& part) {
                    return part.isNative();
                })) {
                std::vector<std::string> members;
                for (const Type& part : t.parts) members.push_back(classify(part).cpp);
                std::sort(members.begin(), members.end());
                // Preserve the existing std::variant<std::int32_t, double> spelling.
                const auto number = std::find(members.begin(), members.end(), "double");
                if (number != members.end()) std::rotate(number, number + 1, members.end());
                return {Shape::Union, true, "std::variant<" + joinStrings(members, ", ") + ">", t};
            }
            classifyValueUnion(t, info);
            if (!info.representable) classifyNullishUnion(t, info);
            if (!info.representable) classifyNullishScalarUnion(t, info);
            if (!info.representable) classifyGeneralUnion(t, info);
            return info;
        case TypeKind::Object: {
            // `Promise.allSettled`'s settlement record: the sema marker
            // carries the fulfilled value type in `parts[0]`, and the runtime
            // struct is `Settled<T>` (cp3/async/promise_combinators.hpp).
            if (t.name == "$settled") {
                if (t.parts.empty()) return info;
                const CppInfo value = classify(t.parts.front());
                if (!value.representable) return info;
                info.type = t;
                info.shape = Shape::Object;
                info.representable = true;
                info.cpp = "::cp3::runtime::Settled<" + value.cpp + ">";
                return info;
            }
            // `Promise.withResolvers()` returns this record
            // (cp3/async/promise_combinators.hpp): a value object holding the
            // promise plus the two resolver functions.
            if (t.name == "$withResolvers") {
                if (t.parts.empty()) return info;
                const Type& value = t.parts.front();
                std::string cpp;
                if (value.isVoid()) {
                    cpp = "void";
                } else {
                    const CppInfo ic = classify(value);
                    if (!ic.representable || ic.shape == Shape::Void) return info;
                    cpp = ic.cpp;
                }
                info.type = t;
                info.shape = Shape::Object;
                info.representable = true;
                info.cpp = "::cp3::runtime::WithResolvers<" + cpp + ">";
                return info;
            }
            // A `$mapEntry` pair is the `std::pair<K, V>` the runtime's
            // `Map<K, V>::entries()` hands back, for any representable K and
            // V - Ref<Class> handles included, unlike the primitive-gated
            // tuple arm below.
            if (t.name == "$mapEntry" && t.parts.size() == 2) {
                std::string cpp;
                if (tupleCpp(t, cpp)) {
                    info.type = t;
                    info.shape = Shape::Object;
                    info.representable = true;
                    info.cpp = std::move(cpp);
                }
                return info;
            }
            // A tuple annotation (`$t[...]`) is a std::tuple value: unlike an
            // object shape it has no nominal struct and no Ref handle, so it
            // must be classified before the object-model arms.
            if (isTupleType(t)) {
                std::string cpp;
                bool primitives = !t.parts.empty();
                for (const Type& part : t.parts) {
                    if (!isPrimitiveShape(classify(part).shape)) primitives = false;
                }
                if (primitives && tupleCpp(t, cpp)) {
                    info.type = t;
                    info.shape = Shape::Object;
                    info.representable = true;
                    info.cpp = std::move(cpp);
                }
                return info;
            }
            // A registered interface/structural model first; the all-primitive
            // `$o{...}` value shape (support/value_shapes.cpp) otherwise.
            CppInfo model = classifyObjectModel(t);
            if (model.representable) return model;
            return classifyObjectValue(t);
        }
        case TypeKind::Class:
            if (t.name == "$workerRequest" && t.parts.size() == 2) {
                return {Shape::ClassRef, true,
                    "::cp3::runtime::Ref<::cp3::runtime::WorkerRequest<" +
                    classify(t.parts[0]).cpp + ", " + classify(t.parts[1]).cpp + ">>", t};
            }
            if (isNativeCallbackRegistrationType(t)) {
                auto result = classify(t.parts.front());
                return {Shape::ClassRef, result.representable,
                    "::cp3::runtime::Ref<::cp3::runtime::NativeCallbackRegistration<" +
                    result.cpp + ">>", t};
            }
            if (isNativePointerType(t)) {
                return {Shape::ClassRef, true, "::cp3::runtime::NativePointer<" +
                    nativeTypeCpp(t.name, kNativePointerTypePrefix) + ", " +
                    classify(t.parts.front()).cpp + (nativePointerBounded(t) ? ", true>" : ", false>"), t};
            }
            if (isNativeClassType(t)) {
                return {Shape::ClassRef, true, "::cp3::runtime::Ref<::" +
                    nativeTypeCpp(t.name, kNativeClassTypePrefix) + ">", t};
            }
            if (isNativeRecordType(t)) {
                return {Shape::ClassRef, true, "::cp3::runtime::Ref<::" +
                    nativeTypeCpp(t.name, kNativeRecordTypePrefix) + ">", t};
            }
            if (isNativeHandleType(t)) {
                const std::string cpp = nativeTypeCpp(t.name, kNativeHandleTypePrefix);
                const bool opaque = cpp == "void" || cpp == "void const";
                // A CP3 const binding fixes the pointer without changing its pointee.
                return {Shape::ClassRef, true,
                        std::string("std::type_identity_t<") + (opaque ? "" : "::") + cpp + "*>", t};
            }
            return classifyClassValue(t);
        case TypeKind::Enum:
            if (isNativeEnumType(t)) return {Shape::Enum, true, "::" + nativeTypeCpp(t.name, kNativeEnumTypePrefix), t};
            return classifyEnum(t);  // spec 04: enum class
        case TypeKind::TypeParam:
            // A generic field/function type: the C++ spelling is the template
            // parameter itself (`T`), usable anywhere a value type is.
            info.type = t;
            info.shape = Shape::TypeParam;
            info.representable = true;
            info.cpp = mapIdent(t.name);
            return info;
        case TypeKind::Function:
            return classifyFunctionValue(t);
        case TypeKind::Array:
            // Regular arrays have a spelling when their element type does
            // (src/language/typed-arrays/codegen.cpp); otherwise they stay out of
            // M1.
            classifyFamily(t, info);
            return info;
        default:
            return info;  // Object/TypeParam: out of M1
    }
}

}  // namespace detail
}  // namespace cp3
