// =============================================================================
// src/sema/src/checks/member_check.cpp - member / index expression inference.
//
// Owns property access (`inferMember` / `memberOf` / `memberOfProbe`) and
// subscript access (`inferIndex` / `indexOf` / `indexOfObject` /
// `tupleIndexAt`). Call inference (`inferCall` + argument arity/type
// checking) lives in call_check.cpp; primary expressions live in
// expr_check.cpp (STYLE.md §8).
// =============================================================================
#include "detail/analyzer.h"
#include "cp3/core/shared_memory_types.hpp"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_types.hpp"
#include "cp3/host/native_bindings.hpp"
#include "cp3/host/std_integer.hpp"
#include "cp3/std_surface.hpp"

namespace cp3 {

// =============================================================================
// Member access
// =============================================================================
Type Analyzer::inferMember(MemberExpr& m) {
    // Control-flow narrowing for member expressions (`n.next` inside
    // `if (n.next !== null)`): the narrowed (non-null) type wins. The key
    // shape matches applyConditionNarrowings/memberKeyFor - an identifier
    // or `this` base, or a nested member chain (`x.y.z` -> `x:y.z`).
    if (m.object) {
        const std::string key = memberKeyFor(m);
        const auto it = narrowedMembersByKey_.find(key);
        if (it != narrowedMembersByKey_.end()) {
            inferExpr(*m.object);
            return withType(m, it->second);
        }
    }
    Type ot = m.object ? inferExpr(*m.object) : Type::unknown();
    if (ot.name == "Error" && ot.parts.size() == 1 && isTupleType(ot.parts.front())) {
        if (m.property == "failedIndices") return withType(m, Type::array(Type::f64()));
        if (m.property == "errors") return withType(m, Type::array(Type::named(TypeKind::Class, "Error")));
        if (m.property == "results") {
            auto slots = ot.parts.front().parts;
            for (Type& t : slots) t = Type::unionOf({t, Type::undefined()});
            return withType(m, makeObjectType({}, false, true, std::move(slots)));
        }
    }
    if (isNativeCallbackRegistrationType(ot) && m.property == "result" &&
        m.object && m.object->kind == NodeKind::CallExpr) {
        report(diagcode::kNativeArgumentType, m.span,
               "save the native callback registration before reading .result so you can call .release()");
        return withType(m, Type::error());
    }
    if (ot.name == kAtomicsNamespace) return withType(m, ambient());
    if (assignTarget_ && isSharedMemoryType(ot)) {
        report(diagcode::kTypeMismatch, m.span, "Shared memory dimensions are read-only");
        return withType(m, Type::error());
    }
    // A static member is the class's own member; reaching it through an
    // instance receiver is not allowed (`m.staticM` is rejected, `M.staticM`
    // is the class reference access).
    if (m.object && ot.kind == TypeKind::Class &&
        classStaticMember(ot.name, m.property) &&
        !staticLikeReceiver(ot, *m.object)) {
        report(diagcode::kMemberNotFound, m.span,
               "property '" + m.property + "' of class '" + ot.name +
                   "' is static; access it as '" + ot.name + "." +
                   m.property + "'");
        return Type::unknown();
    }
    // spec 11: reading a member through a weak field that has not been
    // narrowed is a possible-undefined use (`c.parent.name` where `parent` is
    // weak). Keyed on node identity, so a read through a local
    // (`let x = a.next; x.value`) is not flagged.
    if (m.object && m.object->kind == NodeKind::MemberExpr &&
        weakReads_.count(m.object->nodeId) != 0) {
        report(diagcode::kNotAssignable, m.span,
               "value of a weak reference is possibly undefined; check it "
               "before use");
    }
    // A native binding's own member (`dm.add`, `dm.Point`, `dm.Color`): the
    // binding's declaration model is the source of truth. The ambient std
    // namespaces (Math / path / os / process) are typed from the std tables
    // instead of the permissive ambient shape (std_check.cpp).
    if (Type native = nativeMemberType(m); !native.isError()) return withType(m, native);
    if (m.object && m.object->kind == NodeKind::Identifier) {
        const auto& id = static_cast<Identifier&>(*m.object);
        Binding b;
        if (lookup(id.name, b) && b.isAmbient) {
            if (id.name == "String" && m.property == "fromCharCode") {
                // `String.fromCharCode(...codes)`: any number of code units.
                // v0.3.0 §6.2: the codes are CodeUnit (u16) in native mode,
                // number in TypeScript mode.
                Type fn = Type::function(
                    {stdIntegerType(StdIntegerKind::CodeUnit)},
                    Type::string());
                fn.name = kVariadicOptionalTailLabel;
                return withType(m, fn);
            }
            if (id.name == "String" && m.property == "fromCodePoint") {
                // `String.fromCodePoint(...codes)`: mirror of `fromCharCode`
                // above, but each code is a Unicode scalar (CodePoint -> u32 in
                // native mode). Zero arguments is the empty string; an
                // out-of-range code is a runtime RangeError.
                Type fn = Type::function(
                    {stdIntegerType(StdIntegerKind::CodePoint)},
                    Type::string());
                fn.name = kVariadicOptionalTailLabel;
                return withType(m, fn);
            }
            if (id.name == "String" && m.property == "raw") {
                // `String.raw(...)`: the call form of the tagged-template
                // raw helper (CP3 has no tagged templates). One signature
                // covers both spellings: `raw(chunk: string)` is the
                // identity, and `raw(parts: string[], ...subs: string[])`
                // interleaves the substitutions between the chunks.
                // `kVariadicOptionalTailLabel` makes the substitution
                // tail optional and unbounded, so the one-argument chunk
                // form type-checks against the same function type; the
                // codegen (src/std/string/codegen.cpp) splits on arity.
                Type fn = Type::function(
                    {Type::unionOf({Type::string(),
                                    Type::array(Type::string())}),
                     Type::string()},
                    Type::string());
                fn.name = kVariadicOptionalTailLabel;
                return withType(m, fn);
            }
            if (auto t = stdNamespaceMember(id.name, m.property)) {
                return withType(m, *t);
            }
            // Closed std families: an unknown member is a real error here,
            // not a codegen skip. Open families (network, and any family with
            // no table) keep the permissive ambient fallthrough.
            if (isClosedStdNamespace(id.name)) {
                reportMemberMiss("'" + id.name + "'", m.property, m.span,
                                 stdNamespaceMemberNames(id.name));
                return withType(m, Type::unknown());
            }
        }
    }
    const bool prevTarget = assignTarget_;
    assignTarget_ = false;
    weakFieldHit_ = false;
    Type result = memberOf(ot, m.property, m.span, m.optional);
    // A weak-field read is recorded so a later member read through it can be
    // diagnosed (spec 11); userClassMember set the flag (class_check.cpp).
    if (weakFieldHit_) weakReads_.insert(m.nodeId);
    weakFieldHit_ = false;
    assignTarget_ = prevTarget;
    return withType(m, result);
}

Type Analyzer::memberOf(const Type& ot, const std::string& prop,
                        const SourceSpan& span, bool optional) {
    if (ot.isError()) return Type::error();
    if (auto message = messagingMember(ot, prop, span)) return *message;
    if (isSharedMemoryType(ot)) {
        const char* size = ot.name == kSharedBufferType ? "byteLength" : "length";
        if (prop == size) return stdIntegerType(StdIntegerKind::Length);
        reportMemberMiss(ot.name == kSharedBufferType ? "SharedArrayBuffer" : "SharedArray",
                         prop, span, {size});
        return Type::error();
    }
    if (isAmbientType(ot)) return ambient();
    if (ot.isUnknown()) {
        report(diagcode::kUnknownType, span,
               "property '" + prop + "' does not exist on type 'unknown'");
        return Type::unknown();
    }
    if (ot.isUnion() || ot.isNullable()) {
        std::vector<Type> results;
        bool sawNullish = optional;
        bool emitted = false;
        for (const Type& m : ot.parts) {
            if (m.isNullish()) {
                sawNullish = true;
                continue;
            }
            Type mr = memberOfProbe(m, prop, span);
            if (mr.isError()) continue;
            if (mr.isUnknown() && !emitted) {
                emitted = true;
            }
            results.push_back(mr);
        }
        Type r = results.empty() ? Type::unknown() : Type::unionOf(results);
        if (sawNullish && !r.isUnknown()) {
            r = unify(r, Type::undefined());
        }
        return r;
    }
    return memberOfProbe(ot, prop, span);
}

// Promise members (spec §14): `.then` yields a new promise of the handler's
// result (unknowable here without the call's argument, so the member type is
// the `Promise<unknown>` fallback; the call site types `.then` precisely in
// promise_call.cpp), while `.catch`/`.catchError` and `.finally` preserve
// the value type. Codegen re-derives the exact C++ handler types from the
// receiver.
Type Analyzer::promiseMemberOf(const Type& ot, const std::string& prop) {
    const Type value = promiseValue(ot);
    if (prop == "then") {
        // The handler's own parameter carries the promise's value type, so
        // an unannotated arrow argument gets its parameter type contextually.
        // A `Promise<void>` hands over no value: the handler is nullary,
        // mirroring the codegen (no handler context for a void value).
        const Type handler = value.isVoid()
            ? Type::function({}, promiseOf(Type::unknown()))
            : Type::function({value}, promiseOf(Type::unknown()));
        return Type::function({handler}, promiseOf(Type::unknown()));
    }
    if (prop == "catch" || prop == "catchError") {
        // The reason is JS `any`; the handler observes it but keeps the
        // rejection type of the promise it forwards to.
        return Type::function({Type::function({ambient()}, promiseOf(value))},
                              promiseOf(value));
    }
    if (prop == "finally") {
        // `finally` hands the handler no arguments.
        return Type::function({Type::function({}, promiseOf(value))},
                              promiseOf(value));
    }
    return ambient();
}

// The builtin EventEmitter surface (D74, spec 14): on/once/off/emit.
Type Analyzer::eventEmitterMember(const std::string& prop,
                                  const SourceSpan& span) {
    Type listener(TypeKind::Function);
    listener.parts.push_back(Type::unknown());
    listener.parts.push_back(Type::voidType());
    listener.name = kVariadicLabel;
    if (prop == "on" || prop == "once" || prop == "off" ||
        prop == "onAny" || prop == "offAny") {
        if (prop == "onAny" || prop == "offAny") {
            // `onAny(cb)` (v0.2.4): the wildcard handler for dynamic events;
            // the name arrives first in cp3's lowering, followed by the
            // emission's values (unknown at the type level).
            return Type::function({listener}, Type::voidType());
        }
        return Type::function({Type::string(), listener}, Type::voidType());
    }
    if (prop == "isValidEventName") {
        // `bus.isValidEventName(name)` (v0.2.4): true when the name is a legal
        // event on this bus (declared member, or any name when the map has an
        // index signature).
        return Type::function({Type::string()}, Type::boolean());
    }
    if (prop == "emit") {
        // `emit(event, ...args)`: at least `event`, any tail (only the first
        // value reaches a listener; see emitter.hpp).
        Type f = Type::function({Type::string(), Type::unknown()},
                                Type::voidType());
        f.name = kVariadicOptionalTailLabel;
        return f;
    }
    reportMemberMiss("EventEmitter", prop, span,
                     {"on", "once", "off", "emit", "onAny", "offAny",
                      "isValidEventName"});
    return Type::unknown();
}

// Same as memberOf but for a single (non-union) type; emits CP3305 for a
// genuinely missing property on a fixed-shape object.
Type Analyzer::memberOfProbe(const Type& ot, const std::string& prop,
                             const SourceSpan& span) {
    if (isNativePointerType(ot)) {
        if (prop == "length") {
            if (assignTarget_) {
                report(diagcode::kInvalidAssignmentTarget, span, "a native pointer's length is read-only");
                return Type::error();
            }
            if (nativePointerBounded(ot)) return Type::native("usize");
            report(diagcode::kMemberNotFound, span,
                   "native pointer has no known length; call asArray(length) with its element count");
            return Type::error();
        }
        if (prop == "isNull") return Type::function({}, Type::boolean());
        if (prop == "asArray") return Type::function({Type::native("usize")}, boundedNativePointerType(ot));
        if (prop == "offset") return Type::function({Type::native("usize")}, ot);
        if (prop == "cast") return Type::function({}, Type::unknown());
    }
    if (isNativeClassType(ot)) {
        for (const auto& binding : options_.nativeBindings) {
            if (const auto* method = findNativeClassMethod(binding.module, ot, prop)) {
                std::vector<Type> params;
                for (const auto& param : method->params) params.push_back(param.type);
                return Type::function(std::move(params), nativeCallResult(*method));
            }
        }
        report(diagcode::kMemberNotFound, span, "native object has no method '" + prop + "'");
        return Type::unknown();
    }
    if (isNativeCallbackRegistrationType(ot)) {
        if (prop == "release") return Type::function({}, Type::voidType());
        if (prop == "result" && !ot.parts.front().isVoid() && !ot.parts.front().isUndefined()) {
            if (assignTarget_) {
                report(diagcode::kInvalidAssignmentTarget, span, "native callback registration result is read-only");
                return Type::error();
            }
            return ot.parts.front();
        }
    }
    if (isNativeCallbackSubscriptionType(ot)) {
        if (prop == "dispatch") return Type::function({}, Type::native("usize"));
        if (prop == "close") return Type::function({}, Type::voidType());
    }
    if (isNativeHandleType(ot) || isNativeRecordType(ot)) {
        if (isNativeHandleType(ot) && prop == "cast" &&
            (nativeTypeCpp(ot.name, kNativeHandleTypePrefix) == "void" ||
             nativeTypeCpp(ot.name, kNativeHandleTypePrefix) == "void const")) {
            return Type::function({}, Type::unknown());
        }
        for (const NativeBinding& binding : options_.nativeBindings) {
            if (const auto* field = findNativeField(binding.module, ot, prop)) {
                if (assignTarget_ && (field->type.kind == TypeKind::Function ||
                    (isNativeHandleType(ot) && ot.name.ends_with(" const")))) {
                    report(diagcode::kInvalidAssignmentTarget, span, "native record field is read-only");
                    return Type::error();
                }
                if (assignTarget_ && (field->arrayLength != 0 || field->cppType.ends_with("[]"))) {
                    report(diagcode::kInvalidAssignmentTarget, span, "assign to the elements of a native array field");
                    return Type::error();
                }
                return field->type;
            }
            if (const auto* method = findNativeClassMethod(binding.module, ot, prop)) {
                std::vector<Type> params;
                for (const auto& param : method->params) params.push_back(param.type);
                return Type::function(std::move(params), nativeCallResult(*method));
            }
            if (const auto* method = findNativeMethod(binding.module, ot, prop)) {
                std::vector<Type> params;
                for (std::size_t i = 1; i < method->params.size(); ++i) {
                    params.push_back(method->params[i].type);
                }
                return Type::function(std::move(params), nativeCallResult(*method));
            }
        }
        if (isNativeHandleType(ot) && prop == "isNull") {
            return Type::function({}, Type::boolean());
        }
        report(diagcode::kMemberNotFound, span, "native value has no member '" + prop + "'");
        return Type::unknown();
    }
    switch (ot.kind) {
        case TypeKind::Object: {
            if (isAmbientType(ot)) return ambient();
            // webserver settings (std/network/webserver/settings/sema.cpp).
            if (auto webserver = webserverObjectMember(ot, prop)) return *webserver;
            const std::vector<std::string> webserverNames =
                webserverObjectMemberNames(ot.name);
            if (!webserverNames.empty() &&
                ot.name.rfind("$webserver:", 0) == 0) {
                reportMemberMiss("webserver value", prop, span, webserverNames);
                return Type::unknown();
            }
            // webserver request helpers (std/network/webserver/request/sema.cpp).
            if (ot.name == "$network:HttpRequest") {
                if (auto req = webserverRequestMember(ot, prop)) return *req;
            }
            // Network marker members and their diagnostics share one field
            // table. An unknown member on a known network value must not
            // silently become ambient (`server.custom` is a typo).
            const std::vector<std::string> networkNames =
                networkObjectMemberNames(ot.name);
            if (!networkNames.empty()) {
                if (auto t = networkObjectMember(ot, prop)) return *t;
                reportMemberMiss("network value", prop, span, networkNames);
                return Type::unknown();
            }
            // std/fs receiver fields (`stat.size`, `stat.modifiedAt`, ...):
            // src/std/fs/sema.cpp; a miss keeps the ambient fallthrough.
            if (auto fs = fsReceiverMember(ot, prop)) return *fs;
            Shape* sh = shapeOf(ot);
            if (!sh) return ambient();
            if (sh->open || sh->tuple) return ambient();
            if (const Field* f = findField(sh, prop)) return f->type;
            // An index signature names the value type of any unknown key.
            if (sh->hasIndex) return sh->indexType;
            std::vector<std::string> candidates;
            candidates.reserve(sh->fields.size());
            for (const Field& field : sh->fields) candidates.push_back(field.name);
            reportMemberMiss("object", prop, span, candidates);
            return Type::unknown();
        }
        case TypeKind::Array:
            return arrayMember(ot, prop);
        case TypeKind::Class:
            if (isPromiseType(ot)) return promiseMemberOf(ot, prop);
            // `SharedResource<T>` handles (std/concurrency): release,
            // adapters and forwarded T methods (src/std/concurrency/sema.cpp).
            if (auto shared = sharedResourceHandleMember(ot, prop, span))
                return *shared;
            // `EventEmitter` (D74, spec §14): the documented on/once/off/emit
            // surface, all returning void. A listener is
            // `(...args: unknown[]) => void`; `emit`'s rest parameter is
            // `unknown`, so it accepts any trailing arguments.
            if (isEventEmitterType(ot)) {
                return eventEmitterMember(prop, span);
            }
            // The JS-compat family (src/language/typed-arrays/sema.cpp): typed
            // views, the buffer classes and DataView have their own tables.
            if (isTypedArrayClass(ot)) return typedArrayMember(ot, prop);
            if (isBufferClass(ot)) return bufferMember(ot, prop);
            if (isDataViewClass(ot)) return dataViewMember(prop);
            // `std/collections` Map/Set (src/std/collections/sema.cpp).
            if (isCollectionsClass(ot)) return collectionsMember(ot, prop, span);
            if (isTextClass(ot)) return textMember(ot, prop, span);

            if (isUrlClass(ot)) return urlClassMember(ot, prop, span);
            // `std/date` values: a closed surface (miss -> CP3305 below).
            if (isDateClass(ot)) {
                if (auto t = dateInstanceMember(ot, prop)) return *t;
                reportMemberMiss("Date", prop, span, dateInstanceMemberNames());
                return Type::unknown();
            }
            // `std/time` Stopwatch values: a closed surface (miss -> CP3305).
            if (isStopwatchClass(ot)) {
                if (auto t = timeInstanceMember(ot, prop)) return *t;
                reportMemberMiss("Stopwatch", prop, span, timeInstanceMemberNames());
                return Type::unknown();
            }
            if (isRegexClass(ot)) return memberOfRegex(ot, prop, span);  // D48
            // The nominal std/data `Buffer`/`Blob`/`File`/`BlobStream`
            // (src/std/buffer/sema.cpp).
            if (isByteBufferClass(ot) || isByteDataClass(ot))
                return byteBufferMember(ot, prop);
            // User classes (spec 15): resolved member tables with privacy
            // and weak-field reads (class_check.cpp).
            if (findClass(ot.name)) return userClassMember(ot, prop, span);
            return ambient();
        case TypeKind::String:
            return stringMember(prop);
        case TypeKind::Enum:
            return enumMember(ot, prop, span);
        case TypeKind::Native:
            // Every supported native numeric value can spell itself. The
            // conversion is exact for the 64-bit integers; `f32` keeps the
            // shortest float spelling (cp3/core/runtime.cpp).
            if (prop == "toString") {
                return Type::function({}, Type::string());
            }
            if (prop == "toLocaleString") {
                // `toLocaleString(locale?, options?)`: both arguments are
                // optional; `options` is untyped (`unknown`).
                return withOptionalTail2(Type::function(
                    {Type::string(), Type::unknown()}, Type::string()));
            }
            if (prop == "wrappingAdd" || prop == "wrappingSub" ||
                prop == "wrappingMul") {
                // Explicitly wrapping arithmetic (FNV-style hashing and the
                // other modulo-2^N escape hatches); checked `+ - *` remain the
                // default and still trap. Floats have no modulo-2^N
                // arithmetic, so the methods are integer-only.
                if (!isNativeInteger(ot)) {
                    reportMemberMiss("native float value", prop, span,
                                     {"toString"});
                    return Type::unknown();
                }
                return Type::function({ot}, ot);
            }
            return ambient();
        case TypeKind::F64:
            return numberMember(prop);
        case TypeKind::Boolean:
            return ambient();
        case TypeKind::Literal:
        case TypeKind::TypeParam:
            return memberOfProbe(probeBase(ot), prop, span);
        default:
            return ambient();
    }
}

Type Analyzer::arrayMember(const Type& arr, const std::string& prop) {
    Type elem = elemOf(arr);
    const Type indexType =
        stdIntegerType(StdIntegerKind::Index);
    if (prop == "length") {
        return stdIntegerType(StdIntegerKind::Length);
    }
    if (prop == "push" || prop == "unshift") {
        Type f = Type::function({elem},
                                stdIntegerType(StdIntegerKind::Length));
        f.name = kVariadicLabel;
        return f;
    }
    if (prop == "pop" || prop == "shift") {
        // JS: the removed element, or `undefined` when the array is empty.
        return Type::function({}, Type::unionOf({elem, Type::undefined()}));
    }
    if (prop == "join") return Type::function({Type::string()}, Type::string());
    if (prop == "toString") return Type::function({}, Type::string());
    if (prop == "sort" || prop == "parallelSort" || prop == "toSorted") {
        Type cmp = Type::function({elem, elem}, Type::boolean());
        return withOptionalTail(Type::function({cmp}, Type::array(elem)));
    }
    if (prop == "includes") {
        // `includes(searchElement, fromIndex?)` - the literal-set form the
        // emitter can lower today (emit_builtin.cpp).
        return withOptionalTail(
            Type::function({elem, Type::f64()}, Type::boolean()));
    }
    // The wave-3 method surface (docs/language-spec/09-arrays-strings.md).
    // `map` / `reduce` are typed by `tryInferArrayCall` because their result
    // follows the callback (src/language/arrays/sema_methods.cpp); the rest have a
    // result the signature alone fixes.
    if (prop == "filter") {
        Type pred = Type::function({elem}, Type::boolean());
        return Type::function({pred}, Type::array(elem));
    }
    if (prop == "find" || prop == "findLast") {
        Type pred = Type::function({elem}, Type::boolean());
        return Type::function({pred},
                              Type::unionOf({elem, Type::undefined()}));
    }
    if (prop == "findIndex" || prop == "findLastIndex" || prop == "some" ||
        prop == "every") {
        Type pred = Type::function({elem}, Type::boolean());
        Type ret = (prop == "findIndex" || prop == "findLastIndex")
                       ? stdIntegerType(StdIntegerKind::SignedIndex)
                       : Type::boolean();
        return Type::function({pred}, ret);
    }
    if (prop == "forEach") {
        Type cb = Type::function({elem}, Type::voidType());
        return Type::function({cb}, Type::voidType());
    }
    if (prop == "flatMap") {
        Type cb = Type::function({elem}, Type::array(Type::unknown()));
        return Type::function({cb}, Type::array(Type::unknown()));
    }
    if (prop == "at") {
        return Type::function({Type::f64()},
                              Type::unionOf({elem, Type::undefined()}));
    }
    if (prop == "toReversed") return Type::function({}, arr);
    if (prop == "indexOf" || prop == "lastIndexOf") {
        return withOptionalTail(Type::function(
            {elem, Type::f64()},
            stdIntegerType(StdIntegerKind::SignedIndex)));
    }
    if (prop == "splice") {
        Type f = Type::function({Type::f64(), Type::f64(), elem},
                                Type::array(elem));
        f.name = kVariadicLabel;
        return f;
    }
    if (prop == "toSpliced") {
        Type f = Type::function({Type::f64(), Type::f64(), elem}, arr);
        f.name = kVariadicLabel;
        return f;
    }
    if (prop == "with") {
        return Type::function({Type::f64(), elem}, arr);
    }
    if (prop == "copyWithin") {
        return withOptionalTail2(
            Type::function({Type::f64(), Type::f64(), Type::f64()},
                           arr));
    }
    if (prop == "concat") {
        Type f = Type::function({Type::unionOf({elem, arr})}, arr);
        f.name = kVariadicLabel;
        return f;
    }
    if (prop == "reverse") return Type::function({}, arr);
    if (prop == "reduceRight") return ambient();
    if (prop == "keys") {
        return Type::function({}, Type::array(indexType));
    }
    if (prop == "values") return Type::function({}, arr);
    if (prop == "entries") {
        // `[index, value]` pairs, as `Object.entries` spells its tuples.
        Type entry = makeObjectType({}, false, true, {indexType, elem});
        return Type::function({}, Type::array(entry));
    }
    if (prop == "binarySearch") {
        return Type::function(
            {elem}, stdIntegerType(StdIntegerKind::SignedIndex));
    }
    if (prop == "slice") {
        return withOptionalTail2(
            Type::function({Type::f64(), Type::f64()}, Type::array(elem)));
    }
    if (prop == "flat") {
        // `flat(depth?)`: one level by default; the call site peels `depth`
        // levels when the depth is a literal (tryInferArrayCall).
        if (elem.kind == TypeKind::Array) {
            return withOptionalTail(
                Type::function({Type::f64()}, Type::array(elemOf(elem))));
        }
        return withOptionalTail(Type::function({Type::f64()}, arr));
    }
    if (prop == "unique" || prop == "shuffle") {
        return Type::function({}, arr);
    }
    return ambient();
}

Type Analyzer::stringMember(const std::string& prop) {
    if (prop == "length") {
        return stdIntegerType(StdIntegerKind::Length);
    }
    if (prop == "charAt" || prop == "at") {
        return Type::function(
            {stdIntegerType(StdIntegerKind::Index)},
            Type::string());
    }
    if (prop == "charCodeAt") {
        // v0.3.0 §6.2: the index is a usize (Index); the result stays cp3
        // `number` — the NaN off-end sentinel has no integer representation
        // (the CodeUnit row of the draft contract is superseded here).
        return Type::function(
            {stdIntegerType(StdIntegerKind::Index)},
            Type::f64());
    }
    if (prop == "codePointAt") {
        return Type::function(
            {stdIntegerType(StdIntegerKind::Index)},
            Type::f64());
    }
    if (prop == "concat") {
        // `concat(...values: string[])`: CP3 restricts the arguments to
        // `string` (the statically-typed reading; JS would stringify
        // non-string arguments). Zero arguments are allowed (returns the
        // receiver), hence the optional-tail variadic label.
        Type f = Type::function({Type::string()}, Type::string());
        f.name = kVariadicOptionalTailLabel;
        return f;
    }
    if (prop == "isWellFormed") {
        // Strict UTF-8 validity: ill-formed bytes can enter a cp3 string
        // via `String.fromCharCode` or `Buffer` decoding.
        return Type::function({}, Type::boolean());
    }
    if (prop == "toWellFormed") {
        // Each ill-formed byte sequence is replaced with U+FFFD.
        return Type::function({}, Type::string());
    }
    if (prop == "startsWith" || prop == "endsWith" || prop == "includes") {
        return Type::function({Type::string()}, Type::boolean());
    }
    if (prop == "repeat") {
        return Type::function(
            {stdIntegerType(StdIntegerKind::Count)},
            Type::string());
    }
    if (prop == "padStart" || prop == "padEnd") {
        return withOptionalTail(Type::function(
            {stdIntegerType(StdIntegerKind::Count),
             Type::string()},
            Type::string()));
    }
    if (prop == "toUpperCase" || prop == "toLowerCase" || prop == "trim" ||
        prop == "trimStart" || prop == "trimEnd") {
        return Type::function({}, Type::string());
    }
    if (prop == "toLocaleUpperCase" || prop == "toLocaleLowerCase") {
        // `toLocaleUpperCase(locale?)`: the locale is a single `string` in
        // CP3 (JS also accepts a `string[]` locale list).
        return withOptionalTail(
            Type::function({Type::string()}, Type::string()));
    }
    if (prop == "indexOf" || prop == "lastIndexOf") {
        return withOptionalTail(Type::function(
            {Type::string(), Type::f64()},
            stdIntegerType(StdIntegerKind::SignedIndex)));
    }
    if (prop == "slice" || prop == "substring") {
        // TS `slice(start?, end?)`: both parameters are optional. `substring`
        // requires `start` (end stays optional). `undefined` for an optional
        // tail means "the default" (NaN -> 0 / to the end in the runtime).
        if (prop == "slice") {
            return withOptionalTail2(
                Type::function({Type::f64(), Type::f64()}, Type::string()));
        }
        return withOptionalTail(
            Type::function({Type::f64(), Type::f64()}, Type::string()));
    }
    if (prop == "substr") {
        // `substr(start, length?)`: same shape as `substring` above.
        // Deprecated upstream in JS in favour of `slice`/`substring`.
        return withOptionalTail(
            Type::function({Type::f64(), Type::f64()}, Type::string()));
    }
    if (prop == "replace" || prop == "replaceAll") {
        // `search` may be a plain string or a `RegExp` (the day-2 corpus pins
        // `s.replace(/a/, "b")`): a global regex replaces every occurrence, a
        // non-global regex replaces only the first for `replace` (and is a
        // runtime TypeError for `replaceAll`, like matchAll). The bound is the
        // same union `split` accepts.
        return Type::function(
            {Type::unionOf(
                {Type::string(), Type::named(TypeKind::Class, "RegExp")}),
             Type::string()},
            Type::string());
    }
    if (prop == "split") {
        // `s.split(sep)`: the separator is required and may be a string or a
        // regex (the day-2 docs example and the stdlib/string_split_regex
        // corpus case); the result is a regular `string[]`
        // (docs/language-spec/09-arrays-strings.md).
        return Type::function(
            {Type::unionOf(
                {Type::string(), Type::named(TypeKind::Class, "RegExp")})},
            Type::array(Type::string()));
    }
    if (prop == "matchAll") {
        // `matchAll(regexp: RegExp): string[][]`: every match of a
        // global regexp as a `[full, group1, ...]` array per match.
        // Eager `Array<Array<string>>` (no lazy iterator in CP3); a
        // non-global regexp is a runtime TypeError.
        return Type::function(
            {Type::named(TypeKind::Class, "RegExp")},
            Type::array(Type::array(Type::string())));
    }
    if (prop == "search") {
        // `search(regexp: RegExp): number`: index of the first match.
        return Type::function({Type::named(TypeKind::Class, "RegExp")},
                              Type::f64());
    }
    if (prop == "match") {
        // `match(regexp: RegExp): string[] | null`: `null` (not
        // `undefined`) when there is no match, hence unionOf with null
        // rather than `nullable()` (which would also add `undefined`).
        return Type::function(
            {Type::named(TypeKind::Class, "RegExp")},
            Type::unionOf({Type::array(Type::string()), Type::nullType()}));
    }
    return ambient();
}

// =============================================================================
// Subscript access
// =============================================================================
// v0.3.0 §3.5: in native mode an array/string/typed-array index must be an
// integer type. A `number` (double) or float index is a compile error; an
// integer literal is fine. TypeScript mode is unchanged (a number index).
void Analyzer::checkNativeIndexType(const IndexExpr& ix) {
    if (!ix.index) return;
    const Type index = typeOfExpr(*ix.index);
    if (index.isUnknown() || index.isError() || isPermissive(index)) return;
    if (isNativeInteger(index)) return;
    if (index.isLiteral() && index.literalBase == TypeKind::F64) {
        // An integer literal adopts the index type; a fractional/exponent
        // spelling is a float index.
        const std::string& raw = index.numberRaw;
        if (raw.find_first_of(".eE") == std::string::npos) return;
    }
    if (index.isNumber() || isNativeFloat(index) ||
        (index.isLiteral() && index.literalBase == TypeKind::F64)) {
        // A fractional/exponent number literal reaching here is a float index.
        reportSuggestive(
            diagcode::kMixedTypeArithmetic, ix.index->span,
            "type mismatch: an array index must be an integer, "
            "got '" + pretty(index) + "'",
            {"convert the index explicitly with parseTo<T>(x), e.g. "
             "parseTo(i, usize)"});
    }
}

Type Analyzer::inferIndex(IndexExpr& ix) {
    // v0.3.0 §3.5: a literal index that is out of range on a statically known
    // length (an array literal) is a compile error (CP3401 family).
    if (ix.object != nullptr &&
        ix.index != nullptr &&
        ix.object->kind == NodeKind::ArrayLiteral) {
        const auto& arr = static_cast<const ArrayLiteral&>(*ix.object);
        const Expr* idx = ix.index.get();
        bool negative = false;
        if (idx->kind == NodeKind::UnaryExpr) {
            const auto& u = static_cast<const UnaryExpr&>(*idx);
            if (u.op == UnaryOp::Negate && u.operand &&
                u.operand->kind == NodeKind::NumberLiteral) {
                negative = true;
                idx = u.operand.get();
            }
        }
        if (idx->kind == NodeKind::NumberLiteral) {
            const auto& lit = static_cast<const NumberLiteral&>(*idx);
            if (!lit.raw.empty() &&
                lit.raw.find_first_of(".eE") == std::string::npos) {
                bool neg = false;
                unsigned __int128 mag = 0;
                if (parseExactIntegerLiteral(lit.raw, neg, mag)) {
                    const unsigned __int128 len = arr.elements.size();
                    if ((neg || negative) && mag != 0) {
                        report(diagcode::kTypeMismatch, ix.index->span,
                               "type mismatch: index " + lit.raw +
                                   " is out of range for length " +
                                   std::to_string(arr.elements.size()));
                    } else if (!(neg || negative) && mag >= len) {
                        report(diagcode::kTypeMismatch, ix.index->span,
                               "type mismatch: index " + lit.raw +
                                   " is out of range for length " +
                                   std::to_string(arr.elements.size()));
                    }
                }
            }
        }
    }
    Type ot = ix.object ? inferExpr(*ix.object) : Type::unknown();
    Type result = indexOf(ot, ix);
    return withType(ix, result);
}

Type Analyzer::indexOf(const Type& ot, IndexExpr& ix) {
    if (isSharedMemoryType(ot)) {
        report(diagcode::kIndexSignatureBanned, ix.span,
               "Shared memory has no direct index access; use Atomics");
        return Type::error();
    }
    Type it = ix.index ? inferExpr(*ix.index) : Type::unknown();
    (void)it;
    if (ot.isError()) return Type::error();
    if (isAmbientType(ot)) return ambient();
    if (ot.isUnknown()) {
        report(diagcode::kUnknownType, ix.span,
               "cannot index into type 'unknown'");
        return Type::unknown();
    }
    if (ot.isUnion() || ot.isNullable()) {
        std::vector<Type> results;
        for (const Type& m : ot.parts) {
            if (m.isNullish()) continue;
            Type r = indexOfProbe(m, ix);
            if (!r.isError()) results.push_back(r);
        }
        return results.empty() ? Type::unknown() : Type::unionOf(results);
    }
    return indexOfProbe(ot, ix);
}

Type Analyzer::indexOfProbe(const Type& ot, IndexExpr& ix) {
    if (isNativePointerType(ot)) {
        const auto index = ix.index ? typeOfExpr(*ix.index) : Type::unknown();
        if (!index.isError() && !index.isUnknown() && !index.isNative() && !index.isNumber() &&
            !(index.isLiteral() && index.literalBase == TypeKind::F64)) {
            report(diagcode::kTypeMismatch, ix.span, "native pointer index must be an integer");
            return Type::error();
        }
        checkNativeIndexType(ix);
        return ot.parts.front();
    }
    switch (ot.kind) {
        case TypeKind::Array:
            checkNativeIndexType(ix);
            return elemOf(ot);
        case TypeKind::String:
            checkNativeIndexType(ix);
            return Type::f64();
        case TypeKind::Object:
            return indexOfObject(ot, ix);
        case TypeKind::Literal:
        case TypeKind::TypeParam:
            return indexOfProbe(probeBase(ot), ix);
        case TypeKind::Class:
            // Typed-array elements are `number` when the literal index is
            // provably in range, `number | undefined` otherwise
            // (src/language/typed-arrays/sema.cpp).
            if (isTypedArrayClass(ot)) {
                checkNativeIndexType(ix);
                return typedIndexRead(ix);
            }
            // A Buffer byte read (`buf[i]`): a `number` (the byte value).
            if (isByteBufferClass(ot)) {
                checkNativeIndexType(ix);
                return Type::f64();
            }
            // Record<string, V> / Map<string, V> subscript: a missing key
            // reads `undefined` (same rule as Map.get); a write is checked
            // against V by checkAssignToTarget via this result. Gated on a
            // string(ish) key part so Map<number, V> keeps today's ambient
            // until separately designed.
            if (ot.name == "Map" && ot.parts.size() >= 2) {
                const Type& keyPart = ot.parts[0];
                const bool stringKey =
                    keyPart.isString() ||
                    (keyPart.isLiteral() &&
                     keyPart.literalBase == TypeKind::String) ||
                    keyPart.kind == TypeKind::TypeParam || keyPart.isUnknown();
                if (stringKey) {
                    if (ix.index) {
                        // indexOf already inferred the key (member_check.cpp:
                        // indexOf); reuse that entry instead of re-inferring.
                        // Only infer on the fallback path (a direct probe with
                        // no entry yet).
                        Type it = typeOfExpr(*ix.index);
                        if (it.isUnknown() &&
                            out_.nodeTypes.find(ix.index->nodeId) ==
                                out_.nodeTypes.end()) {
                            it = inferExpr(*ix.index);
                        }
                        if (!isStringish(it) && !isPermissive(it)) {
                            report(diagcode::kIndexSignatureBanned,
                                   ix.index->span,
                                   "index into Record<string, V> must be a "
                                   "string");
                        }
                    }
                    return Type::unionOf({ot.parts[1], Type::undefined()});
                }
            }
            return ambient();
        default:
            return ambient();
    }
}

Type Analyzer::indexOfObject(const Type& ot, IndexExpr& ix) {
    if (isAmbientType(ot)) return ambient();
    Shape* sh = shapeOf(ot);
    // An index signature: any key types to the index's value type.
    if (sh && sh->hasIndex) return sh->indexType;
    if (sh && sh->open) return ambient();
    if (sh && sh->tuple) return tupleIndexAt(*sh, ix);
    // A `$mapEntry` pair (the element of Map/Set `entries()`): numeric
    // indexes pick the key/value component, like a tuple.
    if (ot.name == "$mapEntry" && ot.parts.size() >= 2) {
        if (ix.index && ix.index->kind == NodeKind::NumberLiteral) {
            auto& n = static_cast<NumberLiteral&>(*ix.index);
            const long idx = static_cast<long>(n.value);
            if (idx == 0) return ot.parts[0];
            if (idx == 1) return ot.parts[1];
        }
        return Type::unionOf({ot.parts[0], ot.parts[1]});
    }
    report(diagcode::kIndexSignatureBanned, ix.span,
           "index access on a plain object is not supported; its keys are "
           "fixed at compile time (use Map<K, V>, or add an index "
           "signature)");
    return Type::unknown();
}

Type Analyzer::tupleIndexAt(const Shape& sh, IndexExpr& ix) {
    if (ix.index && ix.index->kind == NodeKind::NumberLiteral) {
        auto& n = static_cast<NumberLiteral&>(*ix.index);
        long idx = static_cast<long>(n.value);
        if (idx >= 0 && static_cast<std::size_t>(idx) < sh.tupleElems.size()) {
            return sh.tupleElems[static_cast<std::size_t>(idx)];
        }
        report(diagcode::kTypeMismatch, ix.index->span, "tuple index is outside the " +
               std::to_string(sh.tupleElems.size()) + " declared positions");
        return Type::error();
    }
    std::vector<Type> es = sh.tupleElems;
    return es.empty() ? Type::unknown() : Type::unionOf(std::move(es));
}

}  // namespace cp3
