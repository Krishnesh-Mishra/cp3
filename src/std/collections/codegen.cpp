// =============================================================================
// src/std/collections/codegen.cpp - `std/collections` `Map`/`Set` lowering,
// plus the folded-in `Queue`/`Stack`/`PriorityQueue`/`RingBuffer`/`BitSet`/
// `MultiMap`/`ConcurrentMap` (from the former queue/stack/priority-queue/
// ring-buffer/bitset/multimap/concurrent-map modules) onto cp3/std/collections.hpp, the single unified
// header.
//
// Lowers the family registered by sema (src/std/collections/sema.cpp) onto
// cp3/std/collections.hpp: `new Map<K, V>()` / `new Set<T>()`, the member
// calls (`set`/`get`/`has`/`delete`/`clear`/`keys`/`values`/`entries`/
// `forEach`), the `size` property read and the `Map`/`Set`
// `entries().length` special case (the entry tuple has no C++ spelling, but
// its array does report a size). `classifyCollections` (type_map.h) owns
// the type model; this unit
// owns the emission only.
//
// A member outside the sema table never reaches this unit: sema reports CP3305
// (src/std/collections/sema.cpp). A `Map`/`Set` type the runtime cannot hold
// (a key that is not hashable, a value the runtime cannot compare) is a type
// error (CP3401), and a `forEach` callback that does not fit the collection's
// parameter list is one too.
//
// List item #20 (omit `order_` when unobservable): a `Map<K, V>` spelling is
// decided here, per (K, V) instantiation, from a process-global registry of
// *unobserved* spellings (`describe(K) + "|" + describe(V)` keys). The
// registry starts empty and stays empty until the pre-emit hook populated by
// the whole-program/single-TU drivers runs `scanMapOrderObservability` over
// every unit and installs the complement (all seen spellings minus all
// observed ones) -- see the registry block below `classifyCollections`. With
// an empty registry every spelling is byte-identical to today
// (`Map<K, V>`, whose `TrackOrder` defaults to true); a proven-unobserved
// spelling becomes `Ref<MapData<K, V, false, false>>` instead. Fail closed:
// any doubt (generic spelling, unknown receiver, unhandled node, escaped
// value) keeps `TrackOrder=true`.
// =============================================================================
#include "detail/generator/generator.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "detail/class/structural_walk.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/family.h"
#include "detail/generator/type_map.h"
#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_types.hpp"

namespace cp3 {

namespace detail {

namespace {

// The shapes a `Map` value / a `Set` element can have: the runtime holds the
// value and compares it with `==` (a `Set` deduplicates its elements that
// way), so a primitive, an enum, a handle (an object, a class instance, an
// array, a nested collection - identity, like JS), a value union and an
// optional all fit.
bool comparableShape(Shape s) {
    switch (s) {
        case Shape::Number:
        case Shape::String:
        case Shape::Bool:
        case Shape::Native:
        case Shape::Enum:
        case Shape::Array:
        case Shape::Object:
        case Shape::ClassRef:
        case Shape::Collections:
        case Shape::Union:
        case Shape::Optional:
            return true;
        default:
            return false;
    }
}

// The shapes a `PriorityQueue` element can have: the heap's default
// comparator is `a < b`, so an element type with no `<` spelling (an object,
// a class instance, an array, ...) cannot be classified even though a custom
// comparator could order it structurally. (Folded in from the former priority-queue module.)
bool orderedShape(Shape s) {
    return s == Shape::Number || s == Shape::String || s == Shape::Bool ||
           s == Shape::Native;
}

// ----- list item #20: the unobserved-spelling registry ----------------------
//
// Process-global (function-local statics, the same pattern `objectShapeExclude`
// uses) for ONE build invocation: `buildAssembly`/`run` in the driver units
// reset it (see `resetMapOrderRegistry`), scan every unit, and install the
// unobserved complement before any unit is emitted, so every translation unit
// of the build classifies a given `Map<K, V>` identically. Nothing in this
// unit populates it by itself: with no hook installed the registry is empty
// and every spelling keeps `TrackOrder=true` (today's behaviour, byte for
// byte). Codegen emits single-threaded per build, so no locking is needed.
std::unordered_set<std::string>& mapOrderUnobservedRegistry() {
    static std::unordered_set<std::string> registry;
    return registry;
}

// Every concrete `Map<K, V>` spelling classified or scanned in this build,
// whether or not it proved unobserved. The driver hook computes the
// unobserved set as this registry minus the union of observed keys, so the
// scan/classify paths record into it as a side effect.
std::unordered_set<std::string>& mapOrderSeenRegistry() {
    static std::unordered_set<std::string> registry;
    return registry;
}

bool isMapClassType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "Map";
}

// Does `t` mention a type parameter anywhere (a generic spelling can never be
// proved unobserved: its `TrackOrder` decision is per-instantiation, and the
// template body is spelled once for all of them)?
bool typeHasTypeParam(const Type& t) {
    if (t.kind == TypeKind::TypeParam) return true;
    for (const Type& part : t.parts) {
        if (typeHasTypeParam(part)) return true;
    }
    return false;
}

std::string mapOrderKey(const Type& key, const Type& value) {
    return describe(key) + "|" + describe(value);
}

// Every `(K, V)` spelling nested in `t` (including `t` itself and maps nested
// in its parts), keyed by `describe(K) + "|" + describe(V)` -- the same
// rendering `classifyCollections` reads the registry with, so a spelling the
// scan proves unobserved is spelled untracked at emission.
void collectMapOrderKeys(const Type& t, std::unordered_set<std::string>& out) {
    if (isMapClassType(t) && t.parts.size() >= 2) {
        out.insert(mapOrderKey(t.parts[0], t.parts[1]));
    }
    for (const Type& part : t.parts) collectMapOrderKeys(part, out);
}

// The same collection with a generic flag per key (a key whose K or V mentions
// a type parameter): generic spellings are observed by definition.
void collectMapOrderKeysEx(
    const Type& t, std::vector<std::pair<std::string, bool>>& out) {
    if (isMapClassType(t) && t.parts.size() >= 2) {
        out.emplace_back(mapOrderKey(t.parts[0], t.parts[1]),
                         typeHasTypeParam(t.parts[0]) ||
                             typeHasTypeParam(t.parts[1]));
    }
    for (const Type& part : t.parts) collectMapOrderKeysEx(part, out);
}

bool typeContainsMap(const Type& t) {
    std::unordered_set<std::string> keys;
    collectMapOrderKeys(t, keys);
    return !keys.empty();
}

}  // namespace

// True only when the registry *proves* this instantiation's order
// unobservable: a concrete `Map<K, V>` whose key is installed in the
// unobserved registry. Generic spellings, malformed spellings and every
// unregistered key fail closed to tracked. Records the spelling as seen.
// (A regular `detail` function, not anonymous-namespace: `classifyCollections`
// below and `Generator::emitCollectionsNew` both consult it.)
bool mapOrderUnobservedFor(const Type& t) {
    if (!isMapClassType(t) || t.parts.size() < 2) return false;
    const std::string key = mapOrderKey(t.parts[0], t.parts[1]);
    mapOrderSeenRegistry().insert(key);
    if (typeHasTypeParam(t.parts[0]) || typeHasTypeParam(t.parts[1])) {
        return false;
    }
    return mapOrderUnobservedRegistry().count(key) != 0;
}

// The family's C++ mapping (see type_map.h): the whole `std/collections`
// family folds in here. `Map<K, V>` / `LRUCache<K, V>` / `MultiMap<K, V>` /
// `ConcurrentMap<K, V>` -> the runtime handle; `Set<T>` / `Queue<T>` /
// `Stack<T>` / `PriorityQueue<T>` / `RingBuffer<T>` -> their handles;
// `BitSet` carries no type arguments. A hashed key must be a primitive; a
// `PriorityQueue` element must be orderable by the default `<`; every other
// element/value must be a value type the runtime can hold and compare. The
// shape is `Shape::Collections` for every folded-in type (the handle is a
// `Ref<...>`, exactly like `Map`/`Set`).
bool classifyCollections(const Type& t, CppInfo& info) {
    if (t.kind != TypeKind::Class) return false;
    if (t.name == "BitSet") {
        info.shape = Shape::Collections;
        info.representable = true;
        info.cpp = "::cp3::runtime::collections::BitSet";
        return true;
    }
    const bool isMap = t.name == "Map";
    const bool isLru = t.name == "LRUCache";
    const bool isMultiMap = t.name == "MultiMap";
    const bool isConcurrentMap = t.name == "ConcurrentMap";
    const bool isPair =
        isMap || isLru || isMultiMap || isConcurrentMap;
    const bool isSet = t.name == "Set";
    const bool isQueue = t.name == "Queue";
    const bool isStack = t.name == "Stack";
    const bool isPq = t.name == "PriorityQueue";
    const bool isRing = t.name == "RingBuffer";
    if (!isPair && !isSet && !isQueue && !isStack && !isPq && !isRing) {
        return false;
    }
    if (t.parts.empty()) return false;
    const std::string ns = "::cp3::runtime::collections::";
    if (isPair) {
        const CppInfo first = classify(t.parts.front());
        if (!first.representable || !isPrimitiveShape(first.shape)) return false;
        const CppInfo second =
            t.parts.size() >= 2 ? classify(t.parts[1]) : CppInfo{};
        if (!second.representable || !comparableShape(second.shape)) {
            return false;
        }
        const char* handle = isMap ? "Map<" : (isLru ? "LRUCache<"
                                     : (isMultiMap ? "MultiMap<"
                                                   : "ConcurrentMap<"));
        info.shape = Shape::Collections;
        info.representable = true;
        if (isMap && mapOrderUnobservedFor(t)) {
            // List item #20: this instantiation's order was proved
            // unobservable (registry, above), so spell the untracked
            // backing store directly. `KeepOrderCapacity=false` matches the
            // `Map<K, V>` alias default it replaces; `MapData`'s iteration
            // readers static_assert on `TrackOrder`, so a missed proof site
            // is a generated-code compile error, never a wrong order.
            info.cpp = "::cp3::runtime::Ref<::cp3::runtime::collections::"
                       "MapData<" +
                       first.cpp + ", " + second.cpp + ", false, false>>";
        } else {
            info.cpp = ns + handle + first.cpp + ", " + second.cpp + ">";
        }
        return true;
    }
    const CppInfo first = classify(t.parts.front());
    if (!first.representable) return false;
    if (isPq) {
        if (!orderedShape(first.shape)) return false;
        info.shape = Shape::Collections;
        info.representable = true;
        info.cpp = ns + "PriorityQueue<" + first.cpp + ">";
        return true;
    }
    if (isRing) {
        // The ring's storage is a contiguous vector, so any representable
        // element fits (no hashing/comparison is performed).
        info.shape = Shape::Collections;
        info.representable = true;
        info.cpp = ns + "RingBuffer<" + first.cpp + ">";
        return true;
    }
    if (!comparableShape(first.shape)) return false;
    info.shape = Shape::Collections;
    info.representable = true;
    const char* handle = isSet ? "Set<" : (isQueue ? "Queue<" : "Stack<");
    info.cpp = ns + handle + first.cpp + ">";
    return true;
}

namespace {

// ----- list item #20: the order-observability scan --------------------------
//
// `scanMapOrderObservability` (below) walks one checked unit and returns the
// set of `Map<K, V>` spelling keys whose insertion order some code in the
// unit can observe. Everything not returned (and recorded as seen) is what
// the driver hook may install as unobserved. The walk is deliberately
// conservative -- fail closed at every doubt:
//
//   * iteration: `keys`/`values`/`entries`/`forEach` calls on a Map receiver
//     (resolved through sema's node types, with the resolved-binding symbol
//     table as fallback), `for...of`/`for...in` over a Map, and formatting a
//     map (a template interpolation spells it through the `Map<K, V>`
//     `cp3_ts` helper, which an untracked instantiation cannot match);
//   * escape: a map value returned, passed as a call/new argument (which
//     subsumes `structuredClone`, worker payloads and `console.log`), stored
//     into a field/array/object, exported, or read back out of a field or
//     through a call result (`Map.groupBy`/`Object.fromEntries` construct the
//     tracked spelling in code this unit does not own, so a call *result* of
//     Map type is observed here even when the callee body is in the unit);
//   * generics: a spelling mentioning a type parameter is always observed
//     (the template body is spelled once for every instantiation);
//   * uncertainty: an unknown-typed iteration receiver, an unconvertible
//     `Map` type node, or any node kind this walk does not handle marks the
//     whole unit uncertain, and the scan then reports every seen spelling
//     as observed.
//
// The only contexts that do NOT observe are the operations that never read
// the order vector and whose generated text mentions no `Map` spelling: a
// `set`/`get`/`has`/`delete`/`clear` member call on the receiver, a `.size`
// read, `new Map<K, V>()` construction, and plain local rebinding
// (`const n = m`, `n = m`) between locals of the same spelling. A `.size`
// read and the safe calls keep working on the untracked spelling, which is
// exactly the get/set-only trace this optimisation exists for.
enum class MapOrderCtx { Normal, Safe, LocalInit, TypeOnly };

bool isMapIterationMethod(const std::string& property) {
    return property == "keys" || property == "values" ||
           property == "entries" || property == "forEach";
}

bool isMapSafeMethod(const std::string& property) {
    return property == "set" || property == "get" || property == "has" ||
           property == "delete" || property == "clear";
}

bool isMapOrderExprKind(NodeKind kind) {
    switch (kind) {
        case NodeKind::NumberLiteral:
        case NodeKind::StringLiteral:
        case NodeKind::BoolLiteral:
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
        case NodeKind::TemplateLiteral:
        case NodeKind::RegExpLiteral:
        case NodeKind::Identifier:
        case NodeKind::ThisExpr:
        case NodeKind::ArrayLiteral:
        case NodeKind::ObjectLiteral:
        case NodeKind::SpreadElement:
        case NodeKind::WeakExpr:
        case NodeKind::MemberExpr:
        case NodeKind::IndexExpr:
        case NodeKind::CallExpr:
        case NodeKind::NewExpr:
        case NodeKind::UnaryExpr:
        case NodeKind::UpdateExpr:
        case NodeKind::BinaryExpr:
        case NodeKind::LogicalExpr:
        case NodeKind::ConditionalExpr:
        case NodeKind::AssignmentExpr:
        case NodeKind::ArrowFunction:
        case NodeKind::AwaitExpr:
        case NodeKind::RangeExpr:
        case NodeKind::AsExpr:
        case NodeKind::NonNullExpr:
            return true;
        default:
            return false;
    }
}

bool isMapOrderTypeKind(NodeKind kind) {
    switch (kind) {
        case NodeKind::NamedType:
        case NodeKind::UnionType:
        case NodeKind::ArrayType:
        case NodeKind::TupleType:
        case NodeKind::FunctionType:
        case NodeKind::ObjectType:
        case NodeKind::PrefixedType:
        case NodeKind::LiteralType:
        case NodeKind::ParenthesizedType:
        case NodeKind::TypeofType:
        case NodeKind::KeyofType:
        case NodeKind::IndexedAccessType:
            return true;
        default:
            return false;
    }
}

struct MapOrderScanner {
    const SemaResult& sema;
    std::unordered_set<std::string> observed;
    std::unordered_set<std::string> seenLocal;
    bool uncertain = false;

    explicit MapOrderScanner(const SemaResult& result) : sema(result) {}

    // The node's sema type, with the resolved-binding symbol table as the
    // fallback for identifier uses sema did not type directly (a receiver
    // whose spelling was declared but never inferred).
    Type typeOf(const Node& n) const {
        if (const Type* t = sema.typeOf(n.nodeId)) return *t;
        if (n.kind == NodeKind::Identifier) {
            const auto binding = sema.resolvedBindings.find(n.nodeId);
            if (binding != sema.resolvedBindings.end()) {
                const auto symbol = sema.symbols.find(binding->second);
                if (symbol != sema.symbols.end()) return symbol->second.type;
            }
        }
        return Type::unknown();
    }

    void noteSeen(const Type& t) {
        std::unordered_set<std::string> keys;
        collectMapOrderKeys(t, keys);
        for (const std::string& key : keys) {
            seenLocal.insert(key);
            mapOrderSeenRegistry().insert(key);
        }
    }

    void markObserved(const Type& t) {
        noteSeen(t);
        std::unordered_set<std::string> keys;
        collectMapOrderKeys(t, keys);
        observed.insert(keys.begin(), keys.end());
    }

    bool isMapConstruction(const Node& n) const {
        if (n.kind != NodeKind::NewExpr) return false;
        if (isMapClassType(typeOf(n))) return true;
        const auto& created = static_cast<const NewExpr&>(n);
        return created.callee && created.callee->kind == NodeKind::Identifier &&
               static_cast<const Identifier&>(*created.callee).name == "Map";
    }

    template <class PtrList>
    void visitList(const PtrList& list, MapOrderCtx ctx) {
        for (const auto& child : list) {
            if (child) visit(*child, ctx);
        }
    }

    // A type position: record the spelling (annotations alone observe
    // nothing), but a generic `Map<T, U>` spelling is observed by definition
    // and an unconvertible `Map` type node fails the whole proof closed.
    void visitTypeNode(const Node& n) {
        if (n.kind == NodeKind::TypeofType) {
            const auto& tt = static_cast<const TypeofType&>(n);
            if (tt.operand) visit(*tt.operand, MapOrderCtx::Safe);
            return;
        }
        if (const std::optional<Type> converted =
                typeFromTypeNode(static_cast<const TypeNode&>(n))) {
            noteSeen(*converted);
            std::vector<std::pair<std::string, bool>> keys;
            collectMapOrderKeysEx(*converted, keys);
            for (const auto& entry : keys) {
                if (entry.second) observed.insert(entry.first);
            }
        } else if (n.kind == NodeKind::NamedType &&
                   static_cast<const NamedType&>(n).name == "Map") {
            uncertain = true;
        }
        switch (n.kind) {
            case NodeKind::NamedType:
                visitList(static_cast<const NamedType&>(n).typeArgs,
                          MapOrderCtx::TypeOnly);
                break;
            case NodeKind::UnionType:
                visitList(static_cast<const UnionType&>(n).types,
                          MapOrderCtx::TypeOnly);
                break;
            case NodeKind::ArrayType: {
                const auto& at = static_cast<const ArrayType&>(n);
                if (at.element) visit(*at.element, MapOrderCtx::TypeOnly);
                break;
            }
            case NodeKind::TupleType:
                visitList(static_cast<const TupleType&>(n).elements,
                          MapOrderCtx::TypeOnly);
                break;
            case NodeKind::FunctionType: {
                const auto& ft = static_cast<const FunctionType&>(n);
                visitList(ft.typeParams, MapOrderCtx::TypeOnly);
                visitList(ft.params, MapOrderCtx::Normal);
                if (ft.returnType) visit(*ft.returnType, MapOrderCtx::TypeOnly);
                break;
            }
            case NodeKind::ObjectType:
                visitList(static_cast<const ObjectType&>(n).members,
                          MapOrderCtx::Normal);
                break;
            case NodeKind::ParenthesizedType: {
                const auto& pt = static_cast<const ParenthesizedType&>(n);
                if (pt.inner) visit(*pt.inner, MapOrderCtx::TypeOnly);
                break;
            }
            case NodeKind::KeyofType: {
                const auto& kt = static_cast<const KeyofType&>(n);
                if (kt.operand) visit(*kt.operand, MapOrderCtx::TypeOnly);
                break;
            }
            case NodeKind::IndexedAccessType: {
                const auto& it = static_cast<const IndexedAccessType&>(n);
                if (it.object) visit(*it.object, MapOrderCtx::TypeOnly);
                if (it.index) visit(*it.index, MapOrderCtx::TypeOnly);
                break;
            }
            default:
                break;
        }
    }

    void visitFunctionLike(const TypeParamList& typeParams,
                           const ParamList& params, const TypePtr& returnType,
                           const StmtPtr& body) {
        visitList(typeParams, MapOrderCtx::TypeOnly);
        visitList(params, MapOrderCtx::Normal);
        if (returnType) visit(*returnType, MapOrderCtx::TypeOnly);
        if (body) visit(*body, MapOrderCtx::Normal);
    }

    void visit(const Node& n, MapOrderCtx ctx) {
        if (isMapOrderTypeKind(n.kind)) {
            visitTypeNode(n);
            return;
        }
        const Type nodeType = typeOf(n);
        noteSeen(nodeType);
        // The generic rule: a Map-typed expression in an ordinary (escaping)
        // position observes its spelling's order. Safe receivers, `.size`
        // objects, local initialisers/rebinds and type positions arrive
        // under a non-Normal context and skip this. A `new Map<...>()`
        // construction is the spelling site itself, never an observation.
        if (ctx == MapOrderCtx::Normal && isMapOrderExprKind(n.kind) &&
            !isMapConstruction(n)) {
            markObserved(nodeType);
        }
        switch (n.kind) {
            case NodeKind::Program:
                visitList(static_cast<const Program&>(n).body,
                          MapOrderCtx::Normal);
                break;
            case NodeKind::expressionstatement: {
                const auto& es = static_cast<const expressionstatement&>(n);
                if (es.expression) {
                    visit(*es.expression, MapOrderCtx::Normal);
                }
                break;
            }
            case NodeKind::BlockStatement:
                visitList(static_cast<const BlockStatement&>(n).body,
                          MapOrderCtx::Normal);
                break;
            case NodeKind::EmptyStatement:
            case NodeKind::BreakStatement:
            case NodeKind::ContinueStatement:
            case NodeKind::TemplateElement:
            case NodeKind::ImportDeclaration:
            case NodeKind::ImportSpecifier:
            case NodeKind::ExportSpecifier:
            case NodeKind::NumberLiteral:
            case NodeKind::StringLiteral:
            case NodeKind::BoolLiteral:
            case NodeKind::NullLiteral:
            case NodeKind::UndefinedLiteral:
            case NodeKind::RegExpLiteral:
            case NodeKind::Identifier:
            case NodeKind::ThisExpr:
                break;
            case NodeKind::VariableDeclaration:
                visitList(static_cast<const VariableDeclaration&>(n)
                              .declarations,
                          MapOrderCtx::Safe);
                break;
            case NodeKind::VariableDeclarator: {
                const auto& d = static_cast<const VariableDeclarator&>(n);
                if (d.id) visit(*d.id, MapOrderCtx::Safe);
                if (d.type) visit(*d.type, MapOrderCtx::TypeOnly);
                if (d.init) {
                    const bool pattern = !d.id ||
                                         d.id->kind != NodeKind::Identifier;
                    if (pattern) {
                        // Destructuring pulls values (possibly maps) out of
                        // the initialiser: an extraction, hence an escape.
                        markObserved(typeOf(*d.init));
                        visit(*d.init, MapOrderCtx::Normal);
                    } else {
                        visit(*d.init, MapOrderCtx::LocalInit);
                    }
                }
                break;
            }
            case NodeKind::FunctionDeclaration: {
                const auto& f = static_cast<const FunctionDeclaration&>(n);
                visitFunctionLike(f.typeParams, f.params, f.returnType, f.body);
                break;
            }
            case NodeKind::ArrowFunction: {
                const auto& a = static_cast<const ArrowFunction&>(n);
                visitList(a.typeParams, MapOrderCtx::TypeOnly);
                visitList(a.params, MapOrderCtx::Normal);
                if (a.returnType) visit(*a.returnType, MapOrderCtx::TypeOnly);
                // An expression body is an implicit return: an escape.
                if (a.body) visit(*a.body, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::ClassDeclaration: {
                const auto& c = static_cast<const ClassDeclaration&>(n);
                visitList(c.typeParams, MapOrderCtx::TypeOnly);
                if (c.extendsType) visit(*c.extendsType, MapOrderCtx::TypeOnly);
                visitList(c.implementsTypes, MapOrderCtx::TypeOnly);
                if (c.extendsExpr) visit(*c.extendsExpr, MapOrderCtx::Normal);
                visitList(c.decorators, MapOrderCtx::Normal);
                visitList(c.members, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::PropertyDeclaration: {
                const auto& p = static_cast<const PropertyDeclaration&>(n);
                visitList(p.decorators, MapOrderCtx::Normal);
                if (p.key && p.computed) visit(*p.key, MapOrderCtx::Normal);
                if (p.type) visit(*p.type, MapOrderCtx::TypeOnly);
                // A field initialiser stores into the new object: an escape
                // store for any map it holds.
                if (p.initializer) visit(*p.initializer, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::MethodDeclaration: {
                const auto& m = static_cast<const MethodDeclaration&>(n);
                visitList(m.decorators, MapOrderCtx::Normal);
                if (m.key && m.computed) visit(*m.key, MapOrderCtx::Normal);
                visitFunctionLike(m.typeParams, m.params, m.returnType, m.body);
                break;
            }
            case NodeKind::ConstructorDeclaration: {
                const auto& c = static_cast<const ConstructorDeclaration&>(n);
                visitList(c.decorators, MapOrderCtx::Normal);
                visitFunctionLike({}, c.params, {}, c.body);
                break;
            }
            case NodeKind::AccessorDeclaration: {
                const auto& a = static_cast<const AccessorDeclaration&>(n);
                visitList(a.decorators, MapOrderCtx::Normal);
                if (a.key && a.computed) visit(*a.key, MapOrderCtx::Normal);
                visitFunctionLike({}, a.params, a.returnType, a.body);
                break;
            }
            case NodeKind::StaticBlock: {
                const auto& s = static_cast<const StaticBlock&>(n);
                if (s.body) visit(*s.body, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::InterfaceDeclaration: {
                const auto& i = static_cast<const InterfaceDeclaration&>(n);
                visitList(i.typeParams, MapOrderCtx::TypeOnly);
                visitList(i.extendsTypes, MapOrderCtx::TypeOnly);
                visitList(i.members, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::PropertySignature: {
                const auto& p = static_cast<const PropertySignature&>(n);
                if (p.key && p.computed) visit(*p.key, MapOrderCtx::Normal);
                if (p.type) visit(*p.type, MapOrderCtx::TypeOnly);
                break;
            }
            case NodeKind::MethodSignature: {
                const auto& m = static_cast<const MethodSignature&>(n);
                if (m.key && m.computed) visit(*m.key, MapOrderCtx::Normal);
                visitList(m.typeParams, MapOrderCtx::TypeOnly);
                visitList(m.params, MapOrderCtx::Normal);
                if (m.returnType) visit(*m.returnType, MapOrderCtx::TypeOnly);
                break;
            }
            case NodeKind::IndexSignature: {
                const auto& i = static_cast<const IndexSignature&>(n);
                if (i.keyType) visit(*i.keyType, MapOrderCtx::TypeOnly);
                if (i.valueType) visit(*i.valueType, MapOrderCtx::TypeOnly);
                break;
            }
            case NodeKind::TypeAliasDeclaration: {
                const auto& t = static_cast<const TypeAliasDeclaration&>(n);
                visitList(t.typeParams, MapOrderCtx::TypeOnly);
                if (t.type) visit(*t.type, MapOrderCtx::TypeOnly);
                break;
            }
            case NodeKind::EnumDeclaration:
                visitList(static_cast<const EnumDeclaration&>(n).members,
                          MapOrderCtx::Normal);
                break;
            case NodeKind::EnumMember: {
                const auto& e = static_cast<const EnumMember&>(n);
                if (e.initializer) visit(*e.initializer, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::Parameter: {
                const auto& p = static_cast<const Parameter&>(n);
                if (p.name) visit(*p.name, MapOrderCtx::Safe);
                if (p.type) visit(*p.type, MapOrderCtx::TypeOnly);
                if (p.defaultValue) {
                    visit(*p.defaultValue,
                          p.defaultValue->kind == NodeKind::NewExpr
                              ? MapOrderCtx::LocalInit
                              : MapOrderCtx::Normal);
                }
                break;
            }
            case NodeKind::TypeParameter: {
                const auto& t = static_cast<const TypeParameter&>(n);
                if (t.constraint) visit(*t.constraint, MapOrderCtx::TypeOnly);
                if (t.defaultType) visit(*t.defaultType, MapOrderCtx::TypeOnly);
                break;
            }
            case NodeKind::IfStatement: {
                const auto& i = static_cast<const IfStatement&>(n);
                if (i.condition) visit(*i.condition, MapOrderCtx::Normal);
                if (i.thenBranch) visit(*i.thenBranch, MapOrderCtx::Normal);
                if (i.elseBranch) visit(*i.elseBranch, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::WhileStatement: {
                const auto& w = static_cast<const WhileStatement&>(n);
                if (w.condition) visit(*w.condition, MapOrderCtx::Normal);
                if (w.body) visit(*w.body, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::DoWhileStatement: {
                const auto& w = static_cast<const DoWhileStatement&>(n);
                if (w.body) visit(*w.body, MapOrderCtx::Normal);
                if (w.condition) visit(*w.condition, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::ForStatement: {
                const auto& f = static_cast<const ForStatement&>(n);
                if (f.init) visit(*f.init, MapOrderCtx::Normal);
                if (f.condition) visit(*f.condition, MapOrderCtx::Normal);
                if (f.update) visit(*f.update, MapOrderCtx::Normal);
                if (f.body) visit(*f.body, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement: {
                const Node& loop = n;
                const auto* right = loop.kind == NodeKind::ForOfStatement
                                        ? static_cast<const ForOfStatement&>(n)
                                              .right.get()
                                        : static_cast<const ForInStatement&>(n)
                                              .right.get();
                const auto* left = loop.kind == NodeKind::ForOfStatement
                                       ? static_cast<const ForOfStatement&>(n)
                                             .left.get()
                                       : static_cast<const ForInStatement&>(n)
                                             .left.get();
                if (left) visit(*left, MapOrderCtx::Safe);
                if (right) {
                    const Type rightType = typeOf(*right);
                    noteSeen(rightType);
                    if (isMapClassType(rightType)) {
                        // Iterating the map itself observes its order.
                        markObserved(rightType);
                        visit(*right, MapOrderCtx::Safe);
                    } else {
                        visit(*right, MapOrderCtx::Normal);
                    }
                }
                if (n.kind == NodeKind::ForOfStatement) {
                    const auto& f = static_cast<const ForOfStatement&>(n);
                    if (f.body) visit(*f.body, MapOrderCtx::Normal);
                } else {
                    const auto& f = static_cast<const ForInStatement&>(n);
                    if (f.body) visit(*f.body, MapOrderCtx::Normal);
                }
                break;
            }
            case NodeKind::SwitchStatement: {
                const auto& s = static_cast<const SwitchStatement&>(n);
                if (s.discriminant) visit(*s.discriminant, MapOrderCtx::Normal);
                visitList(s.cases, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::SwitchCase: {
                const auto& c = static_cast<const SwitchCase&>(n);
                if (c.test) visit(*c.test, MapOrderCtx::Normal);
                visitList(c.statements, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::ReturnStatement: {
                const auto& r = static_cast<const ReturnStatement&>(n);
                if (r.argument) visit(*r.argument, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::ThrowStatement: {
                const auto& t = static_cast<const ThrowStatement&>(n);
                if (t.argument) visit(*t.argument, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::TryStatement: {
                const auto& t = static_cast<const TryStatement&>(n);
                if (t.tryBlock) visit(*t.tryBlock, MapOrderCtx::Normal);
                if (t.handler) visit(*t.handler, MapOrderCtx::Normal);
                if (t.finallyBlock) visit(*t.finallyBlock, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::CatchClause: {
                const auto& c = static_cast<const CatchClause&>(n);
                if (c.param) visit(*c.param, MapOrderCtx::Safe);
                if (c.body) visit(*c.body, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::LabeledStatement: {
                const auto& l = static_cast<const LabeledStatement&>(n);
                if (l.body) visit(*l.body, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::ExportDeclaration: {
                const auto& e = static_cast<const ExportDeclaration&>(n);
                if (e.declaration) {
                    if (e.declaration->kind ==
                        NodeKind::VariableDeclaration) {
                        // An exported binding escapes the unit by definition:
                        // its spelling is observed even when every in-unit
                        // use is a safe operation.
                        const auto& vd = static_cast<
                            const VariableDeclaration&>(*e.declaration);
                        for (const auto& d : vd.declarations) {
                            if (!d) continue;
                            if (d->init) markObserved(typeOf(*d->init));
                            if (d->id) markObserved(typeOf(*d->id));
                        }
                    }
                    visit(*e.declaration, MapOrderCtx::Normal);
                }
                // Specifier/default exports (`export { m }`,
                // `export default m`) escape identically: an importer may
                // iterate the map. Match specifier locals against sema
                // symbols by name (their bindings may not be declarator
                // ids in this walk's tables).
                for (const auto& spec : e.specifiers) {
                    if (!spec) continue;
                    const std::string& local =
                        spec->local.empty() ? spec->exported : spec->local;
                    for (const auto& [bid, sym] : sema.symbols) {
                        (void)bid;
                        if (sym.name == local) markObserved(sym.type);
                    }
                }
                if (e.defaultExpr) markObserved(typeOf(*e.defaultExpr));
                break;
            }
            case NodeKind::TemplateLiteral:
                visitList(static_cast<const TemplateLiteral&>(n).expressions,
                          MapOrderCtx::Normal);
                break;
            case NodeKind::ArrayLiteral:
                visitList(static_cast<const ArrayLiteral&>(n).elements,
                          MapOrderCtx::Normal);
                break;
            case NodeKind::ObjectLiteral:
                visitList(static_cast<const ObjectLiteral&>(n).properties,
                          MapOrderCtx::Normal);
                break;
            case NodeKind::ObjectProperty: {
                const auto& p = static_cast<const ObjectProperty&>(n);
                if (p.computed && p.key) visit(*p.key, MapOrderCtx::Normal);
                if (p.value) {
                    visit(*p.value, MapOrderCtx::Normal);
                } else if (p.shorthand && p.key) {
                    visit(*p.key, MapOrderCtx::Normal);
                }
                break;
            }
            case NodeKind::SpreadElement: {
                const auto& s = static_cast<const SpreadElement&>(n);
                if (s.argument) visit(*s.argument, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::WeakExpr: {
                const auto& w = static_cast<const WeakExpr&>(n);
                if (w.value) visit(*w.value, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::MemberExpr: {
                const auto& m = static_cast<const MemberExpr&>(n);
                if (m.object) {
                    MapOrderCtx child = MapOrderCtx::Normal;
                    if (ctx == MapOrderCtx::Safe) {
                        child = MapOrderCtx::Safe;
                    } else if (isMapClassType(typeOf(*m.object)) &&
                               m.property == "size") {
                        child = MapOrderCtx::Safe;
                    }
                    visit(*m.object, child);
                }
                break;
            }
            case NodeKind::IndexExpr: {
                const auto& i = static_cast<const IndexExpr&>(n);
                const MapOrderCtx child = ctx == MapOrderCtx::Safe
                                              ? MapOrderCtx::Safe
                                              : MapOrderCtx::Normal;
                if (i.object) visit(*i.object, child);
                if (i.index) visit(*i.index, child);
                break;
            }
            case NodeKind::CallExpr: {
                const auto& c = static_cast<const CallExpr&>(n);
                visitList(c.typeArgs, MapOrderCtx::TypeOnly);
                bool visitedCallee = false;
                if (c.callee &&
                    c.callee->kind == NodeKind::MemberExpr) {
                    const auto& m =
                        static_cast<const MemberExpr&>(*c.callee);
                    if (m.object) {
                        const Type recvType = typeOf(*m.object);
                        if (isMapClassType(recvType)) {
                            const bool iteration =
                                isMapIterationMethod(m.property);
                            const bool safe = isMapSafeMethod(m.property);
                            if (iteration) {
                                markObserved(recvType);
                            } else if (safe && recvType.parts.size() >= 2 &&
                                       (typeHasTypeParam(recvType.parts[0]) ||
                                        typeHasTypeParam(recvType.parts[1]))) {
                                // A generic spelling is observed by
                                // definition, even under a safe operation.
                                markObserved(recvType);
                            }
                            visit(*m.object,
                                  (iteration || safe) ? MapOrderCtx::Safe
                                                      : MapOrderCtx::Normal);
                            visitedCallee = true;
                        } else if (recvType.isUnknown() ||
                                   recvType.isError()) {
                            // An iteration-shaped call on an unresolvable
                            // receiver might iterate a map this proof
                            // cannot key: fail the whole unit closed.
                            if (isMapIterationMethod(m.property)) {
                                uncertain = true;
                            }
                            visit(*m.object, MapOrderCtx::Normal);
                            visitedCallee = true;
                        }
                    }
                }
                if (!visitedCallee && c.callee) {
                    visit(*c.callee, MapOrderCtx::Normal);
                }
                // Every argument escapes to the callee (`structuredClone`,
                // a worker payload, `console.log`, a user function, ...):
                // a map argument's order is the callee's to observe.
                visitList(c.arguments, MapOrderCtx::Normal);
                // A call result of Map type was constructed by code whose
                // spelling this unit does not choose (`Map.groupBy`,
                // `Object.fromEntries`, an imported/package function, a
                // getter): observed, so the tracked spelling is used.
                if (typeContainsMap(nodeType)) markObserved(nodeType);
                break;
            }
            case NodeKind::NewExpr: {
                const auto& created = static_cast<const NewExpr&>(n);
                visitList(created.typeArgs, MapOrderCtx::TypeOnly);
                if (created.callee) visit(*created.callee, MapOrderCtx::Safe);
                visitList(created.arguments, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::UnaryExpr: {
                const auto& u = static_cast<const UnaryExpr&>(n);
                if (u.operand) visit(*u.operand, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::UpdateExpr: {
                const auto& u = static_cast<const UpdateExpr&>(n);
                if (u.operand) visit(*u.operand, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::BinaryExpr: {
                const auto& b = static_cast<const BinaryExpr&>(n);
                if (b.left) visit(*b.left, MapOrderCtx::Normal);
                if (b.right) {
                    // `key in map` is a membership test (the `has` surface),
                    // not an iteration.
                    if (b.op == BinaryOp::In &&
                        isMapClassType(typeOf(*b.right))) {
                        visit(*b.right, MapOrderCtx::Safe);
                    } else {
                        visit(*b.right, MapOrderCtx::Normal);
                    }
                }
                break;
            }
            case NodeKind::LogicalExpr: {
                const auto& l = static_cast<const LogicalExpr&>(n);
                if (l.left) visit(*l.left, MapOrderCtx::Normal);
                if (l.right) visit(*l.right, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::ConditionalExpr: {
                const auto& c = static_cast<const ConditionalExpr&>(n);
                if (c.condition) visit(*c.condition, MapOrderCtx::Normal);
                if (c.whenTrue) visit(*c.whenTrue, MapOrderCtx::Normal);
                if (c.whenFalse) visit(*c.whenFalse, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::AssignmentExpr: {
                const auto& a = static_cast<const AssignmentExpr&>(n);
                if (a.target) visit(*a.target, MapOrderCtx::Safe);
                const bool localRebind =
                    a.op == AssignOp::Assign && a.target &&
                    a.target->kind == NodeKind::Identifier;
                if (a.value) {
                    visit(*a.value, localRebind ? MapOrderCtx::LocalInit
                                                 : MapOrderCtx::Normal);
                }
                break;
            }
            case NodeKind::AwaitExpr: {
                const auto& a = static_cast<const AwaitExpr&>(n);
                if (a.argument) visit(*a.argument, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::RangeExpr: {
                const auto& r = static_cast<const RangeExpr&>(n);
                if (r.start) visit(*r.start, MapOrderCtx::Normal);
                if (r.end) visit(*r.end, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::AsExpr: {
                const auto& a = static_cast<const AsExpr&>(n);
                if (a.expression) visit(*a.expression, MapOrderCtx::Normal);
                if (a.type) visit(*a.type, MapOrderCtx::TypeOnly);
                break;
            }
            case NodeKind::NonNullExpr: {
                const auto& nn = static_cast<const NonNullExpr&>(n);
                if (nn.expression) visit(*nn.expression, MapOrderCtx::Normal);
                break;
            }
            case NodeKind::ArrayPattern: {
                const auto& p = static_cast<const ArrayPattern&>(n);
                visitList(p.elements, MapOrderCtx::Safe);
                if (p.rest) visit(*p.rest, MapOrderCtx::Safe);
                break;
            }
            case NodeKind::ObjectPattern: {
                const auto& p = static_cast<const ObjectPattern&>(n);
                visitList(p.properties, MapOrderCtx::Safe);
                if (p.rest) visit(*p.rest, MapOrderCtx::Safe);
                break;
            }
            case NodeKind::ObjectPatternProperty: {
                const auto& p = static_cast<const ObjectPatternProperty&>(n);
                if (p.computed && p.key) visit(*p.key, MapOrderCtx::Normal);
                if (p.value) visit(*p.value, MapOrderCtx::Safe);
                break;
            }
            case NodeKind::RestElement: {
                const auto& r = static_cast<const RestElement&>(n);
                if (r.argument) visit(*r.argument, MapOrderCtx::Safe);
                break;
            }
            case NodeKind::AssignmentPattern: {
                const auto& p = static_cast<const AssignmentPattern&>(n);
                if (p.left) visit(*p.left, MapOrderCtx::Safe);
                if (p.right) visit(*p.right, MapOrderCtx::Normal);
                break;
            }
            default:
                // A node kind this walk does not handle: fail closed. The
                // scan reports every seen spelling as observed (below), so
                // an unhandled construct can only lose the optimisation.
                uncertain = true;
                break;
        }
    }
};

}  // namespace

// The `Map<K, V>` spellings whose insertion order is observable in `program`
// (list item #20), keyed by `describe(K) + "|" + describe(V)`; generic
// spellings are always in the returned set. Also records every spelling the
// scan sees into the process-global seen registry (`mapOrderSeenSpellings`),
// which the driver hook complements against this set's union over all units
// to install the unobserved registry. Pure with respect to emission: calling
// it changes no generated text (the seen registry only feeds that hook).
std::unordered_set<std::string> scanMapOrderObservability(
    const Program& program, const SemaResult& sema) {
    MapOrderScanner scanner(sema);
    scanner.visit(program, MapOrderCtx::Normal);
    if (scanner.uncertain) {
        scanner.observed.insert(scanner.seenLocal.begin(),
                                scanner.seenLocal.end());
    }
    return scanner.observed;
}

// Installs the proven-unobserved spelling set (the complement computed by the
// driver hook). Empty is the safe default and the pre-hook state.
void setMapOrderUnobservedSpellings(
    const std::unordered_set<std::string>& unobserved) {
    mapOrderUnobservedRegistry() = unobserved;
}

// Every `Map<K, V>` spelling classified or scanned since the last reset.
const std::unordered_set<std::string>& mapOrderSeenSpellings() {
    return mapOrderSeenRegistry();
}

// Clears both registries for a new build invocation (the dev watcher rebuilds
// in one process, so a stale unobserved set must never leak across builds).
void resetMapOrderRegistry() {
    mapOrderSeenRegistry().clear();
    mapOrderUnobservedRegistry().clear();
}

// A content hash of the installed unobserved set (stable across processes for
// the same set, different when the set differs): the fragment-cache key input
// the driver hook mixes into the per-unit source hash, so a fragment emitted
// under one unobserved set is never reused under another.
std::uint64_t mapOrderRegistryVersion() {
    std::vector<std::string> keys(mapOrderUnobservedRegistry().begin(),
                                  mapOrderUnobservedRegistry().end());
    std::sort(keys.begin(), keys.end());
    std::uint64_t hash = 1469598103934665603ull;
    for (const std::string& key : keys) {
        for (const unsigned char c : key) {
            hash ^= c;
            hash *= 1099511628211ull;
        }
        hash ^= static_cast<unsigned char>('\n');
        hash *= 1099511628211ull;
    }
    return hash;
}

}  // namespace detail

using namespace detail;

namespace {

// The canonical label of a `Map` entry tuple, mirrored from
// src/std/collections/sema.cpp. `Set` entries reuse the same label with
// parts `{T, T}`, so the `.length` special case below recognizes both.
constexpr const char* kMapEntryLabel = "$mapEntry";

bool isMapType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "Map";
}

bool isSetType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "Set";
}

bool isLruType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "LRUCache";
}

bool isQueueType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "Queue";
}

bool isStackType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "Stack";
}

bool isPriorityQueueType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "PriorityQueue";
}

bool isRingBufferType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "RingBuffer";
}

bool isBitSetType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "BitSet";
}

bool isMultiMapType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "MultiMap";
}

bool isConcurrentMapType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "ConcurrentMap";
}

// ----- counted-fill reserve at the `set`/`add` site -----------------------
//
// The pre-loop matcher (`emitPushReserveHint`, emit/misc/push_reserve.cpp)
// only fires for a narrow counted-fill shape: the key is the counter
// identifier itself, the step is exactly +1, the body is exactly
// [insert, increment], and the value reads no storage. The map-churn fill
// (`while (i < KEYS) { m.set(i, i * 3 + 1); i = i + 1; }`, and computed-key
// variants such as `m.set(state % 100000, ...)`) therefore gets no reserve
// whenever any of those predicates misses, and the empty map rehashes
// geometrically from the smallest bucket count.
//
// This site-level proof widens the shape without changing what a reserve
// may do. The emitted form is a comma preamble on the insert itself:
//
//   (m->reserveForCountedFill(<remaining trips>), (m)->set(k, v))
//
// The reserve runs only when the insert actually executes, so it needs no
// proof that the loop is entered, that the counter starts anywhere in
// particular, or that no `break` precedes the insert. The runtime is the
// second gate: `reserveForCountedFill` is a no-op unless the collection is
// empty and the count is in [128, cap] (collections.hpp), it swallows
// allocation failure, and capacity is not an observable cp3 value (sizes,
// values, iteration order and aliasing are unchanged; see the header of
// emit/misc/push_reserve.cpp). The remaining-trips estimate can therefore
// over-reserve when keys repeat (distinct keys <= trips). For integer
// remainders a literal divisor also bounds the distinct key count.
//
// Conditions proved here, fail closed at every doubt: the insert is the
// single `set`/`add` site for a plain-identifier receiver inside one
// `while (counter < bound)` (or `<=`) loop; the bound is a literal or a
// resolved numeric const in [128, 2^53]; the counter is an integral
// (native <= 64-bit or `number`) non-cell binding; the loop body block has
// exactly one step statement for the counter (`c = c + K`, `c += K`,
// `c++`, literal K in [1, 2^31]) and no other write to the counter, the
// receiver, or a shadowing declaration of counter/receiver/bound anywhere
// in the body; the key/element is a call-free read expression (storage
// reads allowed) and a `Map` value reads no storage. The fused
// get/set update path (codegen_map.cpp) never reaches this lowering and
// stays unreserved, as do `for` loops, member receivers and cell bindings.

struct CountedFillCtx {
    const Program* program = nullptr;
    const SemaResult* sema = nullptr;
    const std::unordered_map<std::uint32_t, double>* numericConsts = nullptr;
    std::function<std::optional<detail::Binding>(const std::string&)> lookup;
    std::function<Type(const Expr&)> typeOf;
    std::function<std::string(const Expr&)> exprOf;
};

const Identifier* countedFillIdentifier(const Expr* e) {
    if (!e || e->kind != NodeKind::Identifier) return nullptr;
    return static_cast<const Identifier*>(e);
}

// Root identifier of a member/index chain, or nullptr.
const Identifier* countedFillRoot(const Expr* e) {
    while (e) {
        if (e->kind == NodeKind::Identifier) {
            return static_cast<const Identifier*>(e);
        }
        if (e->kind == NodeKind::MemberExpr) {
            e = static_cast<const MemberExpr&>(*e).object.get();
            continue;
        }
        if (e->kind == NodeKind::IndexExpr) {
            e = static_cast<const IndexExpr&>(*e).object.get();
            continue;
        }
        return nullptr;
    }
    return nullptr;
}

// A call-free read: literals, identifiers, operators and conditionals over
// them, plus member/index reads when `allowStorage`. Assignments, updates,
// calls, constructions, `await`, templates and `delete` fail closed.
bool countedFillSimple(const Expr& e, bool allowStorage) {
    switch (e.kind) {
        case NodeKind::NumberLiteral:
        case NodeKind::StringLiteral:
        case NodeKind::BoolLiteral:
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
        case NodeKind::Identifier:
        case NodeKind::ThisExpr:
            return true;
        case NodeKind::MemberExpr: {
            const auto& m = static_cast<const MemberExpr&>(e);
            return allowStorage && !m.optional && m.object &&
                   countedFillSimple(*m.object, allowStorage);
        }
        case NodeKind::IndexExpr: {
            const auto& ix = static_cast<const IndexExpr&>(e);
            return allowStorage && ix.object && ix.index &&
                   countedFillSimple(*ix.object, allowStorage) &&
                   countedFillSimple(*ix.index, allowStorage);
        }
        case NodeKind::BinaryExpr: {
            const auto& b = static_cast<const BinaryExpr&>(e);
            return b.left && b.right &&
                   countedFillSimple(*b.left, allowStorage) &&
                   countedFillSimple(*b.right, allowStorage);
        }
        case NodeKind::LogicalExpr: {
            const auto& l = static_cast<const LogicalExpr&>(e);
            return l.left && l.right &&
                   countedFillSimple(*l.left, allowStorage) &&
                   countedFillSimple(*l.right, allowStorage);
        }
        case NodeKind::UnaryExpr: {
            const auto& u = static_cast<const UnaryExpr&>(e);
            return (allowStorage || u.op != UnaryOp::Delete) && u.operand &&
                   countedFillSimple(*u.operand, allowStorage);
        }
        case NodeKind::ConditionalExpr: {
            const auto& c = static_cast<const ConditionalExpr&>(e);
            return c.condition && c.whenTrue && c.whenFalse &&
                   countedFillSimple(*c.condition, allowStorage) &&
                   countedFillSimple(*c.whenTrue, allowStorage) &&
                   countedFillSimple(*c.whenFalse, allowStorage);
        }
        default:
            return false;
    }
}

bool countedFillIntegralType(const Type& t) {
    if (t.kind == TypeKind::F64) return true;
    if (!isNativeInteger(t)) return false;
    const NativeTypeInfo* info = nativeById(t.name);
    return info && info->bits > 0 && info->bits <= 64;
}

bool countedFillStepLiteral(const Expr* e, std::int64_t& out) {
    if (!e || e->kind != NodeKind::NumberLiteral) return false;
    const double v = static_cast<const NumberLiteral&>(*e).value;
    if (!std::isfinite(v) || std::trunc(v) != v || v < 1.0 ||
        v > 2147483648.0) {
        return false;
    }
    out = static_cast<std::int64_t>(v);
    return true;
}

// `c++`, `c = c + K`, `c = K + c` or `c += K` with a literal step K >= 1.
// On a match `targetNodeId` is the written identifier's node id.
bool countedFillStep(const Expr& e, const std::string& counter,
                     std::int64_t& step, std::uint32_t& targetNodeId) {
    if (e.kind == NodeKind::UpdateExpr) {
        const auto& u = static_cast<const UpdateExpr&>(e);
        const Identifier* target = countedFillIdentifier(u.operand.get());
        if (u.op != UpdateOp::Increment || !target ||
            target->name != counter) {
            return false;
        }
        step = 1;
        targetNodeId = target->nodeId;
        return true;
    }
    if (e.kind != NodeKind::AssignmentExpr) return false;
    const auto& a = static_cast<const AssignmentExpr&>(e);
    const Identifier* target = countedFillIdentifier(a.target.get());
    if (!target || target->name != counter || !a.value) return false;
    if (a.op == AssignOp::Add) {
        if (!countedFillStepLiteral(a.value.get(), step)) return false;
        targetNodeId = target->nodeId;
        return true;
    }
    if (a.op != AssignOp::Assign ||
        a.value->kind != NodeKind::BinaryExpr) {
        return false;
    }
    const auto& sum = static_cast<const BinaryExpr&>(*a.value);
    if (sum.op != BinaryOp::Add || !sum.left || !sum.right) return false;
    const Identifier* lhs = countedFillIdentifier(sum.left.get());
    const Identifier* rhs = countedFillIdentifier(sum.right.get());
    if (lhs && lhs->name == counter) {
        if (!countedFillStepLiteral(sum.right.get(), step)) return false;
    } else if (rhs && rhs->name == counter) {
        if (!countedFillStepLiteral(sum.left.get(), step)) return false;
    } else {
        return false;
    }
    targetNodeId = target->nodeId;
    return true;
}

struct CountedFillWhileCollector final : detail::StructuralWalk {
    std::vector<const WhileStatement*> whiles;
    bool onNode(const Node& n) override {
        if (n.kind == NodeKind::WhileStatement) {
            whiles.push_back(static_cast<const WhileStatement*>(&n));
        }
        return false;
    }
};

struct CountedFillTargetFinder final : detail::StructuralWalk {
    const Node* target = nullptr;
    bool found = false;
    bool onNode(const Node& n) override {
        if (&n == target) {
            found = true;
            return true;
        }
        return false;
    }
};

// One pass over an enclosing loop body: insert sites for the receiver in
// the current frame, writes to the counter/receiver, and shadowing
// declarations of counter/receiver/bound. Writes inside a nested frame do
// not count (the reserve only estimates trips; see the block comment).
struct CountedFillBodyScan final : detail::StructuralWalk {
    const Node* targetNode = nullptr;
    std::string receiver;
    std::string counter;
    std::string bound;
    std::string method;
    int frameDepth = 0;
    bool targetFound = false;
    int targetDepth = -1;
    unsigned sites = 0;
    bool shadowed = false;
    std::vector<std::uint32_t> counterWriteIds;
    std::vector<std::uint32_t> receiverWriteIds;

    bool watched(const std::string& name) const {
        return name == counter || name == receiver ||
               (!bound.empty() && name == bound);
    }

    void enterFrame(const Node&, const ParamList* params) override {
        ++frameDepth;
        if (!params) return;
        for (const auto& p : *params) {
            if (p && p->name && p->name->kind == NodeKind::Identifier &&
                watched(static_cast<const Identifier&>(*p->name).name)) {
                shadowed = true;
            }
        }
    }

    void leaveFrame() override { --frameDepth; }

    void bindNames(const std::vector<std::string>& names, bool) override {
        for (const std::string& name : names) {
            if (watched(name)) shadowed = true;
        }
    }

    void writeIdentifier(const Identifier& id) override {
        if (frameDepth != 0) return;
        if (id.name == counter) {
            counterWriteIds.push_back(id.nodeId);
        } else if (id.name == receiver) {
            receiverWriteIds.push_back(id.nodeId);
        }
    }

    bool onNode(const Node& n) override {
        if (&n == targetNode) {
            targetFound = true;
            targetDepth = frameDepth;
        }
        if (frameDepth != 0) return false;
        if (n.kind == NodeKind::CallExpr) {
            const auto& call = static_cast<const CallExpr&>(n);
            if (call.callee &&
                call.callee->kind == NodeKind::MemberExpr) {
                const auto& mem =
                    static_cast<const MemberExpr&>(*call.callee);
                const Identifier* recv =
                    countedFillIdentifier(mem.object.get());
                if (recv && recv->name == receiver &&
                    mem.property == method) {
                    ++sites;
                }
            }
            return false;
        }
        // member/index writes rooted at a watched name reach no
        // writeIdentifier hook; record a sentinel (node id 0) that can
        // never match the one allowed step write, so the proof rejects.
        const Expr* writeTarget = nullptr;
        if (n.kind == NodeKind::AssignmentExpr) {
            writeTarget = static_cast<const AssignmentExpr&>(n).target.get();
        } else if (n.kind == NodeKind::UpdateExpr) {
            writeTarget = static_cast<const UpdateExpr&>(n).operand.get();
        }
        if (writeTarget &&
            writeTarget->kind != NodeKind::Identifier) {
            const Identifier* root = countedFillRoot(writeTarget);
            if (root && root->name == counter) {
                counterWriteIds.push_back(0);
            } else if (root && root->name == receiver) {
                receiverWriteIds.push_back(0);
            }
        }
        return false;
    }
};

// The remaining-trips count text for a reserve at this insert site, or ""
// when the widened counted-fill proof does not hold (see the block comment
// above). `isMap` selects the `set` shape; otherwise the `add` shape.
std::string countedFillReserveCount(const CountedFillCtx& ctx,
                                    const CallExpr& call,
                                    const MemberExpr& member, bool isMap) {
    if (call.optional || member.optional) return std::string();
    const Identifier* receiver = countedFillIdentifier(member.object.get());
    if (!receiver) return std::string();
    const std::string& receiverName = receiver->name;
    if (isMap) {
        if (call.arguments.size() != 2 || !call.arguments[0] ||
            !call.arguments[1] ||
            call.arguments[0]->kind == NodeKind::SpreadElement ||
            call.arguments[1]->kind == NodeKind::SpreadElement) {
            return std::string();
        }
        if (!countedFillSimple(*call.arguments[0], true) ||
            !countedFillSimple(*call.arguments[1], false)) {
            return std::string();
        }
    } else {
        if (call.arguments.size() != 1 || !call.arguments[0] ||
            call.arguments[0]->kind == NodeKind::SpreadElement) {
            return std::string();
        }
        if (!countedFillSimple(*call.arguments[0], true)) {
            return std::string();
        }
    }
    if (ctx.lookup) {
        const auto binding = ctx.lookup(receiverName);
        if (binding && binding->cell) return std::string();
    }
    if (!ctx.program || !ctx.sema || !ctx.numericConsts || !ctx.typeOf ||
        !ctx.exprOf) {
        return std::string();
    }
    // The deepest enclosing `while` whose body holds this exact call.
    // (Program has no walk case in StructuralWalk, so walk its statements;
    // class bodies are not descended and fail closed there.)
    CountedFillWhileCollector collector;
    for (const auto& stmt : ctx.program->body) {
        if (stmt) collector.walk(*stmt);
    }
    const WhileStatement* loop = nullptr;
    for (const WhileStatement* candidate : collector.whiles) {
        if (!candidate->body) continue;
        CountedFillTargetFinder finder;
        finder.target = &call;
        finder.walk(*candidate->body);
        if (finder.found) loop = candidate;
    }
    if (!loop || !loop->condition ||
        loop->condition->kind != NodeKind::BinaryExpr) {
        return std::string();
    }
    const auto& cond = static_cast<const BinaryExpr&>(*loop->condition);
    if (cond.op != BinaryOp::LessThan &&
        cond.op != BinaryOp::LessThanEqual) {
        return std::string();
    }
    const Identifier* counter = countedFillIdentifier(cond.left.get());
    if (!counter || counter->name == receiverName || !cond.right) {
        return std::string();
    }
    if (ctx.lookup) {
        const auto binding = ctx.lookup(counter->name);
        if (binding && binding->cell) return std::string();
    }
    Type counterType = ctx.typeOf(*counter);
    if (counterType.isUnknown() && ctx.lookup) {
        if (const auto binding = ctx.lookup(counter->name)) {
            counterType = binding->type;
        }
    }
    if (!countedFillIntegralType(counterType)) return std::string();
    // Bound: a literal, or an identifier resolved to a numeric const. The
    // [128, 2^53] window keeps the __int128 cast in `count` below exact for
    // every value the counter can hold at this site (no other counter
    // write survives the body scan).
    std::string boundName;
    const Expr& bound = *cond.right;
    constexpr double kMinBound = 128.0;
    constexpr double kMaxBound = 9007199254740992.0;  // 2^53
    if (bound.kind == NodeKind::NumberLiteral) {
        const double v = static_cast<const NumberLiteral&>(bound).value;
        if (!std::isfinite(v) || std::trunc(v) != v || v < kMinBound ||
            v > kMaxBound) {
            return std::string();
        }
    } else if (bound.kind == NodeKind::Identifier) {
        boundName = static_cast<const Identifier&>(bound).name;
        if (boundName == counter->name || boundName == receiverName) {
            return std::string();
        }
        const auto resolved = ctx.sema->resolvedBindings.find(bound.nodeId);
        if (resolved == ctx.sema->resolvedBindings.end()) {
            return std::string();
        }
        const auto constant = ctx.numericConsts->find(resolved->second);
        if (constant == ctx.numericConsts->end() ||
            !std::isfinite(constant->second) ||
            constant->second < kMinBound ||
            constant->second > kMaxBound) {
            return std::string();
        }
        Type boundType = ctx.typeOf(bound);
        if (boundType.isUnknown() && ctx.lookup) {
            if (const auto binding = ctx.lookup(boundName)) {
                boundType = binding->type;
            }
        }
        if (!countedFillIntegralType(boundType)) return std::string();
        if (ctx.lookup) {
            const auto binding = ctx.lookup(boundName);
            if (binding && binding->cell) return std::string();
        }
    } else {
        return std::string();
    }
    if (!loop->body || loop->body->kind != NodeKind::BlockStatement) {
        return std::string();
    }
    const auto& block = static_cast<const BlockStatement&>(*loop->body);
    unsigned increments = 0;
    std::int64_t step = 1;
    std::uint32_t stepTargetId = 0;
    for (const auto& stmt : block.body) {
        if (!stmt || stmt->kind != NodeKind::expressionstatement) continue;
        const auto& es = static_cast<const expressionstatement&>(*stmt);
        if (!es.expression) continue;
        if (countedFillStep(*es.expression, counter->name, step,
                            stepTargetId)) {
            ++increments;
        }
    }
    if (increments != 1) return std::string();
    CountedFillBodyScan scan;
    scan.targetNode = &call;
    scan.receiver = receiverName;
    scan.counter = counter->name;
    scan.bound = boundName;
    scan.method = isMap ? "set" : "add";
    scan.walk(*loop->body);
    if (!scan.targetFound || scan.targetDepth != 0 || scan.shadowed ||
        scan.sites != 1 || !scan.receiverWriteIds.empty() ||
        scan.counterWriteIds.size() != 1 ||
        scan.counterWriteIds.front() != stepTargetId) {
        return std::string();
    }
    const std::string boundText = ctx.exprOf(bound);
    const std::string counterText = ctx.exprOf(*counter);
    if (boundText.empty() || counterText.empty()) return std::string();
    const std::string trips = "(static_cast<__int128>(" + boundText +
                              ") - static_cast<__int128>(" + counterText +
                              "))";
    if (step == 1) {
        return cond.op == BinaryOp::LessThanEqual ? "(" + trips + " + 1)"
                                                  : trips;
    }
    if (cond.op == BinaryOp::LessThanEqual) {
        return "((" + trips + " / " + std::to_string(step) + ") + 1)";
    }
    return "((" + trips + " + " + std::to_string(step - 1) + ") / " +
           std::to_string(step) + ")";
}

// The diagnostic for a folded-in type the runtime cannot hold.
std::string collectionsSingleTypeMessage(const std::string& kind,
                                         const Type& t) {
    std::string needsArgs;
    if (kind == "PriorityQueue") {
        needsArgs = "type mismatch: 'PriorityQueue' needs its type argument (e.g. "
                    "`new PriorityQueue<number>()`)";
    } else if (kind == "RingBuffer") {
        needsArgs = "type mismatch: 'RingBuffer' needs its type argument (e.g. "
                    "`new RingBuffer<number>(16)`)";
    } else {
        needsArgs = "type mismatch: '" + kind +
                    "' needs its type argument (e.g. `new " + kind +
                    "<number>()`)";
    }
    if (t.parts.empty()) return needsArgs;
    const CppInfo first = classify(t.parts.front());
    if (!first.representable) {
        // An unknown type argument is a missing one.
        if (t.parts.front().isUnknown()) return needsArgs;
        return "type mismatch: the element type of a " + kind + " is not known";
    }
    if (kind == "PriorityQueue") {
        return "type mismatch: a PriorityQueue's element must be a number, a "
               "string, a boolean or a native numeric value (the default "
               "comparator orders it with `<`)";
    }
    if (kind == "RingBuffer") {
        return "type mismatch: the element type of a RingBuffer is not known";
    }
    return "type mismatch: a " + kind +
           "'s element must be a number, a string, a boolean, an object, a "
           "class instance or an array";
}

// The sole callback argument of `forEach` when it is an arrow (the only form
// with parameter types to thread through `emitArrow`).
const ArrowFunction* arrowCallback(const CallExpr& c) {
    if (c.arguments.size() != 1 || !c.arguments.front()) return nullptr;
    const Expr* arg = c.arguments.front().get();
    if (arg->kind != NodeKind::ArrowFunction) return nullptr;
    return static_cast<const ArrowFunction*>(arg);
}

// The diagnostic for a `Map`/`Set`/`LRUCache` type the runtime cannot hold:
// the key is hashed (a primitive only), the value (and a Set's element) is a
// value type the runtime can compare.
std::string collectionsTypeMessage(const Type& t) {
    const bool isMap = isMapType(t);
    if (isMultiMapType(t) || isConcurrentMapType(t)) {
        const std::string kind =
            isMultiMapType(t) ? "MultiMap" : "ConcurrentMap";
        const std::string mmNeedsArgs =
            "type mismatch: '" + kind +
            "' needs its type arguments (e.g. `new " + kind +
            "<string, number>()`)";
        if (t.parts.empty()) return mmNeedsArgs;
        const CppInfo mmFirst = classify(t.parts.front());
        if (!mmFirst.representable) {
            if (t.parts.front().isUnknown()) return mmNeedsArgs;
            return "type mismatch: the key type of a " + kind + " is not known";
        }
        if (!isPrimitiveShape(mmFirst.shape)) {
            return "type mismatch: a " + kind +
                   "'s key must be a number, a string or a boolean (the "
                   "runtime hashes it)";
        }
        if (t.parts.size() < 2) return mmNeedsArgs;
        const CppInfo mmSecond = classify(t.parts[1]);
        if (!mmSecond.representable) {
            if (t.parts[1].isUnknown()) return mmNeedsArgs;
            return "type mismatch: the value type of a " + kind + " is not known";
        }
        if (!comparableShape(mmSecond.shape)) {
            return "type mismatch: a " + kind +
                   "'s value must be a number, a string, a boolean, an "
                   "object, a class instance or an array";
        }
        return mmNeedsArgs;
    }
    const bool isLru = isLruType(t);
    const std::string kind =
        isMap ? "Map" : (isLru ? "LRUCache" : "Set");
    const std::string needsArgs =
        "type mismatch: '" + kind +
        "' needs its type arguments (e.g. `new " +
        (isLru ? "LRUCache<string, number>" : "Map<string, number>") + "()`)";
    if (t.parts.empty()) return needsArgs;
    const CppInfo first = classify(t.parts.front());
    if (!first.representable) {
        // An unknown type argument is a missing one.
        if (t.parts.front().isUnknown()) return needsArgs;
        return "type mismatch: the " + std::string((isMap || isLru) ? "key" : "element") +
               " type of a " + kind + " is not known";
    }
    if (isMap || isLru) {
        if (!isPrimitiveShape(first.shape)) {
            return "type mismatch: a " + kind + "'s key must be a number, a string or "
                   "a boolean (the runtime hashes it)";
        }
        if (t.parts.size() < 2) return needsArgs;
        const CppInfo second = classify(t.parts[1]);
        if (!second.representable) {
            if (t.parts[1].isUnknown()) return needsArgs;
            return "type mismatch: the value type of a " + kind + " is not known";
        }
        if (!comparableShape(second.shape)) {
            return "type mismatch: a " + kind +
                   "'s value must be a number, a string, a boolean, an object, a class instance "
                   "or an array";
        }
        return std::string();
    }
    return "type mismatch: a " +
           std::string("Set's element") +
           " must be a number, a string, a boolean, an object, a class instance "
           "or an array";
}

}  // namespace

// The `forEach` callback. The runtime calls the callback with the value (and,
// for a `Map`, the key), so the callback's own signature has to fit: JS allows
// a callback with fewer parameters, and only the ones it declares are passed.
// An inline arrow takes the collection's own types as its parameters; any
// other callback (a named function, a function-valued binding) is adapted, and
// a declared parameter whose type does not match the value the runtime passes
// is a type error. `expected` is the collection's parameter list, in call
// order (`(value, key)` for a `Map`, `(value)` for a `Set`).
std::string Generator::collectionsForEachCallback(
    const CallExpr& c, const std::vector<std::string>& expected) {
    if (c.arguments.size() != 1 || !c.arguments.front()) {
        reportCodegenError(c, diagcode::kArityMismatch,
                           "arity mismatch: forEach takes exactly one callback");
        return std::string();
    }
    const Expr& arg = *c.arguments.front();
    const ArrowFunction* arrow = arrowCallback(c);
    const Type fnType = effectiveType(arg);
    if (arrow == nullptr && fnType.kind != TypeKind::Function) {
        reportTypeError(arg, "type mismatch: the forEach callback must be a function");
        return std::string();
    }
    // A function type's parts are the parameters, then the return type.
    const std::size_t arity =
        fnType.kind == TypeKind::Function && !fnType.parts.empty()
            ? fnType.parts.size() - 1
            : (arrow != nullptr ? arrow->params.size() : 0);
    if (arity > expected.size()) {
        reportCodegenError(c, diagcode::kArityMismatch,
                           "arity mismatch: the forEach callback takes at most " +
                               std::to_string(expected.size()) +
                               " argument(s), got " + std::to_string(arity));
        return std::string();
    }
    for (std::size_t i = 0;
         i < arity && fnType.kind == TypeKind::Function; ++i) {
        const CppInfo actual = classify(fnType.parts[i]);
        // An untyped parameter fits any value, so only a typed one is checked.
        if (!actual.representable) continue;
        if (actual.cpp != expected[i]) {
            reportTypeError(arg,
                            "type mismatch: the forEach callback's parameter " +
                                std::to_string(i + 1) +
                                " does not match the value the collection passes");
            return std::string();
        }
    }
    const std::string callback =
        arrow != nullptr ? emitArrow(*arrow, expected) : expr(arg);
    if (arrow != nullptr && arity == expected.size()) {
        // The arrow's own parameters are the collection's: the runtime can
        // call it directly.
        return callback;
    }
    // The adapter: the collection's parameter types, and only the parameters
    // the callback declares. The callback value is evaluated once (an
    // init-capture), exactly like the JS argument.
    std::string params;
    std::string call;
    for (std::size_t i = 0; i < expected.size(); ++i) {
        if (i != 0) params += ", ";
        params += expected[i] + " cp3_value" + std::to_string(i);
    }
    for (std::size_t i = 0; i < arity; ++i) {
        if (i != 0) call += ", ";
        call += "cp3_value" + std::to_string(i);
    }
    return "[cp3_cb = (" + callback + ")](" + params + ") { cp3_cb(" + call + "); }";
}

// `new Map<string, number>()` / `new Set<number>()` / `new Queue<number>()` /
// `new Stack<number>()` / `new PriorityQueue<number>(cmp?)` /
// `new RingBuffer<number>(16)` / `new BitSet(size?)` /
// `new MultiMap<string, number>()` / `new ConcurrentMap<string, number>()`.
// The folded-in families' lowering was merged from the former queue/stack,
// priority-queue, ring-buffer, bitset, multimap and concurrent-map modules;
// `needsCollections_` is the only include flag (the unified header). The `PriorityQueue` comparator, when present, is an
// arrow or a function-typed value validated inline (it cannot be a separate
// `Generator` method without a declaration in generator.h).
std::string Generator::emitCollectionsNew(const NewExpr& n) {
    const Type t = effectiveType(n);
    const bool isPairNew =
        isMapType(t) || isLruType(t) || isMultiMapType(t) ||
        isConcurrentMapType(t);
    const bool isSingleNew = isSetType(t) || isQueueType(t) ||
                             isStackType(t) || isPriorityQueueType(t) ||
                             isRingBufferType(t);
    if (!isPairNew && !isSingleNew && !isBitSetType(t)) {
        return std::string();
    }
    if (isBitSetType(t)) {
        if (n.arguments.size() > 1) {
            reportCodegenError(n, diagcode::kArityMismatch,
                               "arity mismatch: BitSet's constructor takes 0 or "
                               "1 argument (optional size in bits), got " +
                                   std::to_string(n.arguments.size()));
            return "0.0";
        }
        needsCollections_ = true;
        if (n.arguments.empty() || !n.arguments.front()) {
            return "::cp3::runtime::collections::makeBitSet()";
        }
        return std::string("::cp3::runtime::collections::makeBitSet(") +
               "static_cast<std::uint64_t>(" +
               expr(*n.arguments.front()) + "))";
    }
    const CppInfo ci = classify(t);
    if (!ci.representable || t.parts.empty()) {
        if (isSetType(t) || isMapType(t) || isLruType(t) ||
            isMultiMapType(t) || isConcurrentMapType(t)) {
            reportTypeError(n, collectionsTypeMessage(t));
        } else {
            reportTypeError(n, collectionsSingleTypeMessage(t.name, t));
        }
        return "0.0";
    }
    needsCollections_ = true;
    std::string elems = classify(t.parts.front()).cpp;
    if (isPairNew && t.parts.size() >= 2) {
        elems += ", " + classify(t.parts[1]).cpp;
    }
    // List item #20: an untracked `Map` spelling (see `classifyCollections`)
    // must be constructed through the untracked factory, or the returned
    // tracked handle will not convert to the declared untracked type.
    const std::string mapTrackSuffix =
        (isMapType(t) && mapOrderUnobservedFor(t)) ? ", false, false" : "";
    if (isLruType(t)) {
        if (n.arguments.size() != 1 || !n.arguments.front()) {
            reportCodegenError(
                n, diagcode::kArityMismatch,
                "arity mismatch: LRUCache's constructor takes exactly one "
                "argument (capacity)");
            return "0.0";
        }
        return "::cp3::runtime::collections::makeLRU<" + elems + ">(static_cast<std::uint64_t>(" +
               expr(*n.arguments.front()) + "))";
    }
    if (isRingBufferType(t)) {
        if (n.arguments.size() != 1 || !n.arguments.front()) {
            reportCodegenError(
                n, diagcode::kArityMismatch,
                "arity mismatch: RingBuffer's constructor takes exactly one "
                "argument (capacity)");
            return "0.0";
        }
        return "::cp3::runtime::collections::makeRingBuffer<" + elems +
               ">(static_cast<std::uint64_t>(" +
               expr(*n.arguments.front()) + "))";
    }
    if (isPriorityQueueType(t)) {
        if (n.arguments.size() > 1) {
            reportCodegenError(n, diagcode::kArityMismatch,
                               "arity mismatch: PriorityQueue's constructor "
                               "takes at most one argument (comparator)");
            return "0.0";
        }
        if (n.arguments.empty() || !n.arguments.front()) {
            return "::cp3::runtime::collections::makePriorityQueue<" + elems + ">()";
        }
        // The constructor comparator (folded in from the former priority-queue module): an
        // inline arrow takes the element type for both parameters; any other
        // callable (a named function, a function-valued binding) is emitted
        // as-is and its declared parameter types must match the element the
        // heap compares.
        const std::string elemCpp = classify(t.parts.front()).cpp;
        const Expr& arg = *n.arguments.front();
        std::string cmp;
        if (arg.kind == NodeKind::ArrowFunction) {
            cmp = emitArrow(static_cast<const ArrowFunction&>(arg),
                            {elemCpp, elemCpp});
        } else {
            const Type fnType = effectiveType(arg);
            if (fnType.kind == TypeKind::Function) {
                const std::size_t arity =
                    fnType.parts.empty() ? 0 : fnType.parts.size() - 1;
                if (arity > 2) {
                    reportCodegenError(
                        n, diagcode::kArityMismatch,
                        "arity mismatch: the PriorityQueue comparator takes "
                        "at most 2 arguments (a, b), got " +
                            std::to_string(arity));
                    return "0.0";
                }
                for (std::size_t i = 0; i < arity; ++i) {
                    const CppInfo actual = classify(fnType.parts[i]);
                    if (!actual.representable) continue;
                    if (actual.cpp != elemCpp) {
                        reportTypeError(arg,
                                        "type mismatch: the PriorityQueue "
                                        "comparator's parameter " +
                                            std::to_string(i + 1) +
                                            " does not match the queue's "
                                            "element type");
                        return "0.0";
                    }
                }
                if (!fnType.parts.empty()) {
                    const Type ret = fnType.parts.back();
                    if (ret.kind != TypeKind::Boolean) {
                        const CppInfo rc = classify(ret);
                        if (rc.representable && rc.cpp != "bool") {
                            reportTypeError(arg,
                                            "type mismatch: the "
                                            "PriorityQueue comparator must "
                                            "return boolean (true when its "
                                            "first argument outranks its "
                                            "second)");
                            return "0.0";
                        }
                    }
                }
            } else if (!fnType.isUnknown() &&
                       fnType.kind != TypeKind::Unknown) {
                reportTypeError(arg,
                                "type mismatch: the PriorityQueue comparator "
                                "must be a function (a, b) => boolean");
                return "0.0";
            }
            cmp = expr(arg);
        }
        return "::cp3::runtime::collections::makePriorityQueue<" + elemCpp +
               ">(" + cmp + ")";
    }
    if (isQueueType(t) || isStackType(t) || isMultiMapType(t) ||
        isConcurrentMapType(t)) {
        if (!n.arguments.empty()) {
            const std::string kind =
                isQueueType(t)     ? "Queue"
                : isStackType(t)   ? "Stack"
                : isMultiMapType(t) ? "MultiMap"
                                    : "ConcurrentMap";
            reportCodegenError(n, diagcode::kArityMismatch,
                               "arity mismatch: " + kind +
                                   "'s constructor takes no arguments, got " +
                                   std::to_string(n.arguments.size()));
            return "0.0";
        }
        const std::string make =
            isQueueType(t) ? "makeQueue"
            : isStackType(t) ? "makeStack"
            : isMultiMapType(t) ? "makeMultiMap"
                                : "makeConcurrentMap";
        return "::cp3::runtime::collections::" + make + "<" + elems + ">()";
    }
    if (!n.arguments.empty() && n.arguments.front()) {
        // The from-iterable form: `new Set<T>(elements)` / `new
        // Map<K, V>(entries)`. `std::get` reads a pair (the runtime's
        // `entries()` spelling) and a tuple (an array-literal of entry
        // pairs) alike, so one loop covers both sources.
        needsCollections_ = true;
        needsTuple_ = true;
        const std::string arg = expr(*n.arguments.front());
        if (isMapType(t)) {
            return "([&]{ auto cp3_m = ::cp3::runtime::collections::makeMap<" +
                   elems + mapTrackSuffix + ">(); const auto cp3_entries = (" + arg +
                   "); for (const auto& cp3_e : *cp3_entries) " +
                   "cp3_m->set(std::get<0>(cp3_e), std::get<1>(cp3_e)); "
                   "return cp3_m; }())";
        }
        return "::cp3::runtime::collections::makeSetFromArray<" +
               classify(t.parts.front()).cpp + ">(" + arg + ")";
    }
    return "::cp3::runtime::collections::" +
           std::string(isMapType(t) ? "makeMap" : "makeSet") + "<" + elems +
           (isMapType(t) ? mapTrackSuffix : std::string()) + ">()";
}

// The member-call dispatcher (`m.set(...)`, `s.add(...)`, the `forEach`
// callback forms).
std::string Generator::emitCollectionsMemberCall(const CallExpr& c,
                                                 const MemberExpr& m) {
    if (!m.object) return std::string();
    // The `Map.groupBy(list, callback)` static: the receiver is the class
    // name itself, so it is dispatched before the instance surface.
    if (m.property == "groupBy" && m.object->kind == NodeKind::Identifier &&
        static_cast<Identifier&>(*m.object).name == "Map" &&
        !lookup("Map")) {
        needsCollections_ = true;
        const Type ret = effectiveType(c);
        if (!isMapType(ret) || ret.parts.size() < 2) {
            reportTypeError(c, "type mismatch: Map.groupBy needs an array and "
                               "a key callback");
            return "0.0";
        }
        const Type itemsType = ret.parts[1].kind == TypeKind::Array
                                   ? ret.parts[1]
                                   : Type::unknown();
        const Type elem = arrayElemOf(itemsType);
        const CppInfo ec = classify(elem);
        const CppInfo kc =
            ret.parts.empty() ? CppInfo{} : classify(ret.parts.front());
        if (!ec.representable || !kc.representable ||
            !isPrimitiveShape(kc.shape) ||
            c.arguments.size() != 2 || !c.arguments.front() ||
            !c.arguments[1]) {
            reportTypeError(c, "type mismatch: Map.groupBy needs an array and "
                               "a key callback");
            return "0.0";
        }
        const Expr& items = *c.arguments.front();
        const Expr& cb = *c.arguments[1];
        // The JS callback context is (item, index, array), matching sema's
        // context {elem, number, elem[]}. The runtime now passes all three
        // (see groupBy in collections.hpp); previously only two were passed
        // and only two were typed here, so a callback declaring the array
        // parameter lowered to a generic lambda parameter with no argument.
        const std::string arrayCpp = "::cp3::runtime::Array<" + ec.cpp + ">";
        std::string callback;
        if (cb.kind == NodeKind::ArrowFunction) {
            callback = emitArrow(static_cast<const ArrowFunction&>(cb),
                                 {ec.cpp, "double", arrayCpp});
        } else {
            const Type fnType = effectiveType(cb);
            if (fnType.kind == TypeKind::Function && !fnType.parts.empty()) {
                const std::size_t arity =
                    fnType.parts.size() > 1 ? fnType.parts.size() - 1 : 0;
                if (arity > 3) {
                    reportTypeError(
                        cb, "type mismatch: the Map.groupBy callback takes at most "
                            "3 argument(s), got " +
                                std::to_string(arity));
                    return "0.0";
                }
                // Adapt a named function / function-typed binding (which may
                // declare any prefix of (item, index, array), e.g.
                // `(string) => string`) to the runtime's 3-argument call, as
                // collectionsForEachCallback does for forEach.
                const std::string fnText = expr(cb);
                std::string call;
                for (std::size_t i = 0; i < arity; ++i) {
                    if (i != 0) call += ", ";
                    call += "cp3_value" + std::to_string(i);
                }
                callback = "[cp3_cb = (" + fnText + ")](" + ec.cpp +
                           " cp3_value0, double cp3_value1, " + arrayCpp +
                           " cp3_value2) -> " + kc.cpp + " { return cp3_cb(" +
                           call + "); }";
            } else {
                callback = expr(cb);
            }
        }
        return "::cp3::runtime::collections::groupBy<" + kc.cpp + ", " +
               ec.cpp + ">(" + expr(items) + ", " + callback + ")";
    }
    const Type recv = effectiveType(*m.object);
    const bool isMap = isMapType(recv);
    const bool isLru = isLruType(recv);
    const bool isPairCall =
        isMultiMapType(recv) || isConcurrentMapType(recv);
    const bool isSingleCall =
        isQueueType(recv) || isStackType(recv) || isPriorityQueueType(recv) ||
        isRingBufferType(recv) || isBitSetType(recv);
    if (!isMap && !isLru && !isPairCall && !isSingleCall &&
        !isSetType(recv)) {
        return std::string();
    }
    if (!classify(recv).representable) {
        if (isQueueType(recv) || isStackType(recv) ||
            isPriorityQueueType(recv) || isRingBufferType(recv)) {
            reportTypeError(c, collectionsSingleTypeMessage(recv.name, recv));
        } else {
            reportTypeError(c, collectionsTypeMessage(recv));
        }
        return "0.0";
    }
    needsCollections_ = true;
    const std::string obj = "(" + expr(*m.object) + ")";
    const std::string& prop = m.property;
    const auto args = [&]() {
        std::string out;
        // Only methods whose arguments follow the key/value type parameters.
        const bool keyed =
            ((isMap || isLru) && (prop == "set" || prop == "get" ||
                                  prop == "has" || prop == "delete")) ||
            (isSetType(recv) && (prop == "add" || prop == "has" || prop == "delete"));
        for (const std::string& a : emitPlainArgs(c, keyed ? &recv.parts : nullptr)) {
            if (!out.empty()) out += ", ";
            out += a;
        }
        return out;
    };
    // Counted-fill reserve preamble for a `Map.set` / `Set.add` site (see
    // the proof block above `countedFillReserveCount`): only when the
    // widened counted-loop proof holds for this exact call. In the
    // generated code the reserve runs before the insert's own argument
    // evaluation; capacity is unobservable and the runtime no-ops on a
    // non-empty collection, so that order cannot be observed.
    CountedFillCtx countedFillCtx;
    countedFillCtx.program = currentProgram_;
    countedFillCtx.sema = &sema_;
    countedFillCtx.numericConsts = &numericConstBindings_;
    countedFillCtx.lookup = [this](const std::string& name) {
        return lookup(name);
    };
    countedFillCtx.typeOf = [this](const Expr& e) {
        return effectiveType(e);
    };
    countedFillCtx.exprOf = [this](const Expr& e) { return expr(e); };
    const auto withCountedFillReserve =
        [&](const std::string& callText, bool mapSite) -> std::string {
        std::string count =
            countedFillReserveCount(countedFillCtx, c, m, mapSite);
        if (count.empty()) return callText;
        // A signed dividend may produce negative remainders. Use the full
        // [-d+1,d-1] domain unless the source type proves non-negativity.
        // Do not re-evaluate either operand or change the insert expression.
        if (c.arguments.front()->kind == NodeKind::BinaryExpr) {
            const auto& key = static_cast<const BinaryExpr&>(*c.arguments.front());
            std::int64_t divisor = 0;
            if (key.op == BinaryOp::Modulo && key.left &&
                countedFillStepLiteral(key.right.get(), divisor)) {
                const Type left = effectiveType(*key.left);
                const auto* integer = isNativeInteger(left) ? nativeById(left.name) : nullptr;
                if (integer) {
                    const auto domain = integer->isSigned ? 2 * divisor - 1 : divisor;
                    if (domain < 128) return callText;
                    count = "(std::min<__int128>)(" + count + ", " +
                            std::to_string(domain) + ")";
                }
            }
        }
        const Identifier* receiverId =
            countedFillIdentifier(m.object.get());
        if (!receiverId) return callText;
        const std::string receiverText = expr(*receiverId);
        if (receiverText.empty()) return callText;
        return "(" + receiverText + "->reserveForCountedFill(" + count +
               "), " + callText + ")";
    };
    // A `slice`/`substring` probe argument on a string-keyed Map/Set:
    // emit the borrowed `sliceView`/`substringView` range text instead of
    // the owning call, and let the heterogeneous `string_view` probe
    // overloads in collections.hpp hash/compare it in place. The lifetime
    // proof mirrors strings::codegen: the slice arguments are evaluated
    // before the view is formed, the view is consumed by the probe inside
    // this one call (a `get` copies the value out there), and no user code
    // runs in between. The map receiver is restricted to a plain
    // identifier - an identifier already names a live lvalue, so reading
    // it cannot invalidate the borrowed source string - and optional
    // chaining is excluded because it would make the evaluation
    // conditional. Anything else keeps the ordinary owning form.
    const auto borrowedProbe = [&]() -> std::string {
        if (c.optional || m.optional) return std::string();
        if (!isMap && !isSetType(recv)) return std::string();
        if (!m.object || m.object->kind != NodeKind::Identifier) {
            return std::string();
        }
        if (c.arguments.size() != 1 || !c.arguments.front()) {
            return std::string();
        }
        if (recv.parts.empty() ||
            classify(recv.parts.front()).cpp != "std::string") {
            return std::string();
        }
        return emitBorrowedStringRange(*c.arguments.front());
    };
    if (isPairCall) {
        // `MultiMap` (add/get/has/delete/clear) and `ConcurrentMap`
        // (set/get/has/delete): the `delete` -> `remove` keyword rename
        // matches Map/Set.
        if (prop == "add") return obj + "->add(" + args() + ")";
        if (prop == "set") return obj + "->set(" + args() + ")";
        if (prop == "get") return obj + "->get(" + args() + ")";
        if (prop == "has") return obj + "->has(" + args() + ")";
        if (prop == "delete") return obj + "->remove(" + args() + ")";
        if (prop == "clear") return obj + "->clear()";
        return std::string();
    }
    if (isSingleCall) {
        if (isBitSetType(recv)) {
            // The index narrows through the exact `uint64_t` width; a
            // TypeScript `number` argument narrows here, exactly like the
            // LRUCache capacity. `and`/`or`/`xor` lower to
            // `andSet`/`orSet`/`xorSet` (C++ alternative tokens cannot name
            // a member), matching `union` -> `unionSet` for Set.
            const auto narrow = [](const std::string& arg) {
                return "static_cast<std::uint64_t>(" + arg + ")";
            };
            if (prop == "set" || prop == "get" || prop == "clear") {
                if (c.arguments.size() != 1 || !c.arguments.front()) {
                    reportCodegenError(c, diagcode::kArityMismatch,
                                       "arity mismatch: " + prop +
                                           " takes exactly one argument (the "
                                           "bit index)");
                    return "0.0";
                }
                return obj + "->" + prop + "(" +
                       narrow(expr(*c.arguments.front())) + ")";
            }
            if (prop == "count") {
                if (!c.arguments.empty()) {
                    reportCodegenError(c, diagcode::kArityMismatch,
                                       "arity mismatch: count takes no "
                                       "arguments, got " +
                                           std::to_string(c.arguments.size()));
                    return "0.0";
                }
                const std::string call = obj + "->count()";
                return call;
            }
            const char* runtimeName = nullptr;
            if (prop == "and") runtimeName = "andSet";
            else if (prop == "or") runtimeName = "orSet";
            else if (prop == "xor") runtimeName = "xorSet";
            if (runtimeName != nullptr) {
                if (c.arguments.size() != 1 || !c.arguments.front()) {
                    reportCodegenError(c, diagcode::kArityMismatch,
                                       "arity mismatch: " + prop +
                                           " takes exactly one argument (the "
                                           "other set)");
                    return "0.0";
                }
                return obj + "->" + runtimeName + "(" + args() + ")";
            }
            return std::string();
        }
        // `Queue` (enqueue/dequeue/peek/clear/isEmpty), `Stack`
        // (push/pop/peek/clear/isEmpty), `PriorityQueue`
        // (push/pop/peek), `RingBuffer` (push/pop/peek/clear) - the merged
        // dispatch from the former queue/stack/priority-queue/ring-buffer
        // modules, with the single `needsCollections_` flag.
        if (prop == "enqueue") return obj + "->enqueue(" + args() + ")";
        if (prop == "push") return obj + "->push(" + args() + ")";
        if (prop == "dequeue") return obj + "->dequeue()";
        if (prop == "pop") return obj + "->pop()";
        if (prop == "peek") return obj + "->peek()";
        if (prop == "clear") return obj + "->clear()";
        if (prop == "isEmpty") return obj + "->isEmpty()";
        return std::string();
    }
    if (isMap || isLru) {
        if (prop == "set") {
            // `LRUCache` has no `reserveForCountedFill`; only `Map` wraps.
            return isMap ? withCountedFillReserve(obj + "->set(" + args() +
                                                  ")",
                                                  true)
                         : obj + "->set(" + args() + ")";
        }
        if (prop == "get" || prop == "has") {
            // `LRUCache` keeps the owning probe: its `get` also updates
            // recency, which the view `findRef` path deliberately does not.
            if (isMap) {
                if (const std::string probe = borrowedProbe(); !probe.empty()) {
                    return obj + "->" + prop + "(" + probe + ")";
                }
            }
            return obj + (prop == "get" ? "->get(" : "->has(") + args() + ")";
        }
        if (prop == "delete") return obj + "->remove(" + args() + ")";
        if (prop == "clear") return obj + "->clear()";
        if (prop == "keys") return obj + "->keys()";
        if (isLru) return std::string();
        if (prop == "values") return obj + "->values()";
        if (prop == "entries") return obj + "->entries()";
        if (prop == "forEach") {
            const CppInfo k = recv.parts.empty()
                                  ? CppInfo{}
                                  : classify(recv.parts.front());
            const CppInfo v = recv.parts.size() >= 2
                                  ? classify(recv.parts[1])
                                  : CppInfo{};
            const std::string cb = collectionsForEachCallback(c, {v.cpp, k.cpp});
            if (cb.empty()) return "0.0";
            return obj + "->forEach(" + cb + ")";
        }
        return std::string();
    }
    if (prop == "add") {
        return withCountedFillReserve(obj + "->add(" + args() + ")", false);
    }
    if (prop == "has") {
        if (const std::string probe = borrowedProbe(); !probe.empty()) {
            return obj + "->has(" + probe + ")";
        }
        return obj + "->has(" + args() + ")";
    }
    if (prop == "delete") return obj + "->remove(" + args() + ")";
    if (prop == "clear") return obj + "->clear()";
    if (prop == "values") return obj + "->values()";
    if (prop == "keys") return obj + "->keys()";
    if (prop == "entries") return obj + "->entries()";
    if (prop == "union") return obj + "->unionSet(" + args() + ")";
    if (prop == "intersection") return obj + "->intersectionSet(" + args() + ")";
    if (prop == "difference") return obj + "->differenceSet(" + args() + ")";
    if (prop == "symmetricDifference") {
        return obj + "->symmetricDifferenceSet(" + args() + ")";
    }
    if (prop == "isSubsetOf") return obj + "->isSubsetOf(" + args() + ")";
    if (prop == "isSupersetOf") return obj + "->isSupersetOf(" + args() + ")";
    if (prop == "isDisjointFrom") return obj + "->isDisjointFrom(" + args() + ")";
    if (prop == "forEach") {
        const CppInfo t =
            recv.parts.empty() ? CppInfo{} : classify(recv.parts.front());
        const std::string cb = collectionsForEachCallback(c, {t.cpp});
        if (cb.empty()) return "0.0";
        return obj + "->forEach(" + cb + ")";
    }
    return std::string();
}

// Property reads: `m.size` / `s.size` / `q.size` / `rb.size` (+
// `rb.capacity` / `rb.isFull`, `lru.capacity`) and the `entries().length`
// case.
std::string Generator::emitCollectionsMember(const MemberExpr& m) {
    if (!m.object) return std::string();
    const Type recv = effectiveType(*m.object);
    if (isMapType(recv) || isSetType(recv) || isLruType(recv) ||
        isMultiMapType(recv) || isConcurrentMapType(recv) ||
        isQueueType(recv) || isStackType(recv) ||
        isRingBufferType(recv)) {
        // `.size` / `.capacity` are the std count width (`usize` in a rust
        // project); a TypeScript project keeps `number`, so cast there.
        const auto read = [this](const std::string& self,
                                 const char* name) -> std::string {
            const std::string call = "(" + self + ")->" + name + "()";
            return call;
        };
        if (m.property == "size") {
            needsCollections_ = true;
            return read(expr(*m.object), "size");
        }
        if (isLruType(recv) && m.property == "capacity") {
            needsCollections_ = true;
            return read(expr(*m.object), "capacity");
        }
        if (isRingBufferType(recv) && m.property == "capacity") {
            needsCollections_ = true;
            return read(expr(*m.object), "capacity");
        }
        if (isRingBufferType(recv) && m.property == "isFull") {
            needsCollections_ = true;
            return "(" + expr(*m.object) + ")->isFull()";
        }
        return std::string();
    }
    // `.length` of `m.entries()` / `s.entries()` (`[K, V][]` / `[T, T][]`,
    // both the `$mapEntry` label): the tuple element has no C++
    // spelling, but the runtime entries array still reports its size.
    if (recv.kind == TypeKind::Array && !recv.parts.empty() &&
        recv.parts.front().kind == TypeKind::Object &&
        recv.parts.front().name == kMapEntryLabel && m.property == "length") {
        needsCollections_ = true;
        return "static_cast<double>((" + expr(*m.object) + ")->size())";
    }
    return std::string();
}


}  // namespace cp3
