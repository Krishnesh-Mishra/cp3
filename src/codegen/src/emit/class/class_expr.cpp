// =============================================================================
// src/codegen/src/emit/class_expr.cpp - class / interface / object expressions
// for the spec §15 object surface (STYLE.md §8).
//
// The expression side of the object surface, hooked from the generic emitters
// (emit/expr.cpp, emit/call.cpp, emit/stmt.cpp, emit/decl.cpp). Each entry point
// recognizes one model form and returns its C++ spelling; "" means "not a model
// form", so the caller keeps its own path (usually its unsupported-form
// diagnostic). The
// structs these expressions name are emitted by emit/class_decl.cpp (classes)
// and emit/class_shape.cpp (object / interface shapes).
// =============================================================================
#include "detail/generator/generator.h"

#include <cstddef>
#include <string>
#include <vector>

#include "detail/class/class_model.h"
#include "detail/class/class_walk.h"
#include "emit/class/auto_weak.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/mangle.h"
#include "detail/generator/type_map.h"

#include "cp3/diag/diagnostic_codes.hpp"

namespace cp3 {

using namespace detail;

namespace {

bool readsHeldClass(const Type& storage, const Type* narrowed) {
    if (!narrowed || narrowed->kind != TypeKind::Class) return false;
    // The storage shape decides whether a narrowed read unwraps. A plain
    // CycleRef field (shape ClassRef, the handle itself is the null
    // representation) reads bare, but a nullable field over a cycle class
    // is wrap-shaped: `Shape::Optional` spelling either `std::optional<H>`
    // or the counted `OptionalHandle<H>` (both expose `.value()`), so a
    // narrowed read must unwrap it exactly like a Ref/LocalRef field.
    // (The earlier cycle-collector exclusion returned bare storage for the
    // wrapped case too, which assigned the whole wrapper into a plain
    // handle slot.)
    const CppInfo slot = classify(storage);
    return (slot.shape == Shape::Optional || slot.shape == Shape::Maybe) &&
           stripNullish(storage) == *narrowed;
}

// A setter store (`c.value = v`, D21) as an expression: evaluates to the
// assigned value, like an assignment does.
std::string setterStoreText(const std::string& setter,
                            const std::string& value) {
    return "([&]{ auto cp3_v = " + value + "; " + setter +
           "(cp3_v); return cp3_v; }())";
}

// A generic class instantiation spelling (`::ns::Box<double>`); "" when an
// argument has no C++ spelling or the arity is wrong. `error` then names the
// reason.
std::string instanceSpelling(const ClassModel& cm,
                              const std::vector<Type>& args,
                              std::string& error) {
    if (cm.typeParams.empty()) return cm.cpp;
    if (args.size() != cm.typeParams.size()) {
        error = "generic class '" + cm.name + "' expects " +
                std::to_string(cm.typeParams.size()) +
                " type argument(s), got " + std::to_string(args.size());
        return std::string();
    }
    std::string out = cm.cpp + "<";
    for (std::size_t i = 0; i < args.size(); ++i) {
        const CppInfo ci = classify(args[i]);
        if (!ci.representable) {
            error = "the type argument '" + args[i].name + "' of class '" +
                    cm.name + "' has no C++ spelling";
            return std::string();
        }
        if (i != 0) out += ", ";
        out += ci.cpp;
    }
    return out + ">";
}

// A detached interface method value (`let f = shape.area`): binds the wrapper
// and calls the generated `cp3_m_<name>` thunk with its adapted object.
std::string detachedInterfaceMethodLambda(const ObjectFieldModel& f,
                                          const std::string& recv) {
    std::string ret = "void";
    if (!f.type.parts.empty()) {
        const CppInfo rc = classify(f.type.parts.back());
        if (rc.representable) ret = rc.cpp;
    }
    std::vector<std::string> params;
    std::vector<std::string> names;
    for (std::size_t i = 0; i + 1 < f.type.parts.size(); ++i) {
        const CppInfo pc = classify(f.type.parts[i]);
        const std::string pname = "cp3_a" + std::to_string(i);
        params.push_back((pc.representable ? pc.cpp : std::string("auto")) +
                         " " + pname);
        names.push_back(pname);
    }
    const std::string rest =
        names.empty() ? std::string() : ", " + joinStrings(names, ", ");
    return "([cp3_r = (" + recv + ")](" + joinStrings(params, ", ") +
           ") -> " + ret + " { return cp3_r.cp3_m_" + mapIdent(f.name) +
           "(cp3_r.cp3_obj.get()" + rest + "); })";
}

// Pack the trailing call arguments into one array for a rest parameter.
std::vector<std::string> packRestArgs(const std::vector<std::string>& args,
                                      std::size_t restAt,
                                      const std::string& elem) {
    std::vector<std::string> out;
    for (std::size_t i = 0; i < restAt && i < args.size(); ++i) {
        out.push_back(args[i]);
    }
    std::vector<std::string> tail;
    for (std::size_t i = restAt; i < args.size(); ++i) tail.push_back(args[i]);
    out.push_back("::cp3::runtime::makeArray<" + elem + ">(std::vector<" +
                  elem + ">{" + joinStrings(tail, ", ") + "})");
    return out;
}

}  // namespace

namespace {

// Stage 2 auto-weak (see emit/class_decl.cpp): storeText(m, ...) has no
// owner class, so its callers push the declaring class name for the call.
std::vector<std::string> g_autoWeakStoreOwnerStack;

bool storeIsAutoWeak(const SemaResult& sema, const ClassMemberModel& m) {
    if (g_autoWeakStoreOwnerStack.empty()) return false;
    const ClassModel* cm =
        ModelRegistry::get().classByName(g_autoWeakStoreOwnerStack.back());
    return cm != nullptr && isAutoWeakField(sema, *cm, m.name);
}

}  // namespace

// One store of `value` into the lvalue (an instance or static field). A weak
// field stores through `WeakRef::operator=` / `.reset()`; an optional field
// folds a nullish store into `std::nullopt`; `%=` reuses the `%` lowering.
std::string Generator::storeText(const ClassMemberModel& m,
                                 const std::string& lvalue,
                                 const AssignmentExpr& a,
                                 const std::string& value) {
    // The model type comes from the structural annotation re-parse, which
    // cannot see aliases; fall back to sema's resolved annotation type when the
    // model type has no spelling (a weak field alias needs the pointee).
    Type memberType = m.type;
    if (m.field && m.field->type && !classify(memberType).representable) {
        if (auto resolved = typeOfNode(*m.field->type)) memberType = *resolved;
    }
    const bool nullish = isNullishLiteral(*a.value);
    // Spec 04 (TS parity): a number-backed enum flowing into an ordinary
    // number field is read through `static_cast<double>` at the boundary.
    // `value` is a const reference; `stored` is the local mutable text.
    std::string stored = value;
    if (classify(memberType).shape == Shape::Number && a.value != nullptr &&
        classify(effectiveType(*a.value)).shape == Shape::Enum) {
        stored = "static_cast<double>(" + stored + ")";
    }
    // Ctor-param sink move (escape_analysis.cpp): a by-value string or DAG
    // ctor parameter admitted to lastUseMoveDecls_ has exactly one read in
    // its region, this plain store's bare RHS identifier, so the store
    // moves it instead of copying. Re-checked here fail-closed: plain
    // `=` only, a bare identifier value resolving by node id to an
    // admitted, non-borrowed binding, and a matching plain data field.
    if (a.op == AssignOp::Assign && a.value != nullptr &&
        a.value->kind == NodeKind::Identifier && m.field && !m.isWeak &&
        !m.isStatic && !storeIsAutoWeak(sema_, m)) {
        const auto resolved = sema_.resolvedBindings.find(a.value->nodeId);
        if (resolved != sema_.resolvedBindings.end() &&
            lastUseMoveDecls_.count(resolved->second) != 0 &&
            nonOwningParamDecls_.count(resolved->second) == 0) {
            const auto symbol = sema_.symbols.find(resolved->second);
            if (symbol != sema_.symbols.end() && symbol->second.type == memberType &&
                (memberType.kind == TypeKind::String ||
                 stripNullish(memberType).kind == TypeKind::Class)) {
                stored = "std::move(" + stored + ")";
            }
        }
    }
    // A proven auto-weak field stores through WeakRef exactly like a
    // manual `weak` field (see memberFieldText in class_decl.cpp).
    if ((m.isWeak || storeIsAutoWeak(sema_, m)) &&
        (a.op == AssignOp::Assign)) {
        if (nullish) return "(" + lvalue + ".reset())";
        // A weak store accepts either a strong handle or the optional result
        // of a weak read (`Node | undefined`). An empty optional clears the
        // link; a present one stores its strong handle.
        const CppInfo vci = classify(effectiveType(*a.value));
        const detail::WeakPointee pointee = weakPointee(memberType);
        if ((vci.shape == Shape::Optional || vci.shape == Shape::Maybe) &&
            !pointee.empty()) {
            const bool maybe = vci.shape == Shape::Maybe;
            const std::string has = maybe ? ".hasValue()" : ".has_value()";
            const std::string held = maybe ? "cp3_w.value()" : "(*cp3_w)";
            return "([&]{ const auto& cp3_w = (" + stored + "); return (" +
                   lvalue + " = cp3_w" + has +
                   " ? " + weakRefCpp(pointee) + "(" + held +
                   ") : " + weakRefCpp(pointee) + "()); }())";
        }
        return "(" + lvalue + " = " + stored + ")";
    }
    switch (a.op) {
        case AssignOp::Assign: {
            const CppInfo ci = classify(memberType);
            if (nullish && (ci.shape == Shape::Optional ||
                            ci.shape == Shape::Maybe)) {
                return "(" + lvalue + " = std::nullopt)";
            }
            return "(" + lvalue + " = " + stored + ")";
        }
        case AssignOp::Add: return "(" + lvalue + " += " + stored + ")";
        case AssignOp::Subtract: return "(" + lvalue + " -= " + stored + ")";
        case AssignOp::Multiply: return "(" + lvalue + " *= " + stored + ")";
        case AssignOp::Divide: return "(" + lvalue + " /= " + stored + ")";
        case AssignOp::Modulo:
            return "(" + lvalue + " = " + modCall(lvalue, *a.value, stored) + ")";
        case AssignOp::Power:
            return "(" + lvalue + " = std::pow(" + lvalue + ", " + stored + "))";
        default:
            return std::string();
    }
}

// -----------------------------------------------------------------------------
// Construction + member access
// -----------------------------------------------------------------------------

// `new C(...)` / `Error(...)`: the built-in Error hierarchy has a fixed
// constructor surface. The options object is a compile-time shape, so its
// `cause` property is lowered to the runtime constructor's cause argument.
std::string Generator::emitErrorCtor(const ExprList& args, const ClassModel& cm,
                                     const SourceSpan& span) {
    auto propertyValue = [](const ObjectLiteral& lit,
                            const std::string& wanted) -> const Expr* {
        for (const auto& p : lit.properties) {
            if (!p || p->computed) continue;
            if (keyNameOf(p->key.get()) != wanted) continue;
            return p->value ? p->value.get() : p->key.get();
        }
        return nullptr;
    };
    auto causeText = [&](const Expr* options) -> std::string {
        if (options == nullptr ||
            options->kind == NodeKind::UndefinedLiteral ||
            options->kind == NodeKind::NullLiteral) {
            return "nullptr";
        }
        if (options->kind != NodeKind::ObjectLiteral) {
            sink_.error(diagcode::kTypeMismatch, options->span,
                        "the Error options argument must be an object literal "
                        "with an optional `cause` property");
            return "nullptr";
        }
        const auto& lit = static_cast<const ObjectLiteral&>(*options);
        const Expr* cause = propertyValue(lit, "cause");
        if (cause == nullptr || cause->kind == NodeKind::UndefinedLiteral ||
            cause->kind == NodeKind::NullLiteral) {
            return "nullptr";
        }
        return expr(*cause);
    };

    const bool aggregate = cm.name == "AggregateError";
    std::vector<std::string> texts;
    if (aggregate) {
        if (!args.empty() && args[0]) {
            texts.push_back(expr(*args[0]));
        } else {
            texts.push_back(
                "std::vector<::cp3::runtime::Ref<::cp3::Error>>()");
        }
        if (args.size() > 1 && args[1]) {
            texts.push_back(expr(*args[1]));
        } else {
            texts.push_back("std::string()");
        }
        if (args.size() > 2) texts.push_back(causeText(args[2].get()));
    } else {
        if (!args.empty() && args[0]) {
            texts.push_back(expr(*args[0]));
        } else {
            texts.push_back("std::string()");
        }
        if (args.size() > 1) texts.push_back(causeText(args[1].get()));
    }
    (void)span;
    return "::cp3::runtime::makeRef<" + cm.cpp + ">(" +
           joinStrings(texts, ", ") + ")";
}

std::string Generator::emitErrorCall(const CallExpr& c,
                                     const ClassModel& cm) {
    return emitErrorCtor(c.arguments, cm, c.span);
}

// `new C(...)`: a registered class behind a `Ref<T>` handle. "" when the callee
// is not a class of this unit (the network / family / emitter hooks run first).
std::string Generator::emitModelNew(const NewExpr& n, bool byValue) {
    if (!n.callee || n.callee->kind != NodeKind::Identifier) return std::string();
    const std::string name = static_cast<const Identifier&>(*n.callee).name;
    const ClassModel* cm = ModelRegistry::get().classByName(name);
    if (cm == nullptr) return std::string();
    needsRef_ = true;
    if (cm->builtin) return byValue ? std::string() : emitErrorCtor(n.arguments, *cm, n.span);
    std::vector<Type> instArgs;
    if (cm->decl) {
        for (const auto& ta : n.typeArgs) {
            if (ta) instArgs.push_back(modelTypeFromTypeNode(*ta));
        }
        // A bare `new Box(...)` fills from the declared parameter defaults
        // (`<T = U>`), so the struct spelling is stable instead of rejected.
        // Missing arguments with no declared default are spelled `undefined`
        // (the v0.2.2 `new Box()` ≡ `new Box<undefined>()` rule).
        for (std::size_t i = instArgs.size(); i < cm->decl->typeParams.size();
             ++i) {
            const auto& tp = cm->decl->typeParams[i];
            if (tp && tp->defaultType) {
                instArgs.push_back(modelTypeFromTypeNode(*tp->defaultType));
            } else {
                instArgs.push_back(Type::undefined());
            }
        }
    } else {
        for (const auto& ta : n.typeArgs) {
            if (ta) instArgs.push_back(modelTypeFromTypeNode(*ta));
        }
    }
    std::string error;
    const std::string self = instanceSpelling(*cm, instArgs, error);
    if (self.empty()) {
        // D25: a generic class needs explicit type arguments, and they must
        // match the declaration.
        sink_.error(diagcode::kInvalidTypeArgument, n.span, error);
        return std::string();
    }
    // A spread argument stands for the constructor's arguments, so the call
    // is dispatched on the array's length instead of being spelled out.
    std::size_t spreadAt = n.arguments.size();
    for (std::size_t i = 0; i < n.arguments.size(); ++i) {
        const Expr* arg = n.arguments[i].get();
        if (!arg || arg->kind != NodeKind::SpreadElement) continue;
        spreadAt = i;
        break;
    }
    if (spreadAt < n.arguments.size()) {
        if (byValue) return std::string();
        if (spreadAt + 1 != n.arguments.size()) {
            sink_.error(diagcode::kInvalidArgumentValue, n.span,
                        "a spread argument must be the last argument of a "
                        "constructor call");
            return std::string();
        }
        return newSpreadText(*cm, self, n.arguments, spreadAt);
    }
    // The constructor's parameters (for optional-argument lowering below).
    const ClassModel* ctorOwner = nullptr;
    const ClassMemberModel* ctor = findClassCtor(*cm, &ctorOwner);
    std::vector<std::string> texts;
    for (std::size_t ai = 0; ai < n.arguments.size(); ++ai) {
        const Expr* arg = n.arguments[ai].get();
        if (arg == nullptr) continue;
        // A nullish literal for an optional parameter must lower to
        // `std::nullopt`: a bare `nullptr` would construct an
        // `optional<Ref<T>>` *containing* a null pointer (has_value() true).
        bool nullopt = false;
        if ((arg->kind == NodeKind::NullLiteral ||
             arg->kind == NodeKind::UndefinedLiteral) &&
            ctor != nullptr && ctor->ctor != nullptr &&
            ai < ctor->ctor->params.size()) {
            const Parameter* p = ctor->ctor->params[ai].get();
            Type pt = Type::unknown();
            if (p && p->type) {
                if (auto resolved = typeOfNode(*p->type)) pt = *resolved;
            } else if (p && p->name) {
                if (const Type* st = sema_.typeOf(p->name->nodeId)) pt = *st;
            }
            rewriteTypeParams(pt, cm->typeParams);
            if (ctorOwner != nullptr) rewriteTypeParams(pt, ctorOwner->typeParams);
            const CppInfo pc = classify(pt);
            // `Maybe<T>` (`T | null | undefined`) keeps its flavored
            // spellings instead (see emit/expr/expr.cpp).
            if (pc.shape == Shape::Optional) {
                nullopt = true;
            }
        }
        if (nullopt) {
            texts.push_back("std::nullopt");
            continue;
        }
        // A heterogeneous-union constructor parameter (`v: i32 | string`)
        // pins a literal argument to its variant alternative: emit the
        // argument against the sema-resolved parameter type so exprPlain's
        // wrapGeneralLiteral builds the `in_place_type` value the variant
        // parameter takes. The model re-parse of the annotation is always
        // unacked (its union has no spelling), so it falls back to sema's
        // type exactly like memberStorageType does for fields; non-union
        // parameters keep the ambient expected type and emit unchanged.
        std::string text;
        bool pinned = false;
        if (ctor != nullptr && ctor->ctor != nullptr &&
            ai < ctor->ctor->params.size()) {
            const Parameter* p = ctor->ctor->params[ai].get();
            Type pt = Type::unknown();
            if (p && p->type) {
                pt = modelTypeFromTypeNode(*p->type);
                if (!classify(pt).representable) {
                    if (auto resolved = typeOfNode(*p->type)) pt = *resolved;
                }
            } else if (p && p->name) {
                if (const Type* st = sema_.typeOf(p->name->nodeId)) pt = *st;
            }
            rewriteTypeParams(pt, cm->typeParams);
            if (ctorOwner != nullptr) {
                rewriteTypeParams(pt, ctorOwner->typeParams);
            }
            if (pt.isUnion()) {
                const auto savedExpected = expected_;
                expected_ = pt;
                text = expr(*arg);
                expected_ = savedExpected;
                pinned = true;
            }
        }
        texts.push_back(pinned ? text : expr(*arg));
    }
    // A constructor with a rest parameter takes the trailing arguments as
    // one array (spec 15). Resolve the annotation through sema so an alias of
    // an array type packs the same way a spelled-out `E[]` does. A derived
    // class without its own constructor uses the nearest base's parameters.
    if (ctor != nullptr && ctor->ctor != nullptr) {
        const ParamList& params = ctor->ctor->params;
        std::size_t restAt = params.size();
        for (std::size_t i = 0; i < params.size(); ++i) {
            const Parameter* p = params[i].get();
            if (p && p->isRest) {
                restAt = i;
                break;
            }
        }
        if (restAt < params.size()) {
            const Parameter* rp = params[restAt].get();
            Type t = Type::unknown();
            if (rp && rp->type) {
                if (auto resolved = typeOfNode(*rp->type)) t = *resolved;
            } else if (rp && rp->name) {
                if (const Type* st = sema_.typeOf(rp->name->nodeId)) t = *st;
            }
            rewriteTypeParams(t, cm->typeParams);
            if (ctorOwner != nullptr) {
                rewriteTypeParams(t, ctorOwner->typeParams);
            }
            Type elem = Type::unknown();
            if (t.kind == TypeKind::Array && !t.parts.empty()) {
                elem = t.parts.front();
            }
            const CppInfo ec = classify(elem);
            texts = packRestArgs(
                texts, restAt,
                ec.representable && ec.shape != Shape::Void ? ec.cpp : "double");
        }
    }
    if (byValue) return self + "(" + joinStrings(texts, ", ") + ")";
    const std::string factory = classFactory(*cm);
    std::string out = "::cp3::runtime::" + factory + "<" + self + ">(" +
                      std::to_string(cm->typeId) + "u";
    if (!texts.empty()) out += ", " + joinStrings(texts, ", ");
    out += ")";
    return out;
}

// A member read: `C.staticField`, `(recv)->field` on a class handle, an
// interface field accessor call, or a detached class/interface method.
// Weak-reference reads stay "" (the caller reports that narrowing is required
// first).
std::optional<NarrowedModelReceiver> Generator::narrowedModelReceiver(
    const MemberExpr& m) {
    if (!m.object) return std::nullopt;
    Type rt = effectiveType(*m.object);
    // The Narrowed type from sema (for `n.next` inside a null guard) wins
    // over the re-derived shape: `n.next` is `optional<Ref<Node>>` in C++
    // but the narrowed `Node` type means "read through the handle".
    // `declaredInfo` must reflect the declared storage shape, not the
    // narrowed shape `effectiveType` returns: for a plain identifier, look
    // the binding up in the codegen env to recover the declared Type.
    CppInfo declaredInfo = classify(rt);

    if (m.object->kind == NodeKind::Identifier) {
        const auto* id = static_cast<const Identifier*>(m.object.get());
        if (const auto binding = lookup(id->name)) {
            declaredInfo = classify(binding->type);
        }
    }
    if (m.object->kind == NodeKind::MemberExpr) {
        const auto& rm = static_cast<const MemberExpr&>(*m.object);
        if (rm.object) {
            const Type baseT = effectiveType(*rm.object);
            if (const ClassModel* cm2 = classModelOf(stripNullish(baseT))) {
                if (const ClassMemberModel* mem2 =
                        findClassMemberChain(*cm2, rm.property, nullptr)) {
                    const Type storage = memberStorageType(*mem2);
                    // An ordinary narrowed field read already extracts the
                    // handle so a chained access must not unwrap it twice.
                    const bool extracts = !rm.optional && !mem2->isMethod &&
                        !mem2->isStatic && !mem2->isWeak &&
                        !isAutoWeakField(sema_, *cm2, mem2->name) &&
                        !findClassAccessor(*cm2, rm.property, true) &&
                        readsHeldClass(storage, sema_.typeOf(rm.nodeId));
                    if (!extracts) declaredInfo = classify(storage);
                }
            }
        }
    }
    bool needUnwrap = false;
    if (const Type* narrowed = sema_.typeOf(m.object->nodeId)) {
        if (!narrowed->isUnknown() && !narrowed->isError() &&
            !narrowed->isNullish() && !narrowed->isNullable() &&
            !narrowed->isUnion()) {
            if (declaredInfo.shape == Shape::Optional ||
                declaredInfo.shape == Shape::Maybe) {
                needUnwrap = true;
            }
            rt = *narrowed;
        }
    }
    CppInfo ri = classify(rt);
    bool unwrap = needUnwrap;
    // Sema narrows a nullish guard (`if (x === undefined) ... else`) for the
    // branch body, but the declaration environment still spells the binding
    // as its optional storage. When the use site's sema type is the non-null
    // member, read through the held handle.
    if (ri.shape == Shape::Optional || ri.shape == Shape::Maybe) {
        if (const Type* narrowed = sema_.typeOf(m.object->nodeId);
            narrowed && !narrowed->isUnknown() && !narrowed->isError() &&
            !narrowed->isNullish() && !narrowed->isNullable() &&
            !narrowed->isUnion()) {
            const CppInfo ni = classify(*narrowed);
            if (ni.representable) {
                rt = *narrowed;
                ri = ni;
                unwrap = true;
            }
        }
    }
    if (ri.shape == Shape::Optional || ri.shape == Shape::Maybe) {
        return std::nullopt;  // a narrowed handle is needed first
    }
    std::string recv = expr(*m.object);
    bool nonOwningReceiver = false;
    if (m.object->kind == NodeKind::Identifier) {
        const auto& id = static_cast<const Identifier&>(*m.object);
        const auto resolved = sema_.resolvedBindings.find(id.nodeId);
        // Identity-borrowed parameters spell `const Handle&` (a subset of
        // nonOwningParamDecls_), not `T&`: exclude them so member reads
        // and method calls on the parameter itself emit `->` on the
        // handle, exactly like an owning handle (the pointee stays
        // mutable through the handle). This decision is the single
        // source for both emitModelMember and emitModelCall. CycleRef
        // identity parameters follow the same form, and a nullable
        // CycleRef parameter (`const OptionalHandle<CycleRef<T>>&`,
        // always identity) unwraps above to `(*(p))`, whose `->` is
        // CycleRef's const shallow accessor -- identical to an owning
        // optional's narrowed read.
        nonOwningReceiver = resolved != sema_.resolvedBindings.end() &&
            !identityBorrowParamDecls_.contains(resolved->second) &&
            (nonOwningParamDecls_.contains(resolved->second) ||
             valueArrayIndexBindings_.contains(resolved->second));
    } else if (m.object->kind == NodeKind::IndexExpr) {
        nonOwningReceiver = isStackValueArray(*m.object);
    }
    const std::string instanceOp = nonOwningReceiver ? "." : "->";
    if (unwrap) {
        recv = declaredInfo.shape == Shape::Optional ? "(*(" + recv + "))"
                                                     : "(" + recv + ").value()";
    }
    return NarrowedModelReceiver{std::move(rt), std::move(recv), unwrap,
                                 nonOwningReceiver};
}

std::string Generator::narrowedMemberStorageRead(const std::string& storageText,
                                                 const Type& storageType,
                                                 const Type& narrowedType) {
    if (narrowedType.isUnknown() || narrowedType.isError() ||
        narrowedType.isNullish() || narrowedType.isNullable() ||
        narrowedType.isUnion()) {
        return storageText;
    }
    const CppInfo si = classify(storageType);
    const CppInfo ni = classify(narrowedType);
    const bool primitive = isPrimitiveShape(ni.shape) || ni.shape == Shape::Enum;
    if (!primitive) return storageText;
    if (si.shape == Shape::Optional) return "((" + storageText + ").value())";
    if (si.shape == Shape::Maybe) return "((" + storageText + ").value())";
    if (si.shape == Shape::Union) {
        return "std::get<" + ni.cpp + ">(" + storageText + ")";
    }
    return storageText;
}

std::string Generator::emitModelMember(const MemberExpr& m) {
    if (m.object == nullptr) return std::string();
    if (m.object->kind == NodeKind::IndexExpr) {
        const auto* scalar = scalarArrayField(*m.object);
        if (scalar && scalar->name == m.property) return expr(*m.object);
    }
    // D22: `super.field` reads the base subobject.
    if (m.object->kind == NodeKind::Identifier &&
        static_cast<const Identifier&>(*m.object).name == "super" &&
        !classStack_.empty()) {
        const ClassModel* base =
            ModelRegistry::get().classByName(classStack_.back()->baseName);
        if (base == nullptr) return std::string();
        if (const ClassMemberModel* get =
                findClassAccessor(*base, m.property, true);
            get != nullptr) {
            ++thisUses_;
            return base->cpp + "::get_" + mapIdent(get->name) + "()";
        }
        const ClassMemberModel* mem =
            findClassMemberChain(*base, m.property, nullptr);
        if (mem == nullptr || mem->isMethod) return std::string();
        ++thisUses_;
        return base->cpp + "::" + mapIdent(mem->name);
    }
    const bool viaClassName =
        m.object->kind == NodeKind::Identifier &&
        !hasValueBinding(static_cast<const Identifier&>(*m.object).name);
    if (viaClassName) {
        const std::string cname = static_cast<const Identifier&>(*m.object).name;
        const ClassModel* cm = ModelRegistry::get().classByName(cname);
        if (cm != nullptr) {
            const ClassMemberModel* get =
                findClassAccessor(*cm, m.property, true);
            if (get != nullptr) {
                if (!get->isStatic) return std::string();
                return cm->cpp + "::get_" + mapIdent(get->name) + "()";
            }
            const ClassMemberModel* mem =
                findClassMemberChain(*cm, m.property, nullptr);
            if (mem != nullptr && mem->isStatic && !mem->isMethod) {
                return cm->cpp + "::" + mapIdent(mem->name);
            }
            return std::string();
        }
    }
    const auto narrowed = narrowedModelReceiver(m);
    if (!narrowed) return std::string();  // an optional awaits its null guard
    const Type rt = std::move(narrowed->rt);
    const std::string& recv = narrowed->recv;
    const bool nonOwningReceiver = narrowed->nonOwningReceiver;
    const std::string instanceOp = nonOwningReceiver ? "." : "->";
    const Type base = stripNullish(rt);
    if (const ClassModel* cm = classModelOf(base)) {
        // D21: a property read through its getter.
        if (const ClassMemberModel* get =
                findClassAccessor(*cm, m.property, true);
            get != nullptr) {
            const std::string target =
                get->isStatic ? cm->cpp + "::" : "(" + recv + ")" + instanceOp;
            return target + "get_" + mapIdent(get->name) + "()";
        }
        const ClassMemberModel* mem =
            findClassMemberChain(*cm, m.property, nullptr);
        if (mem == nullptr) return std::string();
        // A weak (manual or proven auto-weak) read is `T | undefined`:
        // `readWeak` / `readCycleWeak` returns the optional strong handle
        // (depending on the target's handle family), and narrowing decides
        // the use.
        if (mem->isWeak || isAutoWeakField(sema_, *cm, mem->name)) {
            const detail::WeakPointee pointee = weakPointee(mem->type);
            if (pointee.cycleCollector) {
                return "::cp3::runtime::readCycleWeak((" + recv + ")" + instanceOp +
                       mapIdent(mem->name) + ")";
            }
            return "::cp3::runtime::readWeak((" + recv + ")" + instanceOp +
                   mapIdent(mem->name) + ")";
        }
        if (mem->isMethod) return detachedMethodLambda(*cm, *mem, recv);
        // D24: a static field is reachable through an instance too; it lives
        // on the class, not on the handle.
        if (mem->isStatic) return cm->cpp + "::" + mapIdent(mem->name);
        std::string field = "(" + recv + ")" + instanceOp + mapIdent(mem->name);
        if (const Type* narrowed = sema_.typeOf(m.nodeId)) {
            const Type storage = memberStorageType(*mem);
            if (readsHeldClass(storage, narrowed)) return "(" + field + ").value()";
            field = narrowedMemberStorageRead(field, storage, *narrowed);
        }
        return field;
    }
    if (const ObjectModel* om = objectModelOf(base);
        om != nullptr && ModelRegistry::get().objectUsable(om->label) &&
        objectModelUsed(*om)) {
        const ObjectFieldModel* f = findObjectField(*om, m.property);
        if (f == nullptr) return std::string();
        if (om->isInterface) {
            if (f->isMethod) return detachedInterfaceMethodLambda(*f, recv);
            return "(" + recv + ")." + mapIdent(f->name) + "()";
        }
        if (f->isMethod) return std::string();
        std::string field = "(" + recv + ")->" + mapIdent(f->name);
        if (const Type* narrowed = sema_.typeOf(m.nodeId)) {
            // The use site narrowed the field (member narrowing,
            // `box.a === undefined`). Unwrap the narrowed primitive read.
            field = narrowedMemberStorageRead(field, f->type, *narrowed);
        }
        return field;
    }
    return std::string();
}


// A method call: `C.staticMethod(...)`, `(recv)->method(...)` on a class
// handle, or an interface method through its wrapper thunk.
std::string Generator::emitModelCall(const CallExpr& c, const MemberExpr& m) {
    if (m.object == nullptr) return std::string();
    // D22: `super.m(...)` calls the base implementation, base-qualified so an
    // override in the current class is bypassed (implicit `this`).
    if (m.object->kind == NodeKind::Identifier &&
        static_cast<const Identifier&>(*m.object).name == "super" &&
        !classStack_.empty()) {
        const ClassModel* base =
            ModelRegistry::get().classByName(classStack_.back()->baseName);
        if (base == nullptr) return std::string();
        const ClassMemberModel* mem =
            findClassMemberChain(*base, m.property, nullptr);
        if (mem == nullptr || !mem->isMethod || mem->isStatic) {
            return std::string();
        }
        ++thisUses_;
        return base->cpp + "::" + mapIdent(mem->name) + "(" +
               modelCallArgs(c, *mem) + ")";
    }
    const bool viaClassName =
        m.object->kind == NodeKind::Identifier &&
        !hasValueBinding(static_cast<const Identifier&>(*m.object).name);
    if (viaClassName) {
        const std::string cname = static_cast<const Identifier&>(*m.object).name;
        const ClassModel* cm = ModelRegistry::get().classByName(cname);
        if (cm == nullptr) return std::string();
        const ClassMemberModel* mem =
            findClassMemberChain(*cm, m.property, nullptr);
        if (mem == nullptr || !mem->isMethod || !mem->isStatic) {
            return std::string();
        }
        return cm->cpp + "::" + mapIdent(mem->name) + "(" +
               modelCallArgs(c, *mem) + ")";
    }
    const auto narrowed = narrowedModelReceiver(m);
    if (!narrowed) return std::string();
    const Type rt = std::move(narrowed->rt);
    const std::string& recv = narrowed->recv;
    const bool nonOwningReceiver = narrowed->nonOwningReceiver;
    const std::string instanceOp = nonOwningReceiver ? "." : "->";
    const Type base = stripNullish(rt);
    if (const ClassModel* cm = classModelOf(base)) {
        const ClassMemberModel* mem =
            findClassMemberChain(*cm, m.property, nullptr);
        if (mem == nullptr || mem->isStatic) return std::string();
        if (!mem->isMethod) {
            // A class function-valued field is stored as a `std::function`:
            // call the stored value directly.
            Type memberType = mem->type;
            if (mem->field && mem->field->type &&
                !classify(memberType).representable) {
                if (auto resolved = typeOfNode(*mem->field->type)) {
                    memberType = *resolved;
                }
            }
            if (classify(memberType).shape != Shape::Function) {
                return std::string();
            }
            return "((" + recv + ")" + instanceOp + mapIdent(mem->name) +
                   ")(" + joinStrings(emitPlainArgs(c), ", ") + ")";
        }
        // Closed-world devirtualization at this call site: a receiver spelled
        // `new C(...)` has the exact dynamic type C (construction cannot
        // produce a subclass instance), so when the method is virtual the
        // qualified call names the same override the vtable would select for
        // a C receiver, with the same `this`, arguments and evaluation order
        // -- only the dispatch is elided. Any other receiver shape (a
        // variable, `this`, a call result) can hold a subclass instance and
        // keeps the ordinary virtual call.
        if (mem->isVirtual && !nonOwningReceiver && m.object &&
            m.object->kind == NodeKind::NewExpr) {
            const auto& fresh = static_cast<const NewExpr&>(*m.object);
            if (fresh.callee &&
                fresh.callee->kind == NodeKind::Identifier &&
                static_cast<const Identifier&>(*fresh.callee).name == cm->name) {
                return "(" + recv + ")" + instanceOp + cm->cpp + "::" +
                       mapIdent(mem->name) + "(" + modelCallArgs(c, *mem) + ")";
            }
        }
        // The array owns mutable class values. Its checked read returns a
        // const reference, while CP3 methods have no C++ const qualifier.
        const std::string receiver =
            nonOwningReceiver && m.object->kind == NodeKind::IndexExpr
                ? "const_cast<" + cm->cpp + "&>(" + recv + ")"
                : "(" + recv + ")";
        return receiver + instanceOp + mapIdent(mem->name) + "(" +
               modelCallArgs(c, *mem) + ")";
    }
    if (const ObjectModel* om = objectModelOf(base);
        om != nullptr && ModelRegistry::get().objectUsable(om->label) &&
        objectModelUsed(*om)) {
        const ObjectFieldModel* f = findObjectField(*om, m.property);
        if (f == nullptr) return std::string();
        const std::string fn = mapIdent(f->name);
        const std::string args = joinStrings(emitPlainArgs(c), ", ");
        if (f->isFunction && !f->isMethod) {
            // A function-valued field: call the stored `std::function`
            // directly. On an interface wrapper the value lives behind the
            // generated accessor, so the call goes through `name()`.
            if (om->isInterface) {
                return "((" + expr(*m.object) + ")." + fn + "())(" + args +
                       ")";
            }
            return "((" + expr(*m.object) + ")->" + fn + ")(" + args + ")";
        }
        if (!f->isMethod) return std::string();
        if (m.object->kind == NodeKind::IndexExpr && interfaceValueArrayType(*m.object)) {
            // The escape proof admits only read-only scalar methods. C++
            // method signatures are non-const even for these receivers.
            const std::string result = classify(f->type.parts.back()).cpp;
            return "std::visit([](const auto& cp3_item) -> " + result +
                   " { using Item = std::remove_cvref_t<decltype(cp3_item)>; "
                   "return const_cast<Item&>(cp3_item)." + fn + "(); }, " + recv + ")";
        }
        const std::string rest = args.empty() ? std::string()
                                              : std::string(", ") + args;
        return "([&]{ const auto& cp3_r = (" + expr(*m.object) + "); return cp3_r." +
               "cp3_m_" + fn + "(cp3_r.cp3_obj.get()" + rest + "); }())";
    }
    return std::string();
}

// D22: `super.field = v` writes the base subobject. The caller has already
// established that the receiver is `super` inside a derived body.
std::string Generator::emitSuperMemberAssign(const AssignmentExpr& a,
                                             const MemberExpr& m,
                                             const ClassModel& derived) {
    const ClassModel* base =
        ModelRegistry::get().classByName(derived.baseName);
    if (base == nullptr) return std::string();
    // The assigned value emits against the field's declared type: a
    // heterogeneous-union field (`i32 | string`) pins a numeric/string
    // literal to its variant alternative (exprPlain's wrapGeneralLiteral),
    // which a bare `10.0` cannot convert to. Non-union fields keep the
    // ambient expected type, so their emission is unchanged.
    const auto valueTextFor = [this, &a](const Type& fieldType) {
        const auto savedExpected = expected_;
        if (fieldType.isUnion()) expected_ = fieldType;
        const std::string text = expr(*a.value);
        expected_ = savedExpected;
        return text;
    };
    const auto setterValueText = [this, &valueTextFor](
                                     const ClassMemberModel& set) {
        Type setterType = set.type;
        if (!classify(setterType).representable && set.accessor != nullptr &&
            !set.accessor->params.empty() && set.accessor->params.front() &&
            set.accessor->params.front()->type) {
            if (auto resolved =
                    typeOfNode(*set.accessor->params.front()->type)) {
                setterType = *resolved;
            }
        }
        return valueTextFor(setterType);
    };
    const ClassMemberModel* set = findClassAccessor(*base, m.property, false);
    if (set != nullptr) {
        if (a.op != AssignOp::Assign) return std::string();
        return setterStoreText(base->cpp + "::set_" + mapIdent(set->name),
                               setterValueText(*set));
    }
    const ClassMemberModel* mem =
        findClassMemberChain(*base, m.property, nullptr);
    if (mem == nullptr || mem->isMethod || mem->isStatic) {
        return std::string();
    }
    g_autoWeakStoreOwnerStack.push_back(base->name);
    const std::string superStore =
        storeText(*mem, base->cpp + "::" + mapIdent(mem->name), a,
                  valueTextFor(memberStorageType(*mem)));
    g_autoWeakStoreOwnerStack.pop_back();
    return superStore;
}

// A write through a member: instance / static field stores (including the
// compound forms) and weak-reference stores. Interface fields are read-only.
std::string Generator::emitModelAssign(const AssignmentExpr& a,
                                       const MemberExpr& m) {
    if (m.object == nullptr || a.value == nullptr) return std::string();
    if (m.object->kind == NodeKind::Identifier &&
        static_cast<const Identifier&>(*m.object).name == "super") {
        if (classStack_.empty()) return std::string();
        ++thisUses_;
        return emitSuperMemberAssign(a, m, *classStack_.back());
    }
    // The assigned value emits against the field's declared type: a
    // heterogeneous-union field (`i32 | string`) pins a numeric/string
    // literal to its variant alternative (exprPlain's wrapGeneralLiteral),
    // which a bare `10.0` cannot convert to. Field types come from
    // memberStorageType (the member-read resolver, with sema's acked type
    // substituted when the model re-parse has no spelling); setter types
    // resolve the same way from the accessor parameter annotation.
    // Non-union fields keep the ambient expected type, so their emission
    // is unchanged.
    const auto valueTextFor = [this, &a](const Type& fieldType) {
        const auto savedExpected = expected_;
        if (fieldType.isUnion()) expected_ = fieldType;
        const std::string text = expr(*a.value);
        expected_ = savedExpected;
        return text;
    };
    const auto setterValueText = [this, &valueTextFor](
                                     const ClassMemberModel& set) {
        Type setterType = set.type;
        if (!classify(setterType).representable && set.accessor != nullptr &&
            !set.accessor->params.empty() && set.accessor->params.front() &&
            set.accessor->params.front()->type) {
            if (auto resolved =
                    typeOfNode(*set.accessor->params.front()->type)) {
                setterType = *resolved;
            }
        }
        return valueTextFor(setterType);
    };
    const bool viaClassName =
        m.object->kind == NodeKind::Identifier &&
        !hasValueBinding(static_cast<const Identifier&>(*m.object).name);
    if (viaClassName) {
        const std::string cname = static_cast<const Identifier&>(*m.object).name;
        const ClassModel* cm = ModelRegistry::get().classByName(cname);
        if (cm == nullptr) return std::string();
        const ClassMemberModel* set =
            findClassAccessor(*cm, m.property, false);
        if (set != nullptr) {
            if (!set->isStatic || a.op != AssignOp::Assign) {
                return std::string();
            }
            return setterStoreText(cm->cpp + "::set_" + mapIdent(set->name),
                                   setterValueText(*set));
        }
        const ClassMemberModel* mem =
            findClassMemberChain(*cm, m.property, nullptr);
        if (mem == nullptr || !mem->isStatic || mem->isMethod) {
            return std::string();
        }
        g_autoWeakStoreOwnerStack.push_back(cm->name);
        const std::string staticStore =
            storeText(*mem, cm->cpp + "::" + mapIdent(mem->name), a,
                      valueTextFor(memberStorageType(*mem)));
        g_autoWeakStoreOwnerStack.pop_back();
        return staticStore;
    }
    const Type base = stripNullish(effectiveType(*m.object));
    if (const ClassModel* cm = classModelOf(base)) {
        const ClassMemberModel* set =
            findClassAccessor(*cm, m.property, false);
        if (set != nullptr) {
            if (a.op != AssignOp::Assign) return std::string();
            const std::string target =
                set->isStatic ? cm->cpp + "::" : "(" + expr(*m.object) + ")->";
            return setterStoreText(target + "set_" + mapIdent(set->name),
                                   setterValueText(*set));
        }
        const ClassMemberModel* mem =
            findClassMemberChain(*cm, m.property, nullptr);
        if (mem == nullptr || mem->isMethod) return std::string();
        // D24: a static field write through an instance targets the class.
        const std::string lvalue =
            mem->isStatic ? cm->cpp + "::" + mapIdent(mem->name)
                          : "(" + expr(*m.object) + ")->" + mapIdent(mem->name);
        g_autoWeakStoreOwnerStack.push_back(cm->name);
        const std::string fieldStore =
            storeText(*mem, lvalue, a, valueTextFor(memberStorageType(*mem)));
        g_autoWeakStoreOwnerStack.pop_back();
        return fieldStore;
    }
    // A plain structural object behind `Ref<struct>`: a field store. An
    // interface wrapper stores through its generated setter thunk, which
    // updates the adapted object's field.
    const ObjectModel* om = objectModelOf(base);
    const bool usable = om != nullptr &&
                        ModelRegistry::get().objectUsable(om->label) &&
                        objectModelUsed(*om);
    const ObjectFieldModel* f =
        usable ? findObjectField(*om, m.property) : nullptr;
    if (f == nullptr || f->isMethod || f->optional ||
        (a.op == AssignOp::Assign && isNullishLiteral(*a.value))) {
        return std::string();
    }
    if (om->isInterface && a.op != AssignOp::Assign) return std::string();
    const std::string recvText = expr(*m.object);
    const std::string assignedValue = valueTextFor(f->type);
    if (om->isInterface) {
        return "(" + recvText + ").set_" + mapIdent(f->name) + "(" +
               assignedValue + ")";
    }
    return "((" + recvText + ")->" + mapIdent(f->name) + " = " +
           assignedValue + ")";
}

// -----------------------------------------------------------------------------
// Object literals + initializers
// -----------------------------------------------------------------------------

// The special initializer of a declaration whose declared type is a class and
// whose initializer is an object literal ("" otherwise).
std::string Generator::modelInitText(const VariableDeclarator& d,
                                     const Type& declared) {
    if (!d.init || d.init->kind != NodeKind::ObjectLiteral) {
        return std::string();
    }
    const ClassModel* cm = classModelOf(stripNullish(declared));
    if (cm == nullptr) return std::string();
    return classLiteralInit(*cm, static_cast<const ObjectLiteral&>(*d.init));
}

// A detached method value (`let f = c.getX`): binds the receiver, so a later
// `f(...)` call keeps `this`.
std::string Generator::detachedMethodLambda(const ClassModel& cm,
                                            const ClassMemberModel& m,
                                            const std::string& recv) {
    const std::string ret =
        m.method != nullptr ? methodReturnType(*m.method, &cm) : "void";
    std::vector<std::string> params;
    std::vector<std::string> names;
    if (m.method != nullptr) {
        for (const auto& p : m.method->params) {
            if (!p) continue;
            params.push_back(methodParamText(*p, &cm));
            names.push_back(paramNameOf(*p));
        }
    }
    return "([cp3_r = (" + recv + ")](" + joinStrings(params, ", ") + ") -> " +
           ret + " { return cp3_r->" + mapIdent(m.name) + "(" +
           joinStrings(names, ", ") + "); })";
}

}  // namespace cp3
