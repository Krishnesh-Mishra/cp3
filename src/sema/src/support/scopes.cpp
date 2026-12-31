// =============================================================================
// src/sema/src/support/scopes.cpp - scope stack, declaration tables and hoisting.
//
// Owns the lexical scope stack, `lookup`, the `declareBinding` /
// `declareAmbient` / `overrideBinding` primitives, the builtin global table,
// and the hoisting passes (`hoistType` / `hoistFunction` / `registerTypeParams`)
// that make later annotations visible to earlier ones (STYLE.md §8).
// =============================================================================
#include "detail/analyzer.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"

namespace cp3 {

namespace {

bool containsTypeQuery(const TypePtr& type);

bool containsTypeQuery(const TypeParamList& params) {
    return std::any_of(params.begin(), params.end(), [](const auto& param) {
        return param && (containsTypeQuery(param->constraint) ||
                         containsTypeQuery(param->defaultType));
    });
}

bool containsTypeQuery(const ParamList& params) {
    return std::any_of(params.begin(), params.end(), [](const auto& param) {
        return param && containsTypeQuery(param->type);
    });
}

bool containsTypeQuery(const TypeList& types) {
    return std::any_of(types.begin(), types.end(), [](const auto& type) {
        return containsTypeQuery(type);
    });
}

bool containsTypeQuery(const TypePtr& type) {
    if (!type) return false;
    switch (type->kind) {
        case NodeKind::TypeofType: return true;
        case NodeKind::NamedType:
            return containsTypeQuery(static_cast<const NamedType&>(*type).typeArgs);
        case NodeKind::UnionType:
            return containsTypeQuery(static_cast<const UnionType&>(*type).types);
        case NodeKind::ArrayType:
            return containsTypeQuery(static_cast<const ArrayType&>(*type).element);
        case NodeKind::TupleType:
            return containsTypeQuery(static_cast<const TupleType&>(*type).elements);
        case NodeKind::ParenthesizedType:
            return containsTypeQuery(static_cast<const ParenthesizedType&>(*type).inner);
        case NodeKind::KeyofType:
            return containsTypeQuery(static_cast<const KeyofType&>(*type).operand);
        case NodeKind::IndexedAccessType: {
            const auto& access = static_cast<const IndexedAccessType&>(*type);
            return containsTypeQuery(access.object) || containsTypeQuery(access.index);
        }
        case NodeKind::FunctionType: {
            const auto& fn = static_cast<const FunctionType&>(*type);
            return containsTypeQuery(fn.returnType) || containsTypeQuery(fn.params) ||
                   containsTypeQuery(fn.typeParams);
        }
        case NodeKind::ObjectType:
            for (const auto& member : static_cast<const ObjectType&>(*type).members) {
                if (!member) continue;
                if (member->kind == NodeKind::PropertySignature &&
                    containsTypeQuery(static_cast<const PropertySignature&>(*member).type)) {
                    return true;
                }
                if (member->kind == NodeKind::MethodSignature) {
                    const auto& method = static_cast<const MethodSignature&>(*member);
                    if (containsTypeQuery(method.returnType) || containsTypeQuery(method.params) ||
                        containsTypeQuery(method.typeParams)) return true;
                }
                if (member->kind == NodeKind::IndexSignature) {
                    const auto& index = static_cast<const IndexSignature&>(*member);
                    if (containsTypeQuery(index.keyType) || containsTypeQuery(index.valueType))
                        return true;
                }
            }
            return false;
        default:
            return false;
    }
}

}  // namespace

// =============================================================================
// Scope stack + name tables
// =============================================================================
void Analyzer::pushScope(bool restoreFlow) {
    scopes_.emplace_back();
    narrowedScopes_.push_back(narrowedMembersByKey_);
    narrowedBindingScopes_.push_back(narrowedBindingsByKey_);
    scopeRestoresFlow_.push_back(restoreFlow);
}

void Analyzer::popScope() {
    if (!scopes_.empty()) scopes_.pop_back();
    if (!narrowedScopes_.empty()) {
        narrowedMembersByKey_ = narrowedScopes_.back();
        narrowedScopes_.pop_back();
    }
    // The identifier narrowings are flow state, not scope state. A block
    // scope continues the same flow, so its narrowings stay; a branch scope
    // (an `if` arm) or a temporary scope (the right operand of `??`) forks
    // the flow, so the narrowings it established are undone when it closes.
    // What survives past an `if` is re-established by the branch merge (see
    // analyzeIf).
    if (!narrowedBindingScopes_.empty()) {
        if (!scopeRestoresFlow_.empty() && scopeRestoresFlow_.back()) {
            narrowedBindingsByKey_ = narrowedBindingScopes_.back();
        }
        narrowedBindingScopes_.pop_back();
    }
    if (!scopeRestoresFlow_.empty()) scopeRestoresFlow_.pop_back();
}

// The `countAsUse` rule: every read-position use of a binding counts as a
// use, but the pre-declaration lookups in `declareBinding` do not. The use
// count feeds unused-import reporting (a name that is never read anywhere
// in the unit's body is an unused import).
bool Analyzer::lookup(const std::string& name, Binding& out,
                      bool countAsUse) const {
    if (countAsUse) usedNames_.insert(name);
    for (std::size_t rev = 0; rev < scopes_.size(); ++rev) {
        const std::size_t scopeIndex = scopes_.size() - 1 - rev;
        const auto& scopeMap = scopes_[scopeIndex];
        const auto found = scopeMap.find(name);
        if (found != scopeMap.end()) {
            // Slice A capture marking: resolving below the innermost
            // function body's own scope means this reference sits inside a
            // nested function/arrow, which may rewrite the binding when a
            // later call runs it. Marking is not gated on `countAsUse`: an
            // assignment target inside a closure captures just as a read
            // does. `scopes_` is logically mutable here (cf. `usedNames_`).
            if (!funcScopeBases_.empty() &&
                scopeIndex < funcScopeBases_.back()) {
                Binding& stored = const_cast<Binding&>(found->second);
                stored.captured = true;
                if (stored.declNodeId != 0) {
                    capturedDeclIds_.insert(stored.declNodeId);
                }
            }
            out = found->second;
            // A binding-scoped narrowing recorded at an inner scope position
            // (e.g. `if (x === undefined) { x = 4; } return x + 1;`) survives
            // scope restores; consult it over the declared binding's live
            // view.
            const auto narrowed = narrowedBindingsByKey_.find(out.declNodeId);
            if (narrowed != narrowedBindingsByKey_.end() &&
                !narrowed->second.isError()) {
                out.type = narrowed->second;
            }
            return true;
        }
    }
    return false;
}

Binding* Analyzer::findBindingByDeclId(std::uint32_t declNodeId) {
    if (declNodeId == 0) return nullptr;
    for (auto scopeIt = scopes_.rbegin(); scopeIt != scopes_.rend();
         ++scopeIt) {
        for (auto& [name, binding] : *scopeIt) {
            (void)name;
            if (binding.declNodeId == declNodeId) return &binding;
        }
    }
    return nullptr;
}

std::vector<std::string> Analyzer::visibleNames() const {
    std::vector<std::string> names;
    std::unordered_set<std::string> seen;
    for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope) {
        for (const auto& entry : *scope) {
            if (seen.insert(entry.first).second) names.push_back(entry.first);
        }
    }
    return names;
}

void Analyzer::declareBinding(const std::string& name, const Type& type,
                              const SourceSpan& span, const BindingSpec& spec) {
    auto& scope = scopes_.back();
    auto existing = scope.find(name);
    if (existing != scope.end()) {
        // A `var` declaration replaces the `undefined`-typed placeholder the
        // hoisting pass inserted for it in this scope (spec §03).
        if (existing->second.hoistedVar && spec.isVar) {
            scope.erase(existing);
        } else if (existing->second.isFunction && spec.isFunction) {
            // Function overloading (spec §17): a second function with the same
            // name in the same scope is an overload set, not a duplicate. Record
            // every candidate signature so the call site can resolve against the
            // set; expose the name permissively otherwise. An identical
            // parameter signature is not an overload - it is a duplicate.
            if (spec.sig != nullptr && existing->second.sig.declNodeId != 0) {
                const FuncSig& a = existing->second.sig;
                const FuncSig* b = spec.sig;
                bool identical =
                    a.rest == b->rest && a.params.size() == b->params.size();
                for (std::size_t i = 0; identical && i < a.params.size(); ++i) {
                    if (!(a.params[i] == b->params[i])) identical = false;
                }
                if (identical && a.typeParams.size() == b->typeParams.size()) {
                    report(diagcode::kDuplicateDeclaration, span,
                           "duplicate declaration of '" + name + "'");
                    return;
                }
            }
            if (existing->second.overloads.empty() &&
                existing->second.sig.declNodeId != 0) {
                existing->second.overloads.push_back(existing->second.sig);
            }
            if (spec.sig) {
                existing->second.overloads.push_back(*spec.sig);
            }
            existing->second.type = ambient();
            existing->second.isFunction = false;
            return;
        } else {
            report(diagcode::kDuplicateDeclaration, span,
                   "duplicate declaration of '" + name + "'");
            return;
        }
    }
    Binding b;
    b.name = name;
    b.type = type;
    b.declaredType = type;
    b.isConst = spec.isConst;
    b.isFunction = spec.isFunction;
    b.isVar = spec.isVar;
    b.hoistedVar = spec.hoistedVar;
    b.isAmbient = isAmbientType(type);
    b.publish = spec.publish;
    b.declNodeId = spec.declNodeId;
    b.span = span;
    if (spec.sig) b.sig = *spec.sig;

    if (spec.publish && spec.declNodeId != 0) publishSymbol(b);
    scope.emplace(name, std::move(b));
}

void Analyzer::declareAmbient(const std::string& name, const SourceSpan& span,
                              std::uint32_t nodeId) {
    if (name.empty()) return;
    declareBinding(name, ambient(), span, BindingSpec{.declNodeId = nodeId});
}

// Imported names are bound at visit time, which is after the type
// pre-passes (`hoistType` / `hoistFunction` / `resolveClasses`) run. An
// imported class or interface must still be usable as an annotation in those
// positions, so the type-carry half of `declareImported` is applied here,
// before any pre-pass sees a statement. Value-side binding stays in
// `declareImported`, which runs later, in source order.
namespace {

// One parsed `<kind>|<name>[<part>]*` shape-label component (see `typeKey`).
// Returns false on malformed input (the shape then stays opaque and the
// binding keeps its declared type). `typeparam` is preserved verbatim so a
// generic shape still resolves through the instantiated path later.
bool parseImportedTypeKey(const std::string& s, std::size_t& pos, Type& out) {
    const auto kindEnd = s.find('|', pos);
    if (kindEnd == std::string::npos) return false;
    const std::string kind = s.substr(pos, kindEnd - pos);
    pos = kindEnd + 1;
    const auto nameEnd = s.find('|', pos);
    if (nameEnd == std::string::npos) return false;
    const std::string name = s.substr(pos, nameEnd - pos);
    pos = nameEnd + 1;
    std::vector<Type> parts;
    while (pos < s.size() && s[pos] == '<') {
        ++pos;
        Type part;
        if (!parseImportedTypeKey(s, pos, part)) return false;
        if (pos >= s.size() || s[pos] != '>') return false;
        ++pos;
        parts.push_back(std::move(part));
    }
    if (kind == "f64") out = Type::f64();
    else if (kind == "string") out = Type::string();
    else if (kind == "bool") out = Type::boolean();
    else if (kind == "undefined") out = Type::undefined();
    else if (kind == "null") out = Type::nullType();
    else if (kind == "void") out = Type::voidType();
    else if (kind == "unknown") out = Type::unknown();
    else if (kind == "error") out = Type::error();
    else if (kind == "array") {
        if (parts.size() != 1) return false;
        out = Type::array(std::move(parts[0]));
    } else if (kind == "union") out = Type::unionOf(std::move(parts));
    else if (kind == "nullable") {
        if (parts.size() != 1) return false;
        out = Type::nullable(std::move(parts[0]));
    } else if (kind == "object") {
        out = Type::named(TypeKind::Object, name);
        out.parts = std::move(parts);
    } else if (kind == "enum") {
        out = Type::named(TypeKind::Enum, name);
        out.parts = std::move(parts);
    } else if (kind == "class") {
        out = Type::named(TypeKind::Class, name);
        out.parts = std::move(parts);
    } else if (kind == "typeparam") {
        out = Type::named(TypeKind::TypeParam, name);
        out.parts = std::move(parts);
    } else if (kind == "function") {
        if (parts.empty()) return false;
        Type ret = std::move(parts.back());
        parts.pop_back();
        out = Type::function(std::move(parts), std::move(ret));
    } else if (kind == "native") {
        out = Type::native(name);
        out.parts = std::move(parts);
    } else {
        return false;
    }
    return true;
}

// Parse a `$o{name:typeKey,...}` shape label into a Shape record. False keeps
// the binding registered as an opaque handle (no member reads / spread).
bool registerObjectShapeLabel(Shape& out, const std::string& label) {
    if (label.size() < 4 || label.rfind("$o{", 0) != 0 || label.back() != '}') return false;
    std::vector<Field> fields;
    std::size_t pos = 3;
    const std::size_t end = label.size() - 1;
    while (pos < end) {
        const std::size_t colon = label.find(':', pos);
        if (colon == std::string::npos || colon >= end) return false;
        Field f;
        f.name = label.substr(pos, colon - pos);
        if (f.name.empty()) return false;
        if (f.name.back() == '?') { f.optional = true; f.name.pop_back(); }
        pos = colon + 1;
        if (!parseImportedTypeKey(label, pos, f.type)) return false;
        if (pos >= label.size() || label[pos] != ',') return false;
        ++pos;
        fields.push_back(std::move(f));
    }
    out.fields = std::move(fields);
    out.tuple = false;
    out.tupleElems.clear();
    out.hasIndex = false;
    out.indexType = Type();
    return true;
}

}  // namespace

void Analyzer::registerImportedObjectShape(const std::string& label) {
    if (label.size() < 4 || label.rfind("$o{", 0) != 0 || label.back() != '}') return;
    if (shapes_.find(label) != shapes_.end()) return;
    Shape shape;
    if (!registerObjectShapeLabel(shape, label)) return;
    shapes_.emplace(label, std::move(shape));
}

void Analyzer::preRegisterImportTypes() {
    if (imports_ == nullptr) return;
    // Two passes over the import table. First register every imported type's
    // placeholder before any body is re-registered, so an imported declaration
    // may name a sibling from the same module regardless of the (unordered)
    // iteration order of `imports_` - the same trick the per-declaration
    // placeholders above apply to self references, applied to the whole set.
    for (const auto& [name, binding] : *imports_) {
        if (name.empty()) continue;
        // An imported plain record (`$o{...}`) is usable in this TU exactly like
        // a locally declared one - register the shape label so member access
        // and spread see the fields.
        if (binding.type.kind == TypeKind::Object && binding.type.name.rfind("$o{", 0) == 0) {
            registerImportedObjectShape(binding.type.name);
        }
        if (!binding.isType) continue;
        // Register the name BEFORE re-resolving the declaration so the
        // declaration's own self-references (a class's `kids!: Frame[]`)
        // resolve instead of reporting CP3302 inside the import pre-pass.
        typeNames_.emplace(name,
                           binding.classDecl || binding.type.isUnknown()
                               ? Type::named(TypeKind::Class, name)
                               : binding.type);
    }
    // Second pass: re-register the declaration bodies against the complete
    // placeholder set (classes, then interfaces, then aliases, so the entries
    // most annotations refer to are real types by the time the rest resolve).
    const auto reRegister = [this](const std::string& name, const ImportedBinding& binding) {
        if (const auto* cls = binding.classDecl) {
            // Node IDs restart in every module. Resolve imported class
            // declarations under their local import names, preserving distinct
            // class models when different packages export the same spelling.
            const auto original = typeNames_.find(cls->name);
            const auto previous = original == typeNames_.end() ? std::optional<Type>{} :
                                  std::optional<Type>{original->second};
            typeNames_[cls->name] = Type::named(TypeKind::Class, name);
            importedClassOwnerSema_ = binding.classOwnerSema;
            resolveClass(*const_cast<ClassDeclaration*>(cls), /*publishBinding=*/false, name);
            importedClassOwnerSema_ = nullptr;
            if (previous) typeNames_[cls->name] = *previous;
            else typeNames_.erase(cls->name);
        } else if (const auto* iface = binding.interfaceDecl) {
            if (declaredTypes_.insert(iface->nodeId).second) {
                registerInterface(
                    *const_cast<InterfaceDeclaration*>(iface));
            }
        } else if (const auto* alias = binding.aliasDecl) {
            if (declaredTypes_.insert(alias->nodeId).second) {
                declareTypeAlias(*const_cast<TypeAliasDeclaration*>(
                    alias));
            }
        }
    };
    // Slice A: imported bodies are judged by their owning unit under its
    // own package config; re-resolving them here runs under this unit's
    // config, so the perf gate is suppressed for these passes (an
    // acknowledged imported alias still records its bit via the
    // suppressed gate's perfAcked marking).
    suppressPerfGate_ = true;
    for (const auto& [name, binding] : *imports_) {
        if (name.empty() || !binding.isType) continue;
        if (binding.classDecl == nullptr) continue;
        reRegister(name, binding);
    }
    for (const auto& [name, binding] : *imports_) {
        if (name.empty() || !binding.isType) continue;
        if (binding.interfaceDecl == nullptr) continue;
        reRegister(name, binding);
    }
    for (const auto& [name, binding] : *imports_) {
        if (name.empty() || !binding.isType) continue;
        if (binding.aliasDecl == nullptr) continue;
        reRegister(name, binding);
    }
    suppressPerfGate_ = false;
}

void Analyzer::declareImported(const std::string& name,
                               const ImportedBinding& binding,
                               const SourceSpan& span, std::uint32_t nodeId) {
    if (name.empty()) return;
    if (binding.isType) {
        // The imported declaration is usable in a type position. A class/enum
        // carries the nominal Class type binding (already set at the dep
        // boundary); an interface or alias was re-registered to a real
        // Object/union type in preRegisterImportTypes - keep it.
        if (!binding.interfaceDecl && !binding.aliasDecl) {
            typeNames_[name] = binding.classDecl || binding.type.isUnknown()
                                   ? Type::named(TypeKind::Class, name)
                                   : binding.type;
        }
    }
    if (!binding.isValue) {
        declareAmbient(name, span, nodeId);
        return;
    }
    if (!binding.isFunction) {
        // A class/enum is both a type and a constructor-like value. Register
        // the declared nominal type as the binding's type so `new C()` and
        // member reads/narrowing can see it. The TU of the owning module is
        // where the class specifically lives in the final binary; the value
        // binding here is still resolved per use site.
        const Type nominal = binding.classDecl ? Type::named(TypeKind::Class, name) : binding.type;
        typeNames_[name] = nominal;
        declareBinding(name, nominal, span,
                       BindingSpec{.declNodeId = nodeId});
        return;
    }

    FuncSig sig;
    sig.name = name;
    sig.typeParams = binding.typeParams;
    sig.params = binding.paramTypes;
    sig.optional = binding.paramOptional;
    sig.rest = binding.hasRest;
    sig.ret = binding.returnType;
    sig.annotatedReturn = true;
    sig.isAsync = binding.isAsync;
    sig.declNodeId = nodeId;
    declareBinding(name, Type::function(binding.paramTypes, binding.returnType),
                   span,
                   BindingSpec{.isFunction = true, .declNodeId = nodeId,
                               .sig = &sig});
}

void Analyzer::overrideBinding(const std::string& name, const Type& type,
                               const SourceSpan& span) {
    // Narrowing reads see `type`, but the binding keeps its declared type
    // (and constness) so assignment targets are checked against what was
    // declared, not the narrowed view.
    Binding existing;
    const bool had = lookup(name, existing, /*countAsUse=*/false);
    Binding b;
    b.name = name;
    b.type = type;
    b.declaredType = had ? (existing.declaredType.isUnknown()
                               ? existing.type
                               : existing.declaredType)
                         : type;
    b.isConst = had && existing.isConst;
    // Slice A: the shadow replaces the stored binding object, so carry the
    // capture mark across (the lookup above may itself have just set it).
    b.captured = had && existing.captured;
    b.declNodeId = had ? existing.declNodeId : 0;
    b.isAmbient = isAmbientType(type);
    b.publish = false;
    b.span = span;
    if (had && existing.declNodeId != 0) {
        narrowedBindingsByKey_[existing.declNodeId] = type;
    }
    scopes_.back()[name] = std::move(b);
}

bool isErrorClassName(const std::string& name) {
    static const std::unordered_set<std::string> kNames = {
        "Error",       "TypeError", "RangeError",     "SyntaxError",
        "ReferenceError", "EvalError", "URIError",    "AggregateError",
    };
    return kNames.count(name) != 0;
}

bool isBufferClassName(const std::string& name) { return name == "Buffer"; }

bool isErrorClass(const Type& t) {
    return t.kind == TypeKind::Class && isErrorClassName(t.name);
}

void Analyzer::declareBuiltins() {
    // The Error hierarchy is ambient and nominal (v0.2). Its members are
    // ordinary fields, and its constructor signatures are ordinary checked
    // signatures; codegen maps the class names onto cp3::Error.
    const SourceSpan none{};
    const auto errorType = Type::named(TypeKind::Class, "Error");
    const auto declareErrorClass =
        [this, &none, &errorType](const char* name, const char* base,
                                  std::vector<Type> ctors,
                                  std::vector<bool> optional) {
            const Type nominal = Type::named(TypeKind::Class, name);
            declareBinding(name, nominal, none, BindingSpec{.publish = false});
            typeNames_[name] = nominal;
            ClassInfo ci;
            ci.name = name;
            ci.baseName = base;
            ci.hasCtor = true;
            ci.ctorSig.name = "constructor";
            ci.ctorSig.params = std::move(ctors);
            ci.ctorSig.optional = std::move(optional);
            ci.ctorSig.ret = Type::voidType();
            const auto addField = [&ci](const char* field, const Type& type) {
                ClassMemberInfo m;
                m.name = field;
                m.type = type;
                ci.members.push_back(std::move(m));
            };
            addField("message", Type::string());
            addField("name", Type::string());
            addField("stack", Type::string());
            addField("cause", errorType);
            if (std::string(name) == "AggregateError") {
                addField("errors", Type::array(errorType));
            }
            ClassMemberInfo toString;
            toString.name = "toString";
            toString.isMethod = true;
            toString.type = Type::function({}, Type::string());
            toString.sig.name = "toString";
            toString.sig.ret = Type::string();
            toString.sig.annotatedReturn = true;
            ci.members.push_back(std::move(toString));
            classes_[name] = std::move(ci);
        };
    declareErrorClass("Error", "",
                      {Type::string(), ambient()}, {true, true});
    {
        // `Error.captureStackTrace(error, fn?)`: the one static surface the
        // Error class documents; sema resolves it like an ordinary static
        // method (call_check does the argument checking), codegen lowers it
        // to cp3::Error::captureStackTrace.
        ClassMemberInfo capture;
        capture.name = "captureStackTrace";
        capture.isStatic = true;
        capture.isMethod = true;
        capture.type = Type::function({errorType, ambient()}, Type::voidType());
        capture.sig.name = "captureStackTrace";
        capture.sig.params = {errorType, ambient()};
        capture.sig.optional = std::vector<bool>{false, true};
        capture.sig.ret = Type::voidType();
        classes_["Error"].members.push_back(std::move(capture));
    }
    declareErrorClass("TypeError", "Error",
                      {Type::string(), ambient()}, {true, true});
    declareErrorClass("RangeError", "Error",
                      {Type::string(), ambient()}, {true, true});
    declareErrorClass("SyntaxError", "Error",
                      {Type::string(), ambient()}, {true, true});
    declareErrorClass("ReferenceError", "Error",
                      {Type::string(), ambient()}, {true, true});
    declareErrorClass("EvalError", "Error",
                      {Type::string(), ambient()}, {true, true});
    declareErrorClass("URIError", "Error",
                      {Type::string(), ambient()}, {true, true});
    declareErrorClass("AggregateError", "Error",
                      {Type::array(errorType), Type::string(), ambient()},
                      {false, true, true});

    // Math and JSON are deliberately NOT here: docs/standard-library/04
    // requires `import Math from "std/math"` (and the JSON twin), the same as
    // every other std surface, so a bare `Math` is CP3301 with the exact
    // import statement as a suggestion (stdImportHint, std_check.cpp).
    static const char* const kGlobals[] = {
        "Object", "String",   "Boolean",
        "Array",  "parseTo", "isNaN", "isFinite",
        "print",  "worker",  "parallel", "syncParallel", "Promise", "Symbol",
        // The worker channel types (D80, spec 13): ambient generic types in
        // every unit. `Worker` also has a value binding, so `new Worker(...)`
        // resolves (the surface is checked in codegen/the CLI, which own the
        // module resolution the constructor needs).
        "Worker", "Thread", "WorkerPool", "PoolThread",
        // The core-language event type (D74, spec §14): a global builtin
        // exactly like `Promise` and the timers, no import required.
        "EventEmitter",
        // Core-language builtins tied to the event loop (spec §20, std/03):
        // no import required.
        "setTimeout", "setInterval", "clearTimeout", "clearInterval", "sleep",
        "queueMicrotask", "setImmediate",
        // `AbortController`/`AbortSignal` (JS globals): ambient like
        // `Promise`/`sleep`, no import required. Sema construct inference
        // and member typing live in std/network; emission spells the
        // network.hpp runtime types and pulls the header in only on use
        // (`needsNetwork_`). An `import ... from "std/network"` spelling
        // keeps working (the import binding shadows the ambient one).
        "AbortController", "AbortSignal",
        // Encoding/clone globals (stdlib §03): sema in call_check.cpp
        // (tryInferBase64Builtin / tryInferCloneBuiltin), codegen in
        // emit/call (emitBase64Builtin / emitCloneBuiltin).
        "atob", "btoa", "structuredClone",
        // `Date` as a global namespace/construct (stdlib §03): sema in
        // std/date, codegen emitDateNew/emitDateCall.
        "Date",
        // The std/collections family is deliberately NOT ambient: `Map`,
        // `Set`, `Queue`, and friends are stdlib classes that must be
        // imported (`import { Map } from "std/collections";`) before use,
        // in value and annotation positions alike. Member typing stays
        // name-keyed in std/collections/sema.cpp, codegen keyed on the
        // same nominal names, so imported uses are unaffected.
        // The JS-compat typed-array family (D69): ambient constructors, no
        // import required. The constructors themselves are checked in
        // src/language/typed-arrays/sema.cpp; codegen maps them to cp3/typed_array.hpp.
        "Int8Array", "Uint8Array", "Uint8ClampedArray", "Int16Array",
        "Uint16Array", "Int32Array", "Uint32Array", "Float32Array",
        "Float64Array", "BigInt64Array", "BigUint64Array", "ArrayBuffer",
        "SharedArrayBuffer", "DataView",
        // The Buffer/Blob/File family as language builtins (no import):
        // `Buffer.from(...)` statics and `new Blob(...)` / `new File(...)`
        // resolve against the ambient binding; member typing is name-keyed
        // on the nominal types in src/std/buffer/sema.cpp. A user value or
        // class named Buffer/Blob/File shadows the builtin (the `isAmbient`
        // gates in type_check / expr_check / buffer sema key on that).
        "Buffer", "Blob", "File",
    };
    for (const char* name : kGlobals) {
        declareBinding(name, ambient(), none, BindingSpec{.publish = false});
    }
    // The numeric constants the coercion rules are pinned against.
    declareBinding("NaN", Type::f64(), none, BindingSpec{.publish = false});
    declareBinding("Infinity", Type::f64(), none,
                   BindingSpec{.publish = false});
    // The family class names also resolve as type annotations (`Int8Array`,
    // `ArrayBuffer`, `DataView`, ...).
    for (const std::string& name : familyTypeNames()) {
        typeNames_.emplace(name, Type::named(TypeKind::Class, name));
    }
    // The std generic classes are declared in the binding tables of their
    // families (std/network, std/text, ...), which sema cannot
    // introspect; seed their nominal names here so annotation positions resolve
    // them the same way the call sites already do. The std/collections
    // family is deliberately NOT seeded: its names (value and type alike)
    // require `import { ... } from "std/collections";`.
    static const char* const kStdFamilyClasses[] = {
        "TcpSocket", "URL", "Buffer", "Blob", "File", "TextEncoder",
        "TextDecoder",
    };
    for (const char* name : kStdFamilyClasses) {
        typeNames_.emplace(name, Type::named(TypeKind::Class, name));
    }
    // The `std/date` class name resolves as a type annotation too (`let d:
    // Date`), matching the family names above; the VALUE still requires
    // `import Date from "std/date";`, which is where the import hint points.
    typeNames_.emplace("Date", Type::named(TypeKind::Class, "Date"));
    typeNames_.emplace("Stopwatch", Type::named(TypeKind::Class, "Stopwatch"));
    // `EventEmitter` resolves as a type annotation too: the ambient binding is
    // a constructor value, the nominal class type is what `new` produces
    // (D74; the members are typed in member_check.cpp).
    typeNames_.emplace("EventEmitter", Type::named(TypeKind::Class, "EventEmitter"));
    // `AbortController`/`AbortSignal` annotations resolve ambiently to the
    // same nominal network object types `new AbortController()` produces
    // (std/network construct inference), so `const cs: AbortController[]`
    // needs no import either.
    typeNames_.emplace("AbortController",
                       Type(TypeKind::Object, "$network:AbortController"));
    typeNames_.emplace("AbortSignal",
                       Type(TypeKind::Object, "$network:AbortSignal"));
    // The classes of the native/stdlib modules this program imports (std/*,
    // `import native`) register as type annotations too -- the nominal class
    // name is all a field annotation needs; member typing is checked when the
    // members are used. Without this, `sock: TcpSocket | undefined` fails with
    // CP3302 in annotation positions (D74 pattern).
    for (const NativeBinding& binding : options_.nativeBindings) {
        for (const NativeBoundClass& cls : binding.module.classes) {
            if (cls.name.empty()) continue;
            typeNames_.emplace(cls.name,
                               Type::named(TypeKind::Class, cls.name));
        }
    }
}

// =============================================================================
// Placeholder pre-pass
// =============================================================================
// `checkStmts` hoists the block's type declarations in source order, and the
// alias/interface resolution passes resolve the bodies they are given eagerly.
// That makes the *declaration* order decide whether `type Alias = PlainNode`
// (PlainNode declared later in the same block) resolves. Register every
// type name first — an opaque placeholder for aliases/interfaces (the same
// trick `declareTypeAlias`/`registerInterface` apply to their own names for
// self references) and a nominal Class type for classes — so resolution no
// longer depends on the order.
void Analyzer::placeholderTypeDecl(Stmt& s) {
    if (s.kind == NodeKind::ExportDeclaration) {
        auto& e = static_cast<ExportDeclaration&>(s);
        if (e.declaration) placeholderTypeDecl(*e.declaration);
        return;
    }
    switch (s.kind) {
        case NodeKind::ClassDeclaration: {
            auto& c = static_cast<ClassDeclaration&>(s);
            if (!c.name.empty()) {
                typeNames_.emplace(c.name, Type::named(TypeKind::Class, c.name));
            }
            return;
        }
        case NodeKind::InterfaceDeclaration: {
            auto& i = static_cast<InterfaceDeclaration&>(s);
            if (!i.name.empty()) typeNames_.emplace(i.name, Type::unknown());
            return;
        }
        case NodeKind::TypeAliasDeclaration: {
            auto& t = static_cast<TypeAliasDeclaration&>(s);
            if (!t.name.empty()) typeNames_.emplace(t.name, Type::unknown());
            return;
        }
        default:
            return;
    }
}

// =============================================================================
// Hoisting
// =============================================================================
void Analyzer::hoistType(Stmt& s) {
    // `export <declaration>` is wrapped in ExportDeclaration (Declaration
    // kind); the type machinery hangs off the *inner* declaration's nodeId,
    // so unwrap and hoist that instead of ignoring the statement.
    if (s.kind == NodeKind::ExportDeclaration) {
        auto& e = static_cast<ExportDeclaration&>(s);
        if (e.declaration) hoistType(*e.declaration);
        return;
    }
    switch (s.kind) {
        case NodeKind::InterfaceDeclaration: {
            registerInterface(static_cast<InterfaceDeclaration&>(s));
            declaredTypes_.insert(s.nodeId);
            return;
        }
        case NodeKind::EnumDeclaration: {
            auto& e = static_cast<EnumDeclaration&>(s);
            registerEnum(e);
            return;
        }
        case NodeKind::ClassDeclaration: {
            // Classes are nominal types (spec 15); a generic class is a type
            // constructor whose instantiations carry their type arguments in
            // the Type parts.
            auto& c = static_cast<ClassDeclaration&>(s);
            typeNames_[c.name] = Type::named(TypeKind::Class, c.name);
            declaredTypes_.insert(s.nodeId);
            return;
        }
        case NodeKind::TypeAliasDeclaration: {
            auto& t = static_cast<TypeAliasDeclaration&>(s);
            // A query needs the value declarations in scope. Keep the alias
            // placeholder and resolve its body when visiting the statement.
            if (containsTypeQuery(t.type) || containsTypeQuery(t.typeParams)) return;
            declareTypeAlias(t);
            return;
        }
        default:
            return;
    }
}

void Analyzer::hoistFunction(FunctionDeclaration& fn) {
    if (declaredFns_.count(fn.nodeId) != 0) return;
    declaredFns_.insert(fn.nodeId);

    // Generic functions (spec §16): the type parameters are registered before
    // the signature is built so `T` resolves to a TypeParam (carrying its
    // `extends` constraint in `parts[0]`) inside every annotation.
    registerTypeParams(fn.typeParams);

    FuncSig sig = buildSig(fn.name, fn.params, fn.returnType, &fn.span);
    sig.declNodeId = fn.nodeId;
    for (auto& tp : fn.typeParams) {
        if (!tp) continue;
        auto it = typeNames_.find(tp->name);
        if (it != typeNames_.end()) sig.typeParams.push_back(it->second);
    }
    if (fn.isAsync) {
        // spec §14: calling an async function yields a Promise. The annotation
        // is `Promise<T>`, and the body's `return` statements are checked
        // against T (the unwrapped value type).
        sig.isAsync = true;
        if (sig.annotatedReturn && isPromiseType(sig.ret)) {
            sig.asyncValueRet = promiseValue(sig.ret);
        } else if (sig.annotatedReturn && !sig.ret.isUnknown() && !sig.ret.isError()) {
            // Permissive: `async function f(): T` behaves like `Promise<T>`.
            sig.asyncValueRet = sig.ret;
            sig.ret = promiseOf(sig.ret);
        } else {
            sig.annotatedReturn = false;
            sig.ret = promiseOf(Type::unknown());
            sig.asyncValueRet = Type::unknown();
        }
    }
    Type fnType = Type::function(sig.params, sig.ret);
    declareBinding(fn.name, fnType, fn.span,
                   BindingSpec{.isConst = true, .isFunction = true,
                               .declNodeId = fn.nodeId, .sig = &sig});
    sigs_[fn.nodeId] = sig;
    publishFunction(sig, fn.name);
    publishDoc(fn.nodeId, fn.span);
    setType(fn, fnType);
}

void Analyzer::registerTypeParams(TypeParamList& typeParams) {
    for (auto& tp : typeParams) {
        if (!tp) continue;
        Type t = Type::named(TypeKind::TypeParam, tp->name);
        // Canonical slot layout everywhere: parts[0] = constraint-or-unknown,
        // parts[1] = default-or-unknown (`isUnknown()` spells "unset", so the
        // two slots are always distinguishable by index).
        Type constraintSlot = Type::unknown();
        Type defaultSlot = Type::unknown();
        if (tp->constraint) {
            Type constraint = resolveType(*tp->constraint);
            // Remember a named constraint's spelling so a violation diagnostic
            // can print `Shape` rather than the resolved shape's `object`.
            if (tp->constraint->kind == NodeKind::NamedType) {
                typeParamConstraintNames_[typeKey(constraint)] =
                    static_cast<NamedType&>(*tp->constraint).name;
            }
            constraintSlot = std::move(constraint);
        }
        if (tp->defaultType) {
            defaultSlot = resolveType(*tp->defaultType);
        }
        t.parts.push_back(std::move(constraintSlot));
        t.parts.push_back(std::move(defaultSlot));
        // Bind the name to the type parameter unless a real declared type
        // already owns it (a type parameter must never shadow `Point`, say).
        auto it = typeNames_.find(tp->name);
        if (it == typeNames_.end() || it->second.kind == TypeKind::TypeParam) {
            typeNames_[tp->name] = std::move(t);
        }
    }
}

// =============================================================================
// `var` hoisting (spec §03)
//
// A `var` binding belongs to the enclosing function scope (the module scope at
// the top level) and a read before its declaration sees `undefined`. This pass
// pre-declares every `var` name in the statement list - descending through
// nested blocks, loops and try/switch bodies, but never into nested functions -
// with type `undefined`. The real declaration later takes the placeholder's
// place (same scope) or shadows it (nested block); see declareBinding.
// =============================================================================
void Analyzer::hoistVars(StmtList& body) {
    for (auto& s : body) {
        if (s) hoistVarsIn(*s);
    }
}

void Analyzer::hoistVarBody(StmtPtr& body) {
    if (body) hoistVarsIn(*body);
}

void Analyzer::hoistVarsIn(Stmt& s) {
    // Pre-declare every name a binding pattern introduces. The generic
    // self-argument lambda recurses through nested patterns without needing a
    // separate member declaration.
    const auto hoistPattern = [this](auto&& self, Node* node) -> void {
        if (node == nullptr) return;
        switch (node->kind) {
            case NodeKind::Identifier: {
                const std::string& name =
                    static_cast<Identifier&>(*node).name;
                if (name.empty()) return;
                declareBinding(name, Type::undefined(), node->span,
                               BindingSpec{.isVar = true,
                                           .hoistedVar = true,
                                           .publish = false});
                return;
            }
            case NodeKind::ArrayPattern: {
                auto& p = static_cast<ArrayPattern&>(*node);
                for (auto& el : p.elements) self(self, el.get());
                self(self, p.rest.get());
                return;
            }
            case NodeKind::ObjectPattern: {
                auto& p = static_cast<ObjectPattern&>(*node);
                for (auto& prop : p.properties) {
                    if (prop) self(self, prop->value.get());
                }
                self(self, p.rest.get());
                return;
            }
            case NodeKind::AssignmentPattern: {
                self(self, static_cast<AssignmentPattern&>(*node).left.get());
                return;
            }
            case NodeKind::RestElement: {
                self(self, static_cast<RestElement&>(*node).argument.get());
                return;
            }
            default:
                return;
        }
    };
    switch (s.kind) {
        case NodeKind::VariableDeclaration: {
            auto& vd = static_cast<VariableDeclaration&>(s);
            if (vd.kind != VarKind::Var) return;
            for (auto& d : vd.declarations) {
                if (d) hoistPattern(hoistPattern, d->id.get());
            }
            return;
        }
        case NodeKind::BlockStatement: {
            for (auto& inner : static_cast<BlockStatement&>(s).body) {
                if (inner) hoistVarsIn(*inner);
            }
            return;
        }
        case NodeKind::IfStatement: {
            auto& n = static_cast<IfStatement&>(s);
            if (n.thenBranch) hoistVarsIn(*n.thenBranch);
            if (n.elseBranch) hoistVarsIn(*n.elseBranch);
            return;
        }
        case NodeKind::WhileStatement: {
            auto& n = static_cast<WhileStatement&>(s);
            if (n.body) hoistVarsIn(*n.body);
            return;
        }
        case NodeKind::DoWhileStatement: {
            auto& n = static_cast<DoWhileStatement&>(s);
            if (n.body) hoistVarsIn(*n.body);
            return;
        }
        case NodeKind::ForStatement: {
            auto& n = static_cast<ForStatement&>(s);
            if (n.init && n.init->kind == NodeKind::VariableDeclaration) {
                hoistVarsIn(*static_cast<Stmt*>(n.init.get()));
            }
            if (n.body) hoistVarsIn(*n.body);
            return;
        }
        case NodeKind::ForOfStatement: {
            auto& n = static_cast<ForOfStatement&>(s);
            if (n.left && n.left->kind == NodeKind::VariableDeclaration) {
                hoistVarsIn(*static_cast<Stmt*>(n.left.get()));
            }
            if (n.body) hoistVarsIn(*n.body);
            return;
        }
        case NodeKind::ForInStatement: {
            auto& n = static_cast<ForInStatement&>(s);
            if (n.left && n.left->kind == NodeKind::VariableDeclaration) {
                hoistVarsIn(*static_cast<Stmt*>(n.left.get()));
            }
            if (n.body) hoistVarsIn(*n.body);
            return;
        }
        case NodeKind::TryStatement: {
            auto& n = static_cast<TryStatement&>(s);
            if (n.tryBlock) hoistVarsIn(*n.tryBlock);
            if (n.handler && n.handler->body) hoistVarsIn(*n.handler->body);
            if (n.finallyBlock) hoistVarsIn(*n.finallyBlock);
            return;
        }
        case NodeKind::SwitchStatement: {
            auto& n = static_cast<SwitchStatement&>(s);
            for (auto& c : n.cases) {
                if (!c) continue;
                for (auto& inner : c->statements) {
                    if (inner) hoistVarsIn(*inner);
                }
            }
            return;
        }
        case NodeKind::LabeledStatement: {
            auto& n = static_cast<LabeledStatement&>(s);
            if (n.body) hoistVarsIn(*n.body);
            return;
        }
        default:
            // Function/class declarations are separate hoisting scopes; every
            // other statement kind binds no `var` names.
            return;
    }
}

}  // namespace cp3
