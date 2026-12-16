// =============================================================================
// src/sema/src/detail/scopes.h - PRIVATE sema model, scope tables and type helpers.
//
// Declares the implementation-private value model the analyzer's scope and
// declaration tables are webservered in (`Binding`, `FuncSig`, `Shape`, `Field`),
// together with the small helpers over the frozen `Type` (cp3/types.hpp) that
// the analyzer's translation units share. The `Analyzer` class itself is
// declared in `detail/analyzer.h` (STYLE.md §8).
//
// Everything here is implementation detail: this header lives under
// `src/sema/src/detail/` and is never included by another module (STYLE.md §3).
// =============================================================================
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cp3/core/source.hpp"
#include "cp3/core/types.hpp"
#include "cp3/host/options.hpp"

namespace cp3 {

// -----------------------------------------------------------------------------
// Small internal type/shape model.
//
// The frozen `Type` (cp3/types.hpp) has no member table for object types, so
// sema keeps an implementation-private shape table keyed by a canonical label
// embedded in `Type::name`. Structurally identical objects share a label, which
// keeps `Type::operator==`/`unify` well-behaved.
// -----------------------------------------------------------------------------
constexpr const char* kAmbientLabel = "$ambient";

// Function-type marker for the variadic array mutators (`push`/`unshift`):
// their parameter list is unbounded (at least one), which the fixed-arity
// `Type::function` cannot webserver, so we tag the type and widen the
// corresponding signature's `rest` flag in `inferCall`.
constexpr const char* kVariadicLabel = "$variadic";

// Function-type marker for a signature whose *last* declared parameter is
// optional (`slice(start, end?)`, `basename(p, ext?)`, `indexOf(needle,
// from?)`): `Type::function` cannot carry per-parameter optionality, so the
// tag marks the trailing parameter in `sigFromFunctionType` (member_check.cpp).
constexpr const char* kOptionalTailLabel = "$optionalTail";

// Marks the final declared parameter of a function type optional.
inline Type withOptionalTail(Type fn) {
    fn.name = kOptionalTailLabel;
    return fn;
}

// Function-type marker for a signature whose last declared parameter is
// optional AND which accepts further trailing arguments (`emit(event, ...)`):
// `Type::function` carries only one marker, so the combined tag sets both the
// optional tail and `rest` in `sigFromFunctionType` (call_check.cpp).
constexpr const char* kVariadicOptionalTailLabel = "$variadicOptionalTail";

// Function-type marker for a signature whose last *two* declared parameters
// are optional (`fill(value, start?, end?)`, `slice(start?, end?)`,
// `copyWithin(target, start?, end?)`): the tag marks the trailing pair in
// `sigFromFunctionType` (call_check.cpp).
constexpr const char* kOptionalTail2Label = "$optionalTail2";

// Marks the final two declared parameters of a function type optional.
inline Type withOptionalTail2(Type fn) {
    fn.name = kOptionalTail2Label;
    return fn;
}

// One field of an object/tuple shape (name, value type, `?` optionality).
struct Field {
    std::string name;
    Type type;
    bool optional = false;
};

// A structural object/tuple shape. `open` shapes (ambient / computed / spread)
// accept any property. `hasIndex` marks a TypeScript index signature: unknown
// keys are typed by `indexType` (`{ [k: string]: T }`).
struct Shape {
    std::vector<Field> fields;
    std::vector<Type> tupleElems;
    bool tuple = false;
    bool open = false;  // ambient / computed / spread: any property is allowed
    Type indexType;
    bool hasIndex = false;
};

// A resolved call signature (function declaration or arrow), used for arity and
// parameter type checking and published (minus optionality) as FunctionInfo.
struct FuncSig {
    std::string name;
    // The declared type parameters of a generic function (`function f<T
    // extends C>(...)`), in declaration order; empty for ordinary functions.
    // Each entry is a `TypeKind::TypeParam` whose name is the parameter and
    // whose `parts[0]`, when present, is its resolved constraint.
    std::vector<Type> typeParams;
    std::vector<Type> params;
    std::vector<bool> optional;
    bool rest = false;
    bool annotatedReturn = false;
    Type ret;
    std::uint32_t declNodeId = 0;
    // `async function` / `async () =>` (spec §14): the callable's `ret` is the
    // Promise the call yields, while `asyncValueRet` is the (unwrapped) type the
    // body's `return` statements are checked against. For `Promise<void>` the
    // value type is Void.
    bool isAsync = false;
    Type asyncValueRet;
};

// A name in the scope stack. `publish` is false for builtins / narrowing
// overrides, which are never reported as SymbolInfo.
struct Binding {
    std::string name;
    Type type;
    // The type as declared (`let cur: Node | null`). Condition narrowing
    // (`overrideBinding`) replaces `type` with the narrowed type for reads;
    // assignment targets must still be checked against this declared type,
    // otherwise `cur = cur.next` inside `while (cur !== null)` is rejected
    // for assigning `Node | null` to the narrowed `Node`.
    Type declaredType;
    bool isConst = false;
    bool isFunction = false;
    bool isAmbient = false;
    bool publish = true;  // false for builtins / narrowing overrides
    // Slice A: set when this binding is referenced from inside a nested
    // function/arrow body during analysis (scopes.cpp `lookup`): that
    // function may rewrite the binding when a later call runs it, so
    // call/await invalidation drops its narrowed view (ops_check.cpp).
    // Plain locals referenced only in their own function stay unset.
    bool captured = false;
    // `var`-related: `isVar` marks a real `var` declaration, `hoistedVar` the
    // `undefined`-typed placeholder `hoistVars` inserts before the declaration.
    bool isVar = false;
    bool hoistedVar = false;
    std::uint32_t declNodeId = 0;
    SourceSpan span{};
    FuncSig sig;
    // When two or more function declarations share a name in one scope the
    // binding becomes an overload set: `sig` holds only the first and every
    // candidate signature is collected here (size >= 2). Call resolution walks
    // this set and reports CP3416 when none is viable (member_check.cpp).
    std::vector<FuncSig> overloads;
    // A `const` binding whose initializer is exactly a number literal (or a
    // negated one), or a reference to another const number binding: its value
    // is a compile-time constant. Used by the typed-array index proof to
    // resolve a loop bound such as `const SIZE = 1_000_000`.
    std::optional<double> constNumber = std::nullopt;
    // A typed-array binding's statically known element count. Only set for a
    // `const` binding whose initializer is a typed-array construction with a
    // known length; a `const` binding can never be rebound, so its length is
    // stable. Set in declarations.cpp after declareDeclarator returns.
    std::optional<double> typedLength = std::nullopt;
};

// The declaration-shape flags for `Analyzer::declareBinding`, bundled so the
// method stays within the parameter budget (STYLE.md §2).
struct BindingSpec {
    bool isConst = false;
    bool isFunction = false;
    bool isVar = false;       // a `var` declaration (function-scoped)
    bool hoistedVar = false;  // the `undefined` placeholder hoistVars inserts
    bool publish = true;
    std::uint32_t declNodeId = 0;
    const FuncSig* sig = nullptr;  // borrowed; only read to seed Binding::sig
};

// -----------------------------------------------------------------------------
// User classes (spec 15 / docs/language-spec/15-classes.md).
//
// A resolved class member. Methods carry their signature; a field declared
// without an annotation takes the widened type of its initializer. Access
// modifiers gate member reads/writes (class_check.cpp), and `weak` marks the
// reference-cycle field of spec 11.
// -----------------------------------------------------------------------------
struct ClassMemberInfo {
    std::string name;
    Type type;                    // field type (methods: see ClassInfo helper)
    FuncSig sig;                  // methods/ctors: the declared signature
    std::vector<FuncSig> overloads;  // >= 2 same-name methods (permissive)
    SourceSpan span{};
    bool isStatic = false;
    bool isPrivate = false;
    bool isProtected = false;
    bool isMethod = false;
    bool isAbstract = false;
    bool isWeak = false;
    bool isReadonly = false;
    bool isOverride = false;
    bool hasInitializer = false;
    bool optional = false;
    bool definiteAssignment = false;  // `x!: T` (src/language/13)
};

// A user class after resolution: its member table plus the `extends` parent.
struct ClassInfo {
    std::string name;
    std::vector<std::string> typeParamNames;  // generic class parameters
    std::string baseName;         // `extends` parent ("" when none)
    // The interfaces this class implements, by name (the `implements` list).
    // The cycle analysis maps them to the implementing classes once every
    // declaration of the unit is known.
    std::vector<std::string> implementsNames;
    bool isAbstract = false;
    bool hasCtor = false;
    FuncSig ctorSig;
    std::vector<ClassMemberInfo> members;
    SourceSpan span{};
    std::uint32_t declNodeId = 0;
};

// --- free helpers on the frozen Type (defined in type_check.cpp) -------------

bool isAmbientType(const Type& t);
// Can a rest object pattern read this source? An object source is a
// structural shape (the Omit of a shape is a shape) or a class instance.
bool isRestSource(const Type& t);
Type ambient();
Type elemOf(const Type& arrayLike);
Type widen(const Type& t);
// Unconstrained integers widen through i32, i64, u64, i128 and u128.
// Fractional and exponent spellings default to f64.
Type defaultLiteralType(const Type& t);
bool isNumberish(const Type& t);
bool isStringish(const Type& t);
bool isPermissive(const Type& t);
Type stripNullish(const Type& t);
bool isStaticallyNullish(const Type& t);
bool hasNullish(const Type& t);
bool isTupleType(const Type& t);
// The type a non-concrete receiver probes as: a literal's widened base type, or
// a type parameter's `extends` constraint (generic_check.cpp).
Type probeBase(const Type& t);
std::string pretty(const Type& t);
std::string prettyFunction(const Type& t);

// --- the Promise<T> model (spec §14) -----------------------------------------
//
// `Promise<T>` is a nominal class type: kind == Class, name == "Promise",
// parts == { T }. There is no user-visible Promise class in M1, so the type is
// created only by `resolveNamedType`, by `await`'s unwrap, and by async
// function/arrow signatures.
bool isPromiseType(const Type& t);

// `Promise<T>` for a value type `T`.
Type promiseOf(const Type& value);

// The value type of a `Promise<T>` (Unknown for a non-Promise type).
Type promiseValue(const Type& t);

// --- the EventEmitter builtin (D74, spec §14) ---------------------------------
//
// `EventEmitter` is a nominal class type: kind == Class, name == "EventEmitter".
// The ambient binding is declared in `declareBuiltins` (kGlobals); `new`
// produces this type (expr_check.cpp) and the members are typed in
// member_check.cpp. Codegen maps it onto cp3/async/emitter.hpp.
bool isEventEmitterType(const Type& t);

// --- the built-in Error hierarchy (v0.2) -------------------------------------
//
// `Error`, `TypeError`, `RangeError`, `SyntaxError`, `ReferenceError`,
// `EvalError`, `URIError`, and `AggregateError` are ambient classes. Their
// members are ordinary fields/methods; codegen maps them onto the runtime
// `cp3::Error` hierarchy. A user class may extend one, and only an Error
// (or a subclass) may be thrown.
bool isErrorClassName(const std::string& name);
// The std/data class name as a right-hand operand of `instanceof` (the
// nominal type is ambient; codegen registers a builtin model for it).
bool isBufferClassName(const std::string& name);
bool isErrorClass(const Type& t);

// --- the JS-compat typed-array family (D69; src/language/typed-arrays/sema.cpp) ---
//
// The 11 typed-array class names, the buffer classes and DataView are nominal
// `TypeKind::Class` types with no extra metadata; codegen owns the C++ mapping
// (cp3/typed_array.hpp).
bool isTypedArrayName(const std::string& name);
bool isTypedArrayClass(const Type& t);
bool isBufferClass(const Type& t);
bool isDataViewClass(const Type& t);

// --- the std/collections family (src/std/collections/sema.cpp) --------------
//
// `Map<K, V>` and `Set<T>` are nominal `TypeKind::Class` types carrying their
// type arguments (parts == { K, V } / { T }); the member table and the CP3305
// candidates live in the family unit.
bool isCollectionsClass(const Type& t);

bool isTextClass(const Type& t);
bool isTextTypeName(const std::string& name);

// True for every constructor name the family registers (`Array` included);
// scopes.cpp declares them as ambient builtins and type names.
bool isFamilyCtorName(const std::string& name);

// The 14 class names the family registers as type annotations.
const std::vector<std::string>& familyTypeNames();

// --- the Buffer/Blob/File builtins (src/std/buffer/sema.cpp) -------------
//
// `Buffer` is a nominal `TypeKind::Class` value, like the typed-array classes.
// Its ambient binding is declared in `declareBuiltins` (kGlobals), so the
// type annotation and the value uses resolve with no import; a user
// declaration of the same name shadows the builtin.
Type byteBufferType();
bool isByteBufferClass(const Type& t);
bool isByteBufferTypeName(const std::string& name);

// The `Blob`/`File` values and the `BlobStream` handle of the same builtin
// family (src/std/buffer/sema.cpp): nominal classes like `Buffer`.
// `BlobStream` is reached only by inference from `blob.stream()`, never
// imported directly.
Type byteBlobType();
Type byteFileType();
Type byteBlobStreamType();
bool isByteBlobClass(const Type& t);
bool isByteFileClass(const Type& t);
bool isByteBlobStreamClass(const Type& t);
bool isByteDataClass(const Type& t);
bool isByteBlobTypeName(const std::string& name);

// The read-only members of a Buffer (`buf.length`), rejected by the assignment
// checker (`checkAssignToTarget`).
bool isByteBufferReadOnlyProp(const Type& ot, const std::string& prop);

// A canonical key for a type used to build object/tuple shape labels.
std::string typeKey(const Type& t);

// True when `fields` already contains a field named `name` (object-literal
// duplicate suppression, D13).
bool hasFieldNamed(const std::vector<Field>& fields, const std::string& name);

}  // namespace cp3
