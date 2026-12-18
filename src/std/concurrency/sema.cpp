// =============================================================================
// src/std/concurrency/sema.cpp - `SharedResource<T>` surface typing.
//
// OWNERSHIP: the std/concurrency family (src/std/concurrency/**). The
// namespace dispatch row lives in std_check.cpp (the `SharedResource`_ctor
// table below is reached through it, exactly like the io table); the
// call-site refinement lives in the two hooks here, called from
// call_check.cpp's member-call chain and member_check.cpp's memberOfProbe.
//
// Surface (locked API):
//   import { SharedResource } from "std/concurrency";
//   SharedResource.create(factory, methods?)            -> Promise<SharedResource<T>>
//   SharedResource.getOrCreate(key, factory, methods?)  -> Promise<SharedResource<T>>
//   factory: () => T            (sync)
//          | async () => T      (async; T is the resolved type)
//   methods: { name: (resource, ...args) => ... }       (optional adapters)
//
// TYPING RULES
//   * T is inferred from the factory's return type: a sync factory's return
//     type, or an async factory's resolved type (`Promise<T>` unwraps one
//     level). There is no explicit type argument; writing one is an error.
//     When the factory's return type cannot be determined, a contextual
//     `Promise<SharedResource<T>>` annotation (the io.fromCallback
//     precedent) is consulted before reporting CP3401.
//   * The factory takes no parameters (arity is checked where the checker
//     can tell: an inline arrow's parameter list, or a named function's
//     resolved signature).
//   * `getOrCreate`'s key must be a string.
//   * Shareable restriction (v1, enforced here): T (after literal widening)
//     must be a HANDLE type - one of:
//       - a native-binding type (`$nativeHandle:` / `$native:` /
//         `$nativeRecord:` - see cp3/host/native_bindings.hpp),
//       - a std nominal handle type with a runtime C++ spelling (the
//         `$network:` transport markers, Buffer, the typed-array family,
//         std/collections Map/Set/..., Date, Stopwatch, TextEncoder/
//         TextDecoder, URL/URLSearchParams, EventEmitter, RegExp),
//       - a user class type (a `class` declaration visible to sema).
//     Primitives, strings, arrays, records, unions/options, functions,
//     enums, Promise<T> and SharedResource<T> itself are rejected: a shared
//     resource is a native-backed handle whose operations the runtime
//     serialises on its owner thread, not a plain value. There is no
//     user-facing "registered shareable" annotation in v1 - a type the
//     checker cannot recognise as a handle is rejected here; registering
//     new shareable types needs a runtime/sema registration hook that does
//     not exist yet (NO-GO, see the report notes in the family header).
//   * Handle members: `release()` (the default, returns undefined), an
//     adapter field of the same name (adapters win, including over
//     `release`), else a method of T forwarded to the owner thread
//     (memberOfProbe on T, with the result wrapped in `Promise<R>`; a
//     T-method already declared async keeps its `Promise<R>` - flattened).
//     A T data field reads through with its declared type (codegen rejects
//     bare field reads in v1 - see codegen.cpp).
//   * Adapters (the `methods` object): an object literal whose entries are
//     functions (inline arrows in v1; a binding-held object whose fields
//     are all functions is accepted with its recorded shape). The first
//     parameter is the resource handle itself: unannotated, it is
//     contextually `SharedResource<T>`; annotated, the annotation must
//     accept a `SharedResource<T>` (checked). Parameters after the first
//     must be annotated (their types become the handle method's parameter
//     types; an unannotated one is CP3401 because the checker - and the
//     generated std::function field - cannot name its type). A non-function
//     entry, a computed key, a spread, a rest parameter, or a missing first
//     parameter is CP3401. The handle type carries the adapters shape as
//     parts[1] (`SharedResource<T, Adapters>` in the type model; annotating
//     an adapter-carrying handle as bare `SharedResource<T>` therefore does
//     not type-check in v1 - let inference carry it).
//
// RECOGNITION: like Worker/parallel (P0), the construct keys on the imported
// binding, resolved through sema's canonical std-import name table
// (`importedName`), so an aliased import (`SharedResource as SR`) also works
// in sema; codegen recognises the same local names by scanning the unit's
// imports (src/std/concurrency/codegen.cpp). A user binding that merely
// spells `SharedResource` without the std/concurrency import is not
// hijacked (the hook requires the ambient std-import binding).
// =============================================================================
#include "detail/analyzer.h"
#include "cp3/core/shared_memory_types.hpp"
#include "cp3/host/native_types.hpp"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "detail/std_tables.hpp"

namespace cp3 {
namespace {

/// The handle type name: `SharedResource<T>` is a nominal Class type with
/// parts == { T } (no adapters) or { T, AdaptersShape } (with adapters),
/// mirroring the Promise<T> model (scopes.h).
constexpr const char* kSharedResourceName = "SharedResource";

Type sharedHandleOf(const Type& value, const std::optional<Type>& adapters) {
    Type t(TypeKind::Class, kSharedResourceName);
    t.parts.push_back(value);
    if (adapters) t.parts.push_back(*adapters);
    return t;
}

bool isSharedHandleType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == kSharedResourceName &&
           !t.parts.empty();
}

std::optional<Type> sharedAdaptersOf(const Type& t) {
    if (isSharedHandleType(t) && t.parts.size() >= 2) return t.parts[1];
    return std::nullopt;
}

/// The literal property name of an object-literal entry ("" when computed).
std::string adapterKey(const ObjectProperty& p) {
    if (p.computed || !p.key) return std::string();
    if (p.key->kind == NodeKind::Identifier) {
        return static_cast<const Identifier&>(*p.key).name;
    }
    if (p.key->kind == NodeKind::StringLiteral) {
        return static_cast<const StringLiteral&>(*p.key).value;
    }
    return std::string();
}

bool isConcreteParam(const Type& t) {
    return !t.isUnknown() && !t.isError() && !isAmbientType(t);
}

/// The permissive bare-read type of a constructor member (the io precedent):
/// direct calls are refined by `tryInferSharedResourceCall`.
Type ctorMemberType(std::vector<Type> params) {
    return Type::function(std::move(params), promiseOf(ambient()));
}

const MemberRow kSharedResourceRows[] = {
    {"create",
     [] {
         return ctorMemberType(
             {Type::function({}, ambient()), ambient()});
     },
     "create<T>(factory: () => T | (() => Promise<T>), "
     "methods?: object): Promise<SharedResource<T>>",
     "Creates a new, independent shared resource: `factory` runs exactly "
     "once on the resource's owner thread. T is inferred from the factory's "
     "return type (an async factory's resolved type). `methods` is an "
     "optional object of adapter functions `(resource, ...args) => ...` "
     "that add or override worker-local methods on the returned handle."},
    {"getOrCreate",
     [] {
         return ctorMemberType({Type::string(),
                                Type::function({}, ambient()), ambient()});
     },
     "getOrCreate<T>(key: string, factory: () => T | (() => Promise<T>), "
     "methods?: object): Promise<SharedResource<T>>",
     "Returns the shared resource for `(package, type, key)`: the first "
     "caller's factory runs exactly once on the owner thread and every "
     "concurrent or later caller shares the one instance (a failed factory "
     "is evicted, so the next call retries). The package and type "
     "identities are compiler-derived; only `key` is supplied. `methods` "
     "adapters are per-handle."},
};

/// True when `t` (after literal widening) is a concrete value type the
/// factory inference may settle on (the io precedent's probe rule).
bool isConcreteValue(const Type& t) {
    return !t.isUnknown() && !t.isError() && !isAmbientType(t) && !t.isVoid() &&
           !t.isUndefined();
}

}  // namespace

std::optional<Type> Analyzer::sharedResourceCtorMember(const std::string& prop) {
    return lookupMember(kSharedResourceRows, prop);
}

std::vector<std::string> sharedResourceCtorMemberNames() {
    return memberNames(kSharedResourceRows);
}

StdMemberDoc sharedResourceCtorMemberDoc(const std::string& prop) {
    return memberDoc(kSharedResourceRows, prop);
}

// -----------------------------------------------------------------------------
// Handle member typing (memberOfProbe hook, member_check.cpp)
// -----------------------------------------------------------------------------

std::optional<Type> Analyzer::sharedResourceHandleMember(const Type& ot,
                                                         const std::string& prop,
                                                         const SourceSpan& span) {
    if (!isSharedHandleType(ot)) return std::nullopt;
    const Type value = ot.parts.front();

    // Adapters added or overriding win over every other member, including
    // the built-in `release` and T's own methods. The adapter's first
    // parameter (the resource) is supplied by the handle itself, so the
    // callable member type drops it.
    if (const std::optional<Type> adapters = sharedAdaptersOf(ot)) {
        if (Shape* shape = shapeOf(*adapters)) {
            if (const Field* field = findField(shape, prop)) {
                Type ft = field->type;
                if (ft.isLiteral()) ft = ft.literalBaseType();
                if (ft.kind == TypeKind::Function && ft.parts.size() >= 2) {
                    std::vector<Type> params(ft.parts.begin() + 1,
                                             ft.parts.end() - 1);
                    Type stripped =
                        Type::function(std::move(params), ft.parts.back());
                    stripped.name = ft.name;
                    return stripped;
                }
                return ft;
            }
        }
    }

    // The default handle operation: drop this acquisition's reference
    // (idempotent; the last release destroys the resource on its owner
    // thread).
    if (prop == "release") {
        return Type::function({}, Type::undefined());
    }

    // A T method (or field): probe T's own member table and wrap a method
    // result in Promise<R> (an async T method already returns Promise<R>:
    // flattened, one level). A miss reports through T's table (CP3305 with
    // T's candidates); a non-function member reads through as declared.
    Type member = memberOfProbe(value, prop, span);
    if (member.isLiteral()) member = member.literalBaseType();
    if (member.kind == TypeKind::Function && !member.parts.empty()) {
        Type ret = member.parts.back();
        Type wrapped;
        if (isPromiseType(ret)) {
            wrapped = ret;
        } else if (ret.isVoid() || ret.isUndefined()) {
            wrapped = promiseOf(Type::voidType());
        } else {
            wrapped = promiseOf(ret.isLiteral() ? ret.literalBaseType() : ret);
        }
        std::vector<Type> params(member.parts.begin(), member.parts.end() - 1);
        Type fn = Type::function(std::move(params), wrapped);
        fn.name = member.name;
        return fn;
    }
    return member;
}

// -----------------------------------------------------------------------------
// Call-site hooks (call_check.cpp)
// -----------------------------------------------------------------------------

bool Analyzer::tryInferSharedResourceCall(CallExpr& call, MemberExpr& m,
                                          Type& out) {
    if (!m.object || m.object->kind != NodeKind::Identifier) return false;
    const auto& id = static_cast<const Identifier&>(*m.object);
    if (importedName(id.name) != kSharedResourceName) return false;
    Binding ctor;
    if (!lookup(id.name, ctor) || !ctor.isAmbient) return false;
    const bool isCreate = m.property == "create";
    if (!isCreate && m.property != "getOrCreate") {
        reportMemberMiss("SharedResource", m.property, m.span,
                         sharedResourceCtorMemberNames());
        inferArgs(call);
        out = withType(call, Type::error());
        return true;
    }
    const std::string api = "SharedResource." + m.property;

    auto arityError = [&](const std::string& message) {
        report(diagcode::kArityMismatch, call.span, message);
        inferArgs(call);
    };
    // Infers one argument with a contextual type recorded (the io
    // precedent's arrow-context mechanics) and returns its type.
    auto inferWithContext = [&](Expr& arg, const Type& contextual) {
        const bool contextualArrow = arg.kind == NodeKind::ArrowFunction &&
                                     contextual.kind == TypeKind::Function &&
                                     arg.nodeId != 0;
        if (contextualArrow) contextualArrowTypes_[arg.nodeId] = contextual;
        Type at = inferExpr(arg);
        if (contextualArrow) contextualArrowTypes_.erase(arg.nodeId);
        return at;
    };
    // The contextual `Promise<SharedResource<T>>` scan (the
    // io.fromCallback precedent): a unique unpublished Promise-typed
    // binding in the innermost scope whose value is a SharedResource
    // handle names T.
    auto contextualValue = [&]() -> std::optional<Type> {
        if (call.nodeId != 0) {
            const auto ctx = contextualArrowTypes_.find(call.nodeId);
            if (ctx != contextualArrowTypes_.end() && isPromiseType(ctx->second) &&
                ctx->second.parts.size() == 1 &&
                isSharedHandleType(ctx->second.parts.front()) &&
                !ctx->second.parts.front().parts.empty()) {
                Type cand = ctx->second.parts.front().parts.front();
                if (cand.isLiteral()) cand = cand.literalBaseType();
                if (isConcreteValue(cand)) return cand;
            }
        }
        if (!scopes_.empty()) {
            int candidates = 0;
            Type found;
            for (const auto& entry : scopes_.back()) {
                const Binding& b = entry.second;
                if (b.publish || b.declNodeId != 0 || b.isFunction) continue;
                if (!isPromiseType(b.type) || b.type.parts.size() != 1) continue;
                const Type handle = b.type.parts.front();
                if (!isSharedHandleType(handle) || handle.parts.empty()) continue;
                Type cand = handle.parts.front();
                if (cand.isLiteral()) cand = cand.literalBaseType();
                if (!isConcreteValue(cand)) continue;
                found = cand;
                ++candidates;
            }
            if (candidates == 1) return found;
        }
        return std::nullopt;
    };

    Expr* keyArg = nullptr;
    Expr* factoryArg = nullptr;
    Expr* methodsArg = nullptr;
    if (isCreate) {
        if (call.arguments.size() < 1 || call.arguments.size() > 3 ||
            !call.arguments.front()) {
            arityError("arity mismatch: SharedResource.create(factory, "
                       "methods?, cleanup?) takes one to three arguments");
            out = withType(call, promiseOf(ambient()));
            return true;
        }
        factoryArg = call.arguments.front().get();
        if (call.arguments.size() >= 2) methodsArg = call.arguments[1].get();
    } else {
        if (call.arguments.size() < 2 || call.arguments.size() > 4 ||
            !call.arguments[0] || !call.arguments[1]) {
            arityError("arity mismatch: SharedResource.getOrCreate(key, "
                       "factory, methods?, cleanup?) takes two to four arguments");
            out = withType(call, promiseOf(ambient()));
            return true;
        }
        keyArg = call.arguments[0].get();
        factoryArg = call.arguments[1].get();
        if (call.arguments.size() >= 3) methodsArg = call.arguments[2].get();
    }

    if (!call.typeArgs.empty()) {
        bool any = false;
        for (const auto& ta : call.typeArgs) {
            if (ta) {
                resolveType(*ta);
                any = true;
            }
        }
        if (any) {
            report(diagcode::kTypeMismatch, call.span,
                   "type mismatch: " + api +
                       " takes no explicit type argument; T is inferred "
                       "from the factory's return type");
        }
    }

    if (keyArg) {
        const Type keyType = inferExpr(*keyArg);
        checkAssign(keyType, Type::string(), keyArg->span, false);
    }

    // --- the factory: () => T | (() => Promise<T>) ----------------------------
    const Type factoryCtx = Type::function({}, ambient());
    const Type factoryType = inferWithContext(*factoryArg, factoryCtx);
    if (factoryType.kind == TypeKind::Function) {
        const std::size_t params = factoryType.parts.size() - 1;
        if (params != 0) {
            report(diagcode::kTypeMismatch, factoryArg->span,
                   "type mismatch: " + api +
                       "'s factory takes no parameters, got " +
                       std::to_string(params));
        }
    }
    std::optional<Type> value;
    if (factoryType.kind == TypeKind::Function && !factoryType.parts.empty()) {
        Type ret = factoryType.parts.back();
        if (isPromiseType(ret)) ret = promiseValue(ret);
        if (ret.isLiteral()) ret = ret.literalBaseType();
        if (isConcreteValue(ret)) value = ret;
    }
    if (!value) value = contextualValue();
    if (!value) {
        report(diagcode::kTypeMismatch, call.span,
               "type mismatch: " + api +
                   " cannot infer the resource type T; return a shareable "
                   "handle value from the factory (or annotate the binding "
                   "`Promise<SharedResource<T>>`)");
        value = ambient();
    }

    // --- the v1 shareable restriction -----------------------------------------
    const auto isShareable = [this](const Type& raw) {
        Type t = raw;
        if (t.isLiteral()) t = t.literalBaseType();
        if (isNativeHandleType(t) || isNativeClassType(t) ||
            isNativeRecordType(t)) {
            return true;
        }
        if (t.kind == TypeKind::Object) {
            // The std/network nominal transport markers ($network:TcpSocket
            // and friends - see the codegen spelling table).
            return t.name == "$network:TcpSocket" ||
                   t.name == "$network:TcpServer" ||
                   t.name == "$network:UdpSocket" ||
                   t.name == "$network:TlsSocket" ||
                   t.name == "$network:TlsServer";
        }
        if (t.kind != TypeKind::Class) return false;
        if (isSharedHandleType(t) || t.name == "Promise") return false;
        if (isByteBufferClass(t) || isByteDataClass(t) || isBufferClass(t) ||
            isTypedArrayClass(t) || isDataViewClass(t) ||
            isCollectionsClass(t) || isDateClass(t) || isStopwatchClass(t) ||
            isTextClass(t) || isUrlClass(t) || isEventEmitterType(t) ||
            isRegexClass(t)) {
            return true;
        }
        // A user class type (spec 15): a named class declaration.
        return findClass(t.name) != nullptr;
    };
    if (value && !isAmbientType(*value) && !isShareable(*value)) {
        report(diagcode::kTypeMismatch, call.span,
               "type mismatch: " + api + "'s resource type T must be a "
               "shareable handle type (a native-binding handle/class, a std "
               "handle type such as a TcpSocket, Buffer, Map or Date, or a "
               "user class), got '" +
                   pretty(*value) + "'");
    }

    const Type handlePlain = sharedHandleOf(*value, std::nullopt);
    const std::size_t cleanupIndex = keyArg ? 3 : 2;
    if (call.arguments.size() > cleanupIndex && call.arguments[cleanupIndex]) {
        Expr& cleanup = *call.arguments[cleanupIndex];
        const Type signature = inferWithContext(cleanup, Type::function({*value}, ambient()));
        if (signature.kind != TypeKind::Function || signature.parts.size() != 2) {
            report(diagcode::kTypeMismatch, cleanup.span,
                   api + " cleanup must be a function taking the underlying resource");
        } else {
            checkAssign(*value, signature.parts.front(), cleanup.span, false);
        }
    }

    // --- the methods adapters ---------------------------------------------------
    std::optional<Type> adaptersType;
    if (methodsArg &&
        methodsArg->kind != NodeKind::UndefinedLiteral &&
        methodsArg->kind != NodeKind::NullLiteral) {
        if (methodsArg->kind == NodeKind::ObjectLiteral) {
            auto& literal = static_cast<ObjectLiteral&>(*methodsArg);
            std::vector<Field> fields;
            for (auto& propPtr : literal.properties) {
                if (!propPtr) continue;
                ObjectProperty& prop = *propPtr;
                if (prop.value && prop.value->kind == NodeKind::SpreadElement) {
                    report(diagcode::kTypeMismatch, prop.span,
                           "type mismatch: " + api +
                               "'s methods adapters cannot spread another "
                               "object; enumerate the adapter functions");
                    continue;
                }
                const std::string name = adapterKey(prop);
                if (name.empty()) {
                    if (prop.value) inferExpr(*prop.value);
                    report(diagcode::kTypeMismatch, prop.span,
                           "type mismatch: " + api +
                               "'s methods adapters need static property "
                               "names (no computed keys)");
                    continue;
                }
                if (!prop.value) {
                    report(diagcode::kTypeMismatch, prop.span,
                           "type mismatch: " + api + "'s adapter '" + name +
                               "' needs a function value");
                    continue;
                }
                Expr& entry = *prop.value;
                Type entryType;
                if (entry.kind == NodeKind::ArrowFunction) {
                    auto& arrow = static_cast<ArrowFunction&>(entry);
                    if (arrow.params.empty()) {
                        report(diagcode::kTypeMismatch, entry.span,
                               "type mismatch: " + api + "'s adapter '" +
                                   name +
                                   "' must take the resource handle as its "
                                   "first parameter");
                        entryType = inferExpr(entry);
                        continue;
                    }
                    bool restSeen = false;
                    for (std::size_t i = 0; i < arrow.params.size(); ++i) {
                        const Parameter* p = arrow.params[i].get();
                        if (!p) continue;
                        if (p->isRest) restSeen = true;
                        if (i > 0 && !p->type) {
                            report(diagcode::kTypeMismatch,
                                   p->name ? p->name->span : entry.span,
                                   "type mismatch: " + api + "'s adapter '" +
                                       name +
                                       "' parameter " + std::to_string(i + 1) +
                                       " must be annotated (only the "
                                       "resource parameter is inferred)");
                        }
                    }
                    if (restSeen) {
                        report(diagcode::kTypeMismatch, entry.span,
                               "type mismatch: " + api + "'s adapter '" + name +
                                   "' cannot take a rest parameter in v1");
                    }
                    // The resource parameter is contextually the plain
                    // handle; later parameters keep their annotations.
                    std::vector<Type> ctxParams;
                    ctxParams.push_back(handlePlain);
                    for (std::size_t i = 1; i < arrow.params.size(); ++i) {
                        ctxParams.push_back(ambient());
                    }
                    entryType = inferWithContext(
                        entry, Type::function(std::move(ctxParams), ambient()));
                    if (entryType.kind == TypeKind::Function &&
                        entryType.parts.size() >= 2) {
                        const Type first = entryType.parts.front();
                        if (!isAmbientType(first) && !first.isUnknown() &&
                            !first.isError()) {
                            checkAssign(handlePlain, first, entry.span, false);
                        }
                    }
                } else {
                    entryType = inferExpr(entry);
                    if (entryType.isLiteral()) {
                        entryType = entryType.literalBaseType();
                    }
                    if (entryType.kind != TypeKind::Function ||
                        entryType.parts.size() < 2) {
                        report(diagcode::kTypeMismatch, entry.span,
                               "type mismatch: " + api + "'s adapter '" +
                                   name +
                                   "' must be a function (resource, "
                                   "...args) => ...");
                        continue;
                    }
                    const Type first = entryType.parts.front();
                    if (!isAmbientType(first) && !first.isUnknown() &&
                        !first.isError()) {
                        checkAssign(handlePlain, first, entry.span, false);
                    }
                    for (std::size_t i = 1; i + 1 < entryType.parts.size(); ++i) {
                        if (!isConcreteParam(entryType.parts[i])) {
                            report(diagcode::kTypeMismatch, entry.span,
                                   "type mismatch: " + api + "'s adapter '" +
                                       name + "' parameter " +
                                       std::to_string(i + 1) +
                                       " must have a concrete annotated type");
                            break;
                        }
                    }
                }
                if (entryType.kind == TypeKind::Function) {
                    bool dup = false;
                    for (const Field& f : fields) dup = dup || f.name == name;
                    if (!dup) fields.push_back(Field{name, entryType, false});
                }
            }
            adaptersType = makeObjectType(std::move(fields), false, false, {});
            withType(literal, *adaptersType);
        } else {
            const Type at = inferExpr(*methodsArg);
            Shape* shape = at.kind == TypeKind::Object ? shapeOf(at) : nullptr;
            if (shape == nullptr) {
                report(diagcode::kTypeMismatch, methodsArg->span,
                       "type mismatch: " + api +
                           "'s methods must be an object literal of adapter "
                           "functions (or a binding holding one)");
            } else {
                for (const Field& f : shape->fields) {
                    if (f.type.kind != TypeKind::Function ||
                        f.type.parts.size() < 2) {
                        report(diagcode::kTypeMismatch, methodsArg->span,
                               "type mismatch: " + api + "'s adapter '" +
                                   f.name +
                                   "' must be a function (resource, "
                                   "...args) => ...");
                        continue;
                    }
                    if (!isAmbientType(f.type.parts.front()) &&
                        !f.type.parts.front().isUnknown() &&
                        !f.type.parts.front().isError()) {
                        checkAssign(handlePlain, f.type.parts.front(),
                                    methodsArg->span, false);
                    } else {
                        report(diagcode::kTypeMismatch, methodsArg->span,
                               "type mismatch: " + api + "'s adapter '" +
                                   f.name +
                                   "'s resource parameter must be annotated "
                                   "`SharedResource<T>` (a binding-held "
                                   "adapters object gets no contextual "
                                   "handle type)");
                    }
                }
                adaptersType = at;
            }
        }
    }

    out = withType(call, promiseOf(sharedHandleOf(*value, adaptersType)));
    return true;
}

bool Analyzer::tryInferSharedResourceHandleCall(CallExpr& call, MemberExpr& m,
                                                Type& out) {
    if (!m.object) return false;
    const Type recv = typeOfExpr(*m.object);
    if (!isSharedHandleType(recv)) return false;

    if (!call.typeArgs.empty()) {
        for (const auto& ta : call.typeArgs) {
            if (ta) resolveType(*ta);
        }
        report(diagcode::kTypeMismatch, call.span,
               "type mismatch: shared resource method calls do not take "
               "explicit type arguments");
        inferArgs(call);
        out = withType(call, promiseOf(ambient()));
        return true;
    }

    // The member type recorded while inferring the callee (memberOfProbe
    // routed through sharedResourceHandleMember above): check the call
    // against it (arity, optional tails, argument types).
    const Type member = typeOfExpr(*call.callee);
    if (member.kind == TypeKind::Function && !member.parts.empty()) {
        FuncSig sig;
        sigFromFunctionType(member, sig);
        checkArgs(sig, call);
        out = withType(call, sig.ret);
        return true;
    }
    inferArgs(call);
    out = withType(call, ambient());
    return true;
}

void Analyzer::registerSharedMemoryImportTypes(const ImportDeclaration& decl) {
    if (decl.source != "std/concurrency") return;
    for (const auto& spec : decl.specifiers) {
        if (!spec) continue;
        const std::string local = spec->local.empty() ? spec->imported : spec->local;
        if (spec->imported == "SharedArrayBuffer")
            typeNames_[local] = Type::named(TypeKind::Class, kSharedBufferType);
        if (spec->imported == "SharedArray")
            typeNames_[local] = Type::named(TypeKind::Class, kSharedArrayType);
    }
}

bool Analyzer::declareSharedMemoryImport(const ImportDeclaration& decl,
                                         const ImportSpecifier& spec) {
    if (decl.source != "std/concurrency") return false;
    const char* canonical = nullptr;
    if (spec.imported == "SharedArrayBuffer") canonical = kSharedBufferCtor;
    if (spec.imported == "SharedArray") canonical = kSharedArrayCtor;
    if (spec.imported == "Atomics") canonical = kAtomicsNamespace;
    if (!canonical) return false;
    const std::string local = spec.local.empty() ? spec.imported : spec.local;
    declareBinding(local, Type::named(TypeKind::Class, canonical), spec.span,
                   BindingSpec{.isConst = true, .declNodeId = spec.nodeId});
    return true;
}

namespace {
bool sharedIndexType(const Type& input) {
    const Type t = input.isLiteral() ? input.literalBaseType() : input;
    return t.isNumber() || (isNativeInteger(t) &&
                              t.name != "i128" && t.name != "u128");
}
}  // namespace

Type Analyzer::inferSharedMemoryNew(NewExpr& n, const Type& ctor) {
    if (ctor.name != kSharedBufferCtor && ctor.name != kSharedArrayCtor)
        return Type::unknown();
    if (n.callee->kind == NodeKind::Identifier)
        usedNames_.insert(static_cast<const Identifier&>(*n.callee).name);
    setType(*n.callee, ctor);
    const bool buffer = ctor.name == kSharedBufferCtor;
    Type result = Type::named(TypeKind::Class,
                             buffer ? kSharedBufferType : kSharedArrayType);
    if (buffer ? !n.typeArgs.empty() : n.typeArgs.size() != 1) {
        report(diagcode::kInvalidTypeArgument, n.span,
               buffer ? "SharedArrayBuffer does not take type arguments"
                      : "SharedArray requires exactly one fixed-width integer type argument");
        return Type::error();
    }
    if (!buffer) {
        Type element = resolveType(*n.typeArgs[0]);
        if (!isSharedIntegerType(element)) {
            report(diagcode::kInvalidTypeArgument, n.span,
                   "SharedArray element type must be i8/u8/i16/u16/i32/u32/i64/u64");
            return Type::error();
        }
        result.parts.push_back(element);
    }
    if (n.arguments.empty() || n.arguments.size() > (buffer ? 1u : 3u)) {
        report(diagcode::kArityMismatch, n.span,
               buffer ? "SharedArrayBuffer expects byteLength"
                      : "SharedArray expects buffer, optional byteOffset and optional length");
        return Type::error();
    }
    for (std::size_t i = 0; i < n.arguments.size(); ++i) {
        if (!n.arguments[i]) continue;
        Type arg = inferExpr(*n.arguments[i]);
        const bool valid = !buffer && i == 0
                               ? arg.kind == TypeKind::Class && arg.name == kSharedBufferType
                               : sharedIndexType(arg);
        if (!valid && !arg.isError()) {
            report(diagcode::kTypeMismatch, n.arguments[i]->span,
                   !buffer && i == 0
                      ? "SharedArray requires the safe SharedArrayBuffer from std/concurrency"
                      : "SharedArray sizes and offsets must be numeric integers");
        }
    }
    return result;
}

bool Analyzer::tryInferAtomicsCall(CallExpr& call, MemberExpr& m, Type& out) {
    if (!m.object || m.object->kind != NodeKind::Identifier) return false;
    Binding binding;
    if (!lookup(static_cast<const Identifier&>(*m.object).name, binding) ||
        binding.type.name != kAtomicsNamespace) return false;
    setType(*m.object, binding.type);
    const std::string& name = m.property;
    const std::size_t arity = name == "load" ? 2u :
        name == "compareExchange" ? 4u :
        name == "store" || name == "add" || name == "sub" ||
        name == "and" || name == "or" || name == "xor" || name == "exchange" ? 3u : 0u;
    if (arity == 0) {
        reportMemberMiss("Atomics", name, m.span,
                         {"load", "store", "add", "sub", "and", "or", "xor",
                          "exchange", "compareExchange"});
        out = withType(call, Type::error());
        return true;
    }
    if (!call.typeArgs.empty() || call.arguments.size() != arity) {
        report(diagcode::kArityMismatch, call.span,
               "Atomics." + name + " expects " + std::to_string(arity) +
                   " arguments with no explicit type arguments");
        out = withType(call, Type::error());
        return true;
    }
    const Type array = inferExpr(*call.arguments[0]);
    if (array.kind != TypeKind::Class || array.name != kSharedArrayType ||
        array.parts.size() != 1) {
        report(diagcode::kTypeMismatch, call.arguments[0]->span,
               "Atomics requires a SharedArray<T> from std/concurrency");
        out = withType(call, Type::error());
        return true;
    }
    const Type index = inferExpr(*call.arguments[1]);
    if (!sharedIndexType(index))
        report(diagcode::kTypeMismatch, call.arguments[1]->span,
               "Atomics index must be a numeric integer");
    const Type& element = array.parts[0];
    for (std::size_t i = 2; i < arity; ++i) {
        Type value = inferExpr(*call.arguments[i]);
        if (value != element &&
            !(value.isLiteral() && nativeCanRepresentLiteral(element, value)) &&
            !value.isError()) {
            report(diagcode::kTypeMismatch, call.arguments[i]->span,
                   "Atomics value must have the SharedArray element type " + pretty(element));
        }
    }
    out = withType(call, element);
    return true;
}

namespace {
constexpr const char* kMessageChannel = "$messaging:Channel";
constexpr const char* kMessagePort = "$messaging:Port";
constexpr const char* kBroadcastChannel = "$messaging:Broadcast";

const char* messagingType(const std::string& exported) {
    if (exported == "MessageChannel") return kMessageChannel;
    if (exported == "MessagePort") return kMessagePort;
    if (exported == "BroadcastChannel") return kBroadcastChannel;
    return nullptr;
}

bool isMessagingType(const Type& value) {
    return value.kind == TypeKind::Class &&
           (value.name == kMessageChannel || value.name == kMessagePort ||
            value.name == kBroadcastChannel);
}

Type messagePortType(const Type& incoming, const Type& outgoing) {
    Type result = Type::named(TypeKind::Class, kMessagePort);
    result.parts = {incoming, outgoing};
    return result;
}
}  // namespace

void Analyzer::registerMessagingImportTypes(const ImportDeclaration& decl) {
    if (decl.source != "std/concurrency") return;
    for (const auto& spec : decl.specifiers) {
        if (!spec) continue;
        if (const char* name = messagingType(spec->imported)) {
            const std::string local = spec->local.empty() ? spec->imported : spec->local;
            typeNames_[local] = Type::named(TypeKind::Class, name);
        }
    }
}

bool Analyzer::declareMessagingImport(const ImportDeclaration& decl,
                                      const ImportSpecifier& spec) {
    if (decl.source != "std/concurrency") return false;
    const char* name = messagingType(spec.imported);
    if (!name) return false;
    const std::string local = spec.local.empty() ? spec.imported : spec.local;
    declareBinding(local, Type::named(TypeKind::Class, name), spec.span,
                   BindingSpec{.isConst = true, .declNodeId = spec.nodeId});
    return true;
}

Type Analyzer::resolveMessagingType(const Type& nominal, std::vector<Type> args,
                                    const SourceSpan& span) {
    if (!isMessagingType(nominal)) return Type::unknown();
    const bool broadcast = nominal.name == kBroadcastChannel;
    if (args.empty() || args.size() > (broadcast ? 1u : 2u)) {
        report(diagcode::kTypeMismatch, span,
               broadcast ? "BroadcastChannel requires one payload type"
                         : "MessageChannel and MessagePort require one or two payload types");
        return Type::error();
    }
    if (!broadcast && args.size() == 1) args.push_back(args.front());
    Type result = nominal;
    result.parts = std::move(args);
    return result;
}

Type Analyzer::inferMessagingNew(NewExpr& n, const Type& ctor) {
    if (!isMessagingType(ctor) || !ctor.parts.empty()) return Type::unknown();
    setType(*n.callee, ctor);
    if (ctor.name == kMessagePort) {
        report(diagcode::kTypeMismatch, n.span,
               "MessagePort endpoints are created by MessageChannel");
        return Type::error();
    }
    std::vector<Type> types;
    for (const auto& arg : n.typeArgs) if (arg) types.push_back(resolveType(*arg));
    const bool broadcast = ctor.name == kBroadcastChannel;
    if (n.arguments.size() != (broadcast ? 1u : 0u)) {
        report(diagcode::kArityMismatch, n.span,
               broadcast ? "BroadcastChannel expects a channel name" : "MessageChannel takes no arguments");
        return Type::error();
    }
    if (broadcast) {
        Type arg = inferExpr(*n.arguments.front());
        if (arg.isLiteral()) arg = arg.literalBaseType();
        if (arg != Type::string() && !arg.isError()) {
            report(diagcode::kTypeMismatch, n.arguments.front()->span,
                   "BroadcastChannel name must be a string");
        }
    }
    return resolveMessagingType(ctor, std::move(types), n.span);
}

std::optional<Type> Analyzer::messagingMember(const Type& receiver,
                                               const std::string& prop,
                                               const SourceSpan& span) {
    if (!isMessagingType(receiver) || receiver.parts.empty()) return std::nullopt;
    if (receiver.name == kMessageChannel) {
        if (prop == "port1") return messagePortType(receiver.parts[0], receiver.parts[1]);
        if (prop == "port2") return messagePortType(receiver.parts[1], receiver.parts[0]);
        reportMemberMiss("MessageChannel", prop, span, {"port1", "port2"});
        return Type::error();
    }
    const bool port = receiver.name == kMessagePort;
    if (prop == "postMessage") {
        return Type::function({receiver.parts.back()}, port ? Type::boolean() : Type::undefined());
    }
    if (prop == "close") return Type::function({}, Type::undefined());
    if (prop == "transfer" && port) return Type::function({}, receiver);
    if (prop == "on") return Type::function({Type::string(), Type::unknown()}, Type::undefined());
    reportMemberMiss(port ? "MessagePort" : "BroadcastChannel", prop, span,
                     port ? std::vector<std::string>{"postMessage", "close", "on", "transfer"}
                          : std::vector<std::string>{"postMessage", "close", "on"});
    return Type::error();
}

bool Analyzer::tryInferMessagingCall(CallExpr& call, MemberExpr& m, Type& out) {
    if (!m.object) return false;
    const Type receiver = typeOfExpr(*m.object);
    if (!isMessagingType(receiver) || receiver.parts.empty() || m.property != "on") return false;
    if (call.arguments.size() != 2 || call.arguments[0]->kind != NodeKind::StringLiteral) {
        report(diagcode::kTypeMismatch, call.span,
               "on expects a literal event name ('message' or 'error') and a listener");
        inferArgs(call);
        out = withType(call, Type::error());
        return true;
    }
    const auto& event = static_cast<const StringLiteral&>(*call.arguments[0]).value;
    if (event != "message" && event != "error") {
        report(diagcode::kTypeMismatch, call.span, "unknown messaging event '" + event + "'");
        inferArgs(call);
        out = withType(call, Type::error());
        return true;
    }
    const Type payload = event == "message" ? receiver.parts.front() : Type::string();
    FuncSig sig;
    sigFromFunctionType(Type::function({Type::string(), Type::function({payload}, Type::voidType())},
                                      Type::undefined()), sig);
    checkArgs(sig, call);
    out = withType(call, Type::undefined());
    return true;
}

}  // namespace cp3
