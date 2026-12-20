// =============================================================================
// src/sema/src/checks/native_check.cpp - the native interop surface (spec 19).
//
// `import native "id" as alias` binds a native binding's declarations under
// the alias: `alias.f(...)` is a call into the C++ library, and it is
// type-checked here against the parameter list the binding recorded - not
// against a C++ template wall.
//
// The binding models arrive with the compile options (the module resolver
// loaded them from `.cp3/native/<id>/native.json`); this unit owns the
// cp3-native policy: which member is a function, what its cp3 type is, and
// what a wrong argument says.
// =============================================================================
#include "detail/analyzer.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <span>
#include <utility>
#include <unordered_set>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_bindings.hpp"
#include "cp3/host/native_types.hpp"
#include "cp3/host/options.hpp"

namespace cp3 {

namespace {

// The cp3 type of a native function: its parameters and its return type.
Type nativeFunctionType(const NativeFunction& fn, Type result) {
    std::vector<Type> params;
    params.reserve(fn.params.size());
    for (const NativeParam& param : fn.params) params.push_back(param.type);
    return Type::function(params, std::move(result));
}

// The hint a wrong argument carries: what the C++ parameter really is.
std::string nativeConversionHint(const NativeParam& param) {
    switch (param.kind) {
        case NativeParamKind::CStr:
            return " (the C++ parameter is a `const char*`)";
        case NativeParamKind::ByteBuffer:
            return param.arrayParameter ? " (the C parameter is a byte array)"
                                        : " (the C parameter is a byte pointer plus a length)";
        case NativeParamKind::NumberArray:
            return param.arrayParameter ? " (the C parameter is a numeric array)"
                                        : " (the C parameter is a number pointer plus a length)";
        case NativeParamKind::MutableInt32Array:
            return " (the C parameter needs an i32[] or Int32Array and supplies the element count)";
        default:
            return "";
    }
}

}  // namespace

// The binding a native alias names, or nullptr.
const NativeModule* Analyzer::nativeModuleFor(const std::string& alias) const {
    const auto it = nativeAliases_.find(alias);
    return it == nativeAliases_.end() ? nullptr : it->second;
}

NativeScopeRef Analyzer::nativeScopeFor(const Expr& receiver) const {
    std::vector<std::string> path;
    const auto* root = nativeAccessPath(receiver, path);
    if (!root) return {};
    const auto& id = static_cast<const Identifier&>(*root);
    Binding binding;
    if (!lookup(id.name, binding, false) || !binding.isAmbient) return {};
    NativeScopeRef scope{nativeModuleFor(id.name)};
    for (const auto& part : path) scope = scope.child(part);
    return scope;
}

// The alias -> binding map, built before the statements are checked so a call
// may appear before its import. The alias itself is declared ambient here:
// the module resolver already reported a missing or broken binding, so the
// name must still resolve (no second, cascading error).
void Analyzer::collectNativeAliases(const Program& program) {
    for (const StmtPtr& stmt : program.body) {
        if (!stmt || stmt->kind != NodeKind::ImportDeclaration) continue;
        const auto& imp = static_cast<const ImportDeclaration&>(*stmt);
        if (imp.kind != ImportKind::Native) continue;
        const std::string alias = imp.alias.empty() ? imp.source : imp.alias;
        if (alias.empty()) continue;
        // v0.3.0 §4: `import native` requires a native-mode package. A
        // TypeScript package cannot bind a C library.
        declareAmbient(alias, imp.span, imp.nodeId);
        for (const NativeBinding& binding : options_.nativeBindings) {
            if (binding.id != imp.source) continue;
            nativeAliases_[alias] = &binding.module;
            registerNativeEnums(binding.module);
        }
    }
}

// The binding's enums join the enum table, so `dm.Color.Red` resolves to the
// enum type exactly like a cp3 `enum` declaration's member does.
void Analyzer::registerNativeEnums(const NativeModule& module) {
    for (const NativeEnum& en : module.enums) {
        EnumInfo info;
        info.name = nativeEnumType(module.id, en.cppQualified).name;
        for (const NativeEnumMember& member : en.members) {
            info.members.push_back(EnumMemberInfo{member.name, false});
        }
        enums_.emplace(info.name, std::move(info));
    }
}

// The cp3 type of one member of a binding: a function, a class or an enum.
// Type::error() means "not a native member": the receiver is not a native
// alias, so the caller keeps its own lowering.
Type Analyzer::nativeMemberType(MemberExpr& m) {
    if (!m.object) return Type::error();
    if (m.object->kind == NodeKind::MemberExpr) {
        const auto& owner = static_cast<const MemberExpr&>(*m.object);
        if (owner.object) {
            if (const auto scope = nativeScopeFor(*owner.object)) {
                if (const auto* cls = findNativeClass(scope, owner.property)) {
                    if (const auto* method = cls->findMethod(m.property, true)) {
                        inferExpr(*m.object);
                        return nativeFunctionType(*method, nativeCallResult(*method));
                    }
                }
            }
        }
    }
    const auto scope = nativeScopeFor(*m.object);
    if (!scope) return Type::error();
    inferExpr(*m.object);  // Publish the alias binding for editor queries.
    if (scope.child(m.property)) {
        if (assignTarget_) {
            report(diagcode::kInvalidAssignmentTarget, m.span, "a native header namespace is read-only");
            return Type::error();
        }
        return ambient();
    }
    return nativeMemberTypeOf(scope, m.property, m.span);
}

// The cp3 type of one member of a binding.
const NativeGlobal* Analyzer::nativeGlobalFor(const MemberExpr& member) const {
    return member.object ? findNativeGlobal(nativeScopeFor(*member.object), member.property) : nullptr;
}

Type Analyzer::nativeMemberTypeOf(NativeScopeRef scope,
                                  const std::string& name, const SourceSpan& span) {
    const auto& module = *scope.module;
    if (const auto* global = findNativeGlobal(scope, name)) return global->type;
    if (const NativeFunction* fn = findNativeFunction(scope, name)) {
        return nativeFunctionType(*fn, nativeCallResult(*fn));
    }
    if (const NativeBoundClass* cls = findNativeClass(scope, name)) {
        return nativeClassType(module.id, cls->cppQualified);
    }
    if (const NativeEnum* en = findNativeEnum(scope, name)) {
        return nativeEnumType(module.id, en->cppQualified);
    }
    if (const auto* en = findNativeEnumerator(scope, name)) {
        return nativeEnumType(module.id, en->cppQualified);
    }
    if (scope.index == 0) {
        for (const std::string& rejected : module.rejected) {
            constexpr std::string_view prefix = "function '";
            if (!rejected.starts_with(prefix)) continue;
            const auto end = rejected.find('\'', prefix.size());
            if (end == std::string::npos) continue;
            const auto qualified = std::string_view(rejected).substr(prefix.size(), end - prefix.size());
            if (qualified != name && !qualified.ends_with("::" + name)) continue;
            report(diagcode::kNativeUnknownMember, span,
                   "native binding '" + module.id + "' cannot expose " + rejected);
            return Type::error();
        }
    }
    const auto* node = scope.scope();
    report(diagcode::kNativeUnknownMember, span,
           (scope.index && node ? "the native header '" + node->label :
             "the native binding '" + module.id) + "' has no declaration named '" + name + "'");
    return Type::unknown();
}

// The argument check of a native call: the recorded parameter type, plus the
// conversion the binding records for it (cstr / byteBuffer / numberArray).
void Analyzer::checkNativeArgument(const NativeFunction& fn,
                                   const NativeArgSite& site) {
    const NativeParam& param = *site.param;
    if (param.kind == NativeParamKind::Callback) {
        if (site.type.isNull() && fn.queuedCallbackStopCpp.empty()) return;
        if (isNativeFunctionPointerType(param.type) && site.type.name != param.type.name) {
            report(diagcode::kNativeArgumentType, site.span,
                   "this callback returns native storage and requires a matching function pointer from C");
            return;
        }
        if (site.type.kind == TypeKind::Function) {
            // Function assignability elsewhere permits differing signatures.
            // The C ABI bridge cannot silently narrow callback arguments or
            // change their result, so compare every position here.
            if (site.type.parts.size() == param.type.parts.size()) {
                bool matches = true;
                for (std::size_t i = 0; i < site.type.parts.size(); ++i) {
                    const auto& expected = param.type.parts[i];
                    const auto& actual = site.type.parts[i];
                    const bool voidResult = i + 1 == site.type.parts.size() &&
                        (expected.isVoid() || expected.isUndefined()) &&
                        (actual.isVoid() || actual.isUndefined());
                    if (!voidResult && actual != expected && !actual.isError()) matches = false;
                }
                if (matches) return;
            }
            report(diagcode::kNativeArgumentType, site.span,
                   "native callback parameters and result must match the SDK's C signature");
            return;
        }
    }
    const auto typedArray = nativeTypedArrayName(param);
    if (!typedArray.empty() && site.type.kind == TypeKind::Class && site.type.name == typedArray) return;
    if (acceptsNativeArrayView(param, site.type)) return;
    if (site.type.isNull() && (isNativePointerType(param.type) || isNativeHandleType(param.type) ||
                              param.kind == NativeParamKind::RecordPointer || param.kind == NativeParamKind::FileHandle)) return;
    if (isNativePointerType(param.type) && !nativePointerBounded(param.type)) {
        const auto& element = param.type.parts.front();
        if ((element.isNative() || element.isNumber() || element.isBoolean() || isNativeEnumType(element)) &&
            wouldAccept(site.type, element, false)) return;
    }
    if (isNativePointerType(param.type) && isNativePointerType(site.type)) {
        const auto expected = nativeTypeCpp(param.type.name, kNativePointerTypePrefix);
        const auto actual = nativeTypeCpp(site.type.name, kNativePointerTypePrefix);
        if (expected == actual || expected == actual + " const") return;
    }
    if (std::find(param.implicitFrom.begin(), param.implicitFrom.end(), site.type) !=
        param.implicitFrom.end()) return;
    if (wouldAccept(site.type, param.type, false)) return;
    if (acceptsNativeHandle(param, site.type)) return;
    report(diagcode::kNativeArgumentType, site.span,
           "native call '" + fn.name + "': argument " +
               std::to_string(site.position) + " has type '" +
               pretty(site.type) + "', but parameter '" + param.name +
               "' expects '" + pretty(param.type) + "'" +
               nativeConversionHint(param));
}

// The whole call: the arity, then every argument.
void Analyzer::checkNativeCall(const CallExpr& call, const NativeFunction& fn, std::size_t skip) {
    const std::size_t given = call.arguments.size();
    const std::size_t expected = fn.params.size() - skip;
    const std::size_t required = std::max(skip, fn.requiredArgs()) - skip;
    if (given < required || (!fn.variadic && given > expected)) {
        report(diagcode::kArityMismatch, call.span,
               "arity mismatch: native function '" + fn.name + "' expects " +
                   (fn.variadic ? "at least " : "") + std::to_string(required) +
                   (required < expected ? " to " + std::to_string(expected) : "") + " argument" +
                   (expected == 1 ? "" : "s") + ", got " +
                   std::to_string(given));
    }
    for (std::size_t i = 0; i < call.arguments.size(); ++i) {
        Expr* arg = call.arguments[i].get();
        if (!arg) continue;
        if (arg->kind == NodeKind::SpreadElement) {
            // A C ellipsis needs each argument's concrete ABI type.
            inferArg(arg);
            report(diagcode::kArityMismatch, arg->span,
                   "a native call cannot take a spread argument: pass each argument explicitly");
            continue;
        }
        if (i < expected && fn.params[i + skip].kind == NativeParamKind::PointerArguments) {
            if (arg->kind != NodeKind::ArrayLiteral) {
                const Type type = inferExpr(*arg);
                if (type.kind != TypeKind::Null && !type.isError()) {
                    report(diagcode::kNativeArgumentType, arg->span,
                           "native pointer arguments require an inline array or null");
                }
                continue;
            }
            const auto& list = static_cast<const ArrayLiteral&>(*arg);
            for (const auto& element : list.elements) {
                if (!element || element->kind == NodeKind::SpreadElement) {
                    if (element) inferArg(element.get());
                    report(diagcode::kNativeArgumentType, arg->span,
                           "native pointer arguments cannot contain holes or spreads");
                    continue;
                }
                const Type type = inferExpr(*element);
                if (!type.isError() && !isNativePointerArgument(type)) {
                    report(diagcode::kNativeArgumentType, element->span,
                           "each native pointer argument needs a typed scalar, enum, or native handle");
                }
            }
            continue;
        }
        if (i < expected && fn.params[i + skip].kind == NativeParamKind::BufferRecord) {
            const auto& param = fn.params[i + skip];
            if (arg->kind != NodeKind::ObjectLiteral) {
                inferExpr(*arg);
                report(diagcode::kNativeArgumentType, arg->span,
                       "a native Buffer record needs an object literal");
                continue;
            }
            const auto& literal = static_cast<const ObjectLiteral&>(*arg);
            std::unordered_set<std::string> seen;
            for (const auto& prop : literal.properties) {
                if (!prop) continue;
                const auto name = nativePropertyName(*prop);
                const auto field = std::find_if(param.recordFields.begin(), param.recordFields.end(),
                    [&](const NativeField& field) { return field.name == name; });
                if (field == param.recordFields.end() || !prop->value || !seen.insert(name).second) {
                    report(diagcode::kNativeArgumentType, prop->span,
                           "unexpected or duplicate field of a native Buffer record");
                    if (prop->value) inferExpr(*prop->value);
                    continue;
                }
                const auto type = inferExpr(*prop->value);
                if (!wouldAccept(type, field->type, false)) {
                    report(diagcode::kNativeArgumentType, prop->span,
                           "native Buffer record field '" + name + "' expects '" +
                           pretty(field->type) + "'");
                }
            }
            for (const NativeField& field : param.recordFields) {
                if (!seen.contains(field.name)) {
                    report(diagcode::kNativeArgumentType, arg->span,
                           "missing native Buffer record field '" + field.name + "'");
                }
            }
            continue;
        }
        const bool arrow = i < expected && fn.params[i + skip].kind == NativeParamKind::Callback &&
                           arg->kind == NodeKind::ArrowFunction && arg->nodeId != 0;
        if (arrow) contextualArrowTypes_[arg->nodeId] = fn.params[i + skip].type;
        const Type at = inferExpr(*arg);
        if (arrow) contextualArrowTypes_.erase(arg->nodeId);
        if (i >= expected) {
            if (fn.variadic && !at.isError() && !isNativeVariadicArgument(at)) {
                report(diagcode::kNativeArgumentType, arg->span,
                       "native variadic call '" + fn.name + "': argument " +
                           std::to_string(i + 1) + " has unsupported type '" + pretty(at) +
                           "'; expected a number, boolean, string, enum, null, or native handle");
            }
            continue;
        }
        const NativeArgSite site{&fn.params[i + skip], at, i + 1, arg->span};
        checkNativeArgument(fn, site);
    }
}

// The member-call hook: `alias.f(...)` is a call into the binding.
Type Analyzer::nativeCallResult(const NativeFunction& fn, const CallExpr* call, std::size_t skip) {
    if (fn.manualCallbacks) {
        bool retained = call == nullptr;
        if (call) {
            for (std::size_t i = 0; i < call->arguments.size() && i + skip < fn.params.size(); ++i) {
                if (fn.params[i + skip].kind != NativeParamKind::Callback || !call->arguments[i]) continue;
                const auto* actual = out_.typeOf(call->arguments[i]->nodeId);
                if (actual && !actual->isNull() && !isNativeFunctionPointerType(*actual)) retained = true;
            }
        }
        if (retained) return nativeCallbackRegistrationType(fn.returnType);
    }
    if (fn.outputs.empty()) return fn.returnType;
    std::vector<Field> fields;
    fields.reserve(fn.outputs.size() + (fn.preserveOutputStatus ? 1 : 0));
    if (fn.preserveOutputStatus) fields.push_back({"status", fn.returnType});
    for (const auto& output : fn.outputs) fields.push_back({output.name, output.type});
    return makeObjectType(std::move(fields), false, false, {});
}

bool Analyzer::tryInferNativeCall(CallExpr& call, MemberExpr& m, Type& out) {
    if (!m.object) return false;
    if (m.property == "cast") {
        const Type pointer = inferExpr(*m.object);
        const auto opaque = isNativeHandleType(pointer) ? nativeTypeCpp(pointer.name, kNativeHandleTypePrefix) : "";
        if (isNativePointerType(pointer) || opaque == "void" || opaque == "void const") {
            if (call.typeArgs.size() != 1 || !call.typeArgs.front() || !call.arguments.empty()) {
                report(diagcode::kArityMismatch, call.span, "native pointer cast expects one scalar type argument and no values");
                inferArgs(call);
                out = withType(call, Type::error());
                return true;
            }
            const auto element = resolveType(*call.typeArgs.front());
            const auto* native = nativeById(element.name);
            if (!native && !element.isNumber() && !element.isBoolean()) {
                report(diagcode::kTypeMismatch, call.span, "native pointer cast requires a numeric or boolean type");
                out = withType(call, Type::error());
                return true;
            }
            const auto cpp = native ? native->cpp : element.isBoolean() ? "bool" : "double";
            out = withType(call, nativePointerCastType(pointer, element, cpp));
            return true;
        }
    }
    const auto selectOverload = [&](const NativeFunction& first, std::span<const NativeFunction> others,
                                    std::size_t skip = 0, bool classReceiver = false,
                                    bool readOnly = false) -> const NativeFunction* {
        if (others.empty() && (!readOnly || first.isConst)) return &first;
        struct Match {
            const NativeFunction* fn;
            std::size_t index;
            std::vector<int> ranks;
        };
        std::vector<Type> arguments;
        for (const auto& argument : call.arguments) {
            arguments.push_back(argument && argument->kind != NodeKind::ArrowFunction
                ? inferExpr(*argument) : Type::unknown());
        }
        std::vector<Match> viable;
        for (std::size_t i = 0; i <= others.size(); ++i) {
            const auto& fn = i == 0 ? first : others[i - 1];
            if (readOnly && !fn.isConst) continue;
            const auto arity = arguments.size() + skip;
            if (arity < fn.requiredArgs() || arity > fn.params.size() || fn.variadic) continue;
            Match match{&fn, i, {}};
            for (std::size_t arg = 0; arg < arguments.size(); ++arg) {
                const auto& actual = arguments[arg];
                const auto& param = fn.params[arg + skip];
                if (actual == param.type || (actual.isNull() && param.kind == NativeParamKind::Callback)) match.ranks.push_back(0);
                else if (actual.isLiteral() && defaultLiteralType(actual) == param.type) match.ranks.push_back(1);
                else if (wouldAccept(actual, param.type, false)) match.ranks.push_back(2);
                else if (acceptsNativeHandle(param, actual) || acceptsNativeArrayView(param, actual) ||
                         std::find(param.implicitFrom.begin(), param.implicitFrom.end(), actual) != param.implicitFrom.end() ||
                         (actual.kind == TypeKind::Class && actual.name == nativeTypedArrayName(param))) {
                    match.ranks.push_back(3);
                } else break;
            }
            if (match.ranks.size() == arguments.size()) {
                if (classReceiver) match.ranks.push_back(fn.isConst && !readOnly ? 1 : 0);
                viable.push_back(std::move(match));
            }
        }
        const auto dominates = [](const Match& lhs, const Match& rhs) {
            bool better = false;
            for (std::size_t i = 0; i < lhs.ranks.size(); ++i) {
                if (lhs.ranks[i] > rhs.ranks[i]) return false;
                better |= lhs.ranks[i] < rhs.ranks[i];
            }
            return better;
        };
        const Match* best = nullptr;
        for (const auto& match : viable) {
            if (std::any_of(viable.begin(), viable.end(), [&](const Match& other) {
                    return dominates(other, match);
                })) continue;
            if (best) {
                report(diagcode::kNativeArgumentType, call.span,
                       "ambiguous native overload for '" + first.name + "'; use explicit argument types");
                return nullptr;
            }
            best = &match;
        }
        if (!best) {
            report(diagcode::kNativeArgumentType, call.span, "no native overload matches '" + first.name + "'");
            return nullptr;
        }
        auto signature = nativeFunctionType(*best->fn, nativeCallResult(*best->fn));
        signature.name = kNativeOverloadTypePrefix + std::to_string(best->index);
        setType(m, signature);
        return best->fn;
    };
    if (m.object->kind == NodeKind::MemberExpr) {
        const auto& owner = static_cast<const MemberExpr&>(*m.object);
        if (owner.object) {
            if (const auto scope = nativeScopeFor(*owner.object)) {
                if (const auto* cls = findNativeClass(scope, owner.property)) {
                    if (const auto* method = cls->findMethod(m.property, true)) {
                        inferExpr(*m.object);
                        const auto* selected = selectOverload(*method, method->overloads);
                        if (selected) checkNativeCall(call, *selected);
                        out = withType(call, selected ? nativeCallResult(*selected, &call) : Type::error());
                        return true;
                    }
                }
            }
        }
    }
    if (m.property == "asArray" || m.property == "isNull" || m.property == "offset") {
        const Type pointer = inferExpr(*m.object);
        if (isNativePointerType(pointer)) {
            const bool array = m.property != "isNull";
            if (m.optional || !call.typeArgs.empty() || call.arguments.size() != (array ? 1u : 0u) ||
                (array && (!call.arguments.front() || call.arguments.front()->kind == NodeKind::SpreadElement))) {
                report(diagcode::kArityMismatch, call.span,
                       array ? "native pointer " + m.property + " expects one integer argument" : "native pointer isNull expects no arguments");
                inferArgs(call);
                out = withType(call, Type::error());
                return true;
            }
            if (array) {
                const Type length = inferExpr(*call.arguments.front());
                if (!isNativeInteger(length) && !length.isError() &&
                    !(length.isLiteral() && length.literalBase == TypeKind::F64 &&
                      length.numberRaw.find_first_of(".eE") == std::string::npos)) {
                    report(diagcode::kNativeArgumentType, call.span,
                           "native pointer " + m.property + " needs an integer element count");
                }
            }
            out = withType(call, m.property == "offset" ? pointer : array ? boundedNativePointerType(pointer) : Type::boolean());
            return true;
        }
    }
    const auto receiverType = out_.nodeTypes.find(m.object->nodeId);
    if (receiverType != out_.nodeTypes.end() &&
        (isNativeClassType(receiverType->second) || isNativeHandleType(receiverType->second))) {
        const bool readOnly = isNativeHandleType(receiverType->second) && receiverType->second.name.ends_with(" const");
        for (const auto& binding : options_.nativeBindings) {
            const auto* method = findNativeClassMethod(binding.module, receiverType->second, m.property);
            if (!method) continue;
            const auto* selected = selectOverload(*method, method->overloads, 0, true, readOnly);
            if (selected) checkNativeCall(call, *selected);
            out = withType(call, selected ? nativeCallResult(*selected, &call) : Type::error());
            return true;
        }
        if (isNativeClassType(receiverType->second)) return false;
    }
    const auto scope = nativeScopeFor(*m.object);
    const auto* module = scope.module;
    if (!scope) {
        if (m.object->kind != NodeKind::Identifier) return false;
        const auto& id = static_cast<const Identifier&>(*m.object);
        Binding receiver;
        if (!lookup(id.name, receiver, false) || !isNativeHandleType(receiver.type)) return false;
        for (const NativeBinding& binding : options_.nativeBindings) {
            const auto* method = findNativeMethod(binding.module, receiver.type, m.property);
            if (!method) continue;
            inferExpr(*m.object);
            const auto* selected = selectOverload(*method, method->overloads, 1);
            if (selected) checkNativeCall(call, *selected, 1);
            out = withType(call, selected ? nativeCallResult(*selected, &call, 1) : Type::error());
            return true;
        }
        if (m.property == "isNull" && call.arguments.empty()) {
            inferExpr(*m.object);
            out = withType(call, Type::boolean());
            return true;
        }
        return false;
    }
    inferExpr(*m.object);
    const NativeFunction* fn = findNativeFunction(scope, m.property);
    if (fn == nullptr) {
        const auto* cls = findNativeClass(scope, m.property);
        if (cls && !cls->constructors.empty()) {
            const auto* ctor = selectOverload(cls->constructors.front(),
                std::span<const NativeFunction>(cls->constructors).subspan(1));
            if (ctor) checkNativeCall(call, *ctor);
            out = withType(call, ctor ? ctor->returnType : Type::error());
            return true;
        }
        if (cls != nullptr && cls->plainRecord) {
            const Type type = nativeRecordType(module->id, cls->cppQualified);
            if (std::any_of(cls->fields.begin(), cls->fields.end(), [](const NativeField& field) {
                    return field.type.kind == TypeKind::Function;
                })) {
                report(diagcode::kTypeMismatch, call.span,
                       "a native record containing function pointers must be obtained from the SDK");
                inferArgs(call);
                out = withType(call, Type::error());
                return true;
            }
            if (call.arguments.size() != 1 ||
                call.arguments.front()->kind != NodeKind::ObjectLiteral) {
                report(diagcode::kTypeMismatch, call.span,
                       "native record '" + cls->name + "' expects one object literal");
                inferArgs(call);
                out = withType(call, Type::error());
                return true;
            }
            auto& literal = static_cast<ObjectLiteral&>(*call.arguments.front());
            std::unordered_set<std::string> seen;
            for (const auto& property : literal.properties) {
                if (!property) continue;
                const auto name = nativePropertyName(*property);
                const auto* field = findNativeField(*module, type, name);
                if (field == nullptr || !property->value ||
                    !seen.insert(name).second) {
                    report(diagcode::kTypeMismatch, property->span,
                           "expected a distinct named field and value for native record '" +
                           cls->name + "'");
                    if (property->value) inferExpr(*property->value);
                    continue;
                }
                const Type expected = field->arrayLength != 0 ? Type::array(field->type.parts.front()) : field->type;
                if (field->arrayLength != 0 && property->value->kind == NodeKind::ArrayLiteral) {
                    auto& array = static_cast<ArrayLiteral&>(*property->value);
                    checkArrayLiteral(array, expected);
                    if (std::none_of(array.elements.begin(), array.elements.end(), [](const auto& item) {
                            return item && item->kind == NodeKind::SpreadElement;
                        }) && array.elements.size() != field->arrayLength) {
                        report(diagcode::kTypeMismatch, array.span, "native array field initializer has the wrong length");
                    }
                    continue;
                }
                const Type value = inferExpr(*property->value);
                if (!wouldAccept(value, expected, false)) {
                    report(diagcode::kTypeMismatch, property->span,
                           "native field '" + name + "' expects '" + pretty(expected) + "'");
                }
            }
            if (cls->unionRecord && seen.size() != 1) {
                report(diagcode::kTypeMismatch, call.span, "a native union initializer needs exactly one field");
            }
            for (const auto& field : cls->fields) {
                if (cls->unionRecord) break;
                if (!seen.contains(field.name)) {
                    report(diagcode::kTypeMismatch, call.span,
                           "missing native field '" + field.name + "'");
                }
            }
            out = withType(call, type);
            return true;
        }
        // A class or an enum is not callable; anything else is a miss the
        // member read already reported (inferMember).
        if (findNativeClass(scope, m.property) != nullptr ||
            findNativeEnum(scope, m.property) != nullptr || scope.child(m.property)) {
            report(diagcode::kNotCallable, call.span,
                   "'" + module->id + "." + m.property +
                       "' is not a callable native declaration");
        } else {
            (void)nativeMemberTypeOf(scope, m.property, m.span);
        }
        inferArgs(call);
        out = withType(call, Type::error());
        return true;
    }
    if (fn->functionTemplate && !fn->templateParameters.empty()) {
        const auto& parameters = fn->templateParameters;
        if (call.typeArgs.size() > parameters.size() || call.arguments.size() != fn->params.size()) {
            report(diagcode::kArityMismatch, call.span, "incorrect native template argument count for '" + fn->name + "'");
            inferArgs(call);
            out = withType(call, Type::error());
            return true;
        }
        std::vector<Type> selected(parameters.size(), Type::unknown());
        for (std::size_t i = 0; i < call.typeArgs.size(); ++i) selected[i] = resolveType(*call.typeArgs[i]);
        std::vector<Type> actual;
        for (const auto& arg : call.arguments) actual.push_back(arg ? inferExpr(*arg) : Type::error());
        const auto find = [&](const Type& type) {
            return std::find_if(parameters.begin(), parameters.end(), [&](const auto& parameter) {
                return parameter.valueType.isUnknown() && parameter.name == type.name;
            });
        };
        bool valid = true;
        for (std::size_t i = 0; i < actual.size(); ++i) {
            const auto& type = fn->params[i].type;
            if (type.kind != TypeKind::TypeParam) continue;
            const auto parameter = find(type);
            if (parameter == parameters.end()) { valid = false; continue; }
            auto& deduction = selected[static_cast<std::size_t>(parameter - parameters.begin())];
            if (deduction.isUnknown() && !actual[i].isError()) deduction = defaultLiteralType(actual[i]);
        }
        for (std::size_t i = 0; i < selected.size(); ++i) {
            const auto& type = selected[i];
            const auto& parameter = parameters[i];
            const bool matches = parameter.valueType.isUnknown()
                ? (type.isNative() || type.isNumber() || type.isBoolean() || type.isString())
                : (type.isLiteral() && nativeCanRepresentLiteral(parameter.valueType, type));
            if (!matches) {
                report(diagcode::kNativeArgumentType, call.span,
                       "native template parameter '" + parameter.name + "' requires " +
                       (parameter.valueType.isUnknown() ? "a supported type" : "an integral literal of type " + pretty(parameter.valueType)));
                valid = false;
            }
        }
        const auto substitute = [&](const Type& type) {
            if (type.kind != TypeKind::TypeParam) return type;
            const auto parameter = find(type);
            return parameter == parameters.end() ? Type::error() : selected[static_cast<std::size_t>(parameter - parameters.begin())];
        };
        if (valid) {
            for (std::size_t i = 0; i < actual.size(); ++i) {
                const auto expected = substitute(fn->params[i].type);
                if (!wouldAccept(actual[i], expected, false)) {
                    report(diagcode::kNativeArgumentType, call.arguments[i]->span,
                           "native template argument expects '" + pretty(expected) + "'");
                    valid = false;
                }
            }
        }
        const Type result = substitute(fn->returnType);
        if (result.isError()) valid = false;
        if (valid) out_.nativeTemplateArguments[call.nodeId] = std::move(selected);
        out = withType(call, valid ? result : Type::error());
        return true;
    }
    if (fn->functionTemplate || fn->macroOperator) {
        Type selected = Type::unknown();
        if (call.typeArgs.size() == 1) selected = resolveType(*call.typeArgs.front());
        if (call.typeArgs.size() > 1 || call.arguments.size() != fn->params.size()) {
            report(diagcode::kArityMismatch, call.span,
                   "native generic '" + fn->name + "' expects one type and " +
                   std::to_string(fn->params.size()) + " arguments");
            inferArgs(call);
            out = withType(call, Type::error());
            return true;
        }
        std::vector<Type> actual;
        for (const auto& arg : call.arguments) {
            if (!arg || arg->kind == NodeKind::SpreadElement) {
                inferArg(arg.get());
                actual.push_back(Type::error());
            } else {
                actual.push_back(inferExpr(*arg));
            }
        }
        if (selected.isUnknown()) {
            for (const auto& type : actual) {
                if (!type.isLiteral() && !type.isError()) {
                    selected = type;
                    break;
                }
            }
            if (selected.isUnknown() && !actual.empty()) selected = actual.front().literalBaseType();
        }
        const bool valid = fn->macroOperator == 'i' ? isNativeInteger(selected) :
            selected.isNumber() || selected.isNative() ||
            (selected.isString() && (fn->functionTemplate || fn->macroOperator == '+'));
        if (!valid) {
            report(diagcode::kTypeMismatch, call.span,
                   "native generic '" + fn->name + "' needs a supported scalar type");
        } else {
            for (std::size_t i = 0; i < actual.size(); ++i) {
                const bool sameWidth = !actual[i].isNative() || actual[i].name == selected.name;
                if (actual[i].isError() || !sameWidth || !wouldAccept(actual[i], selected, false)) {
                    report(diagcode::kTypeMismatch, call.arguments[i]->span,
                           "native generic arguments must match '" + pretty(selected) + "'");
                }
            }
        }
        out = withType(call, valid ? selected : Type::error());
        return true;
    }
    const auto* selected = selectOverload(*fn, fn->overloads);
    if (selected) checkNativeCall(call, *selected);
    out = withType(call, selected ? nativeCallResult(*selected, &call) : Type::error());
    return true;
}

}  // namespace cp3
