// =============================================================================
// src/sema/src/support/declarations.cpp - declaration + signature building passes.
//
// Owns function-signature building (`buildSig`), variable/pattern declaration
// (`declareVariableDeclaration` / `declareDeclarator` / `declarePattern`),
// `for`-binding declarations, import bindings and interface registration.
// Publishing of the resulting SymbolInfo/FunctionInfo/nodeTypes entries is
// delegated to symbols.cpp (STYLE.md §8).
// =============================================================================
#include "detail/analyzer.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_types.hpp"

namespace cp3 {

// =============================================================================
// Function signatures
// =============================================================================
// Builds a signature from parameters + optional return annotation. Type
// parameters (when present) are registered as type names so their use in
// annotations does not cascade into CP3302.
FuncSig Analyzer::buildSig(const std::string& name, ParamList& params,
                           TypePtr& retType,
                           const SourceSpan* spanForTypeParams) {
    FuncSig sig;
    sig.name = name;
    (void)spanForTypeParams;
    for (std::size_t i = 0; i < params.size(); ++i) {
        Parameter* p = params[i].get();
        if (!p) continue;
        if (p->isRest) {
            Type elem = Type::unknown();
            if (p->type) {
                Type ann = resolveType(*p->type);
                if (ann.kind == TypeKind::Array) elem = elemOf(ann);
            }
            sig.params.push_back(elem);
            sig.optional.push_back(true);
            sig.rest = true;
            continue;
        }
        Type pt = ambient();
        if (p->type) {
            pt = resolveType(*p->type);
        } else if (p->defaultValue) {
            pt = defaultLiteralTypeFor(inferExpr(*p->defaultValue),
                                       p->defaultValue->span);
        }
        sig.params.push_back(pt);
        sig.optional.push_back(p->optional || p->defaultValue != nullptr);
    }
    if (retType) {
        sig.annotatedReturn = true;
        sig.ret = resolveType(*retType);
    }
    return sig;
}

// =============================================================================
// Variables + patterns
// =============================================================================
void Analyzer::declareVariableDeclaration(VariableDeclaration& vd) {
    for (auto& d : vd.declarations) {
        if (d) declareDeclarator(*d, vd.kind);
    }
    // A doc comment sits above the whole statement, so it documents every
    // declarator it introduces.
    for (auto& d : vd.declarations) {
        if (d) publishDoc(d->nodeId, vd.span);
    }
}

void Analyzer::declareDeclarator(VariableDeclarator& d, VarKind kind) {
    const bool isConst = kind == VarKind::Const;
    const bool isVar = kind == VarKind::Var;
    bool hasAnn = d.type != nullptr;
    Type annType = hasAnn ? resolveType(*d.type) : Type::unknown();

    // Block scoping (spec §03): the name is visible inside its own
    // initializer, so a closure created there may refer to it
    // (`let id = setInterval(() => clearInterval(id), 1)`). Pre-declare the
    // binding with the annotation (or `unknown`) so that reference resolves,
    // then replace it with the fully inferred binding below.
    bool preDeclared = false;
    std::string preDeclaredName;
    if (d.id && d.id->kind == NodeKind::Identifier) {
        const auto& ident = static_cast<const Identifier&>(*d.id);
        preDeclaredName = ident.name;
        if (!ident.name.empty() &&
            scopes_.back().find(ident.name) == scopes_.back().end()) {
            Binding b;
            b.name = ident.name;
            b.type = hasAnn ? annType : Type::unknown();
            b.publish = false;
            b.span = ident.span;
            b.isAmbient = isAmbientType(b.type);
            scopes_.back().emplace(ident.name, std::move(b));
            preDeclared = true;
        }
    }

    bool hasInit = d.init != nullptr;
    Type initType = Type::unknown();
    if (hasInit) {
        initType = hasAnn && d.init->kind != NodeKind::ArrayLiteral
            ? inferForTarget(*d.init, annType) : inferExpr(*d.init);
    }
    // v0.2.6 `as const`: the assertion gives the initializer its exact
    // literal shape, so the binding is declared with it instead of the D51
    // default widening below. A direct mutation of such a binding's
    // properties is rejected (see checkAssignToTarget).
    const bool asConstInit =
        hasInit && d.init->kind == NodeKind::AsExpr &&
        static_cast<const AsExpr&>(*d.init).isConst;

    // Unannotated heterogeneous array literal is a type error.
    if (!hasAnn && hasInit && d.init->kind == NodeKind::ArrayLiteral &&
        isMixedArray(initType)) {
        report(diagcode::kTypeMismatch, d.init->span,
               "type mismatch: array literal mixes incompatible element types "
               "(annotate the array with a union type)");
    }

    // The `Array(n)` dense form (src/language/typed-arrays/sema.cpp): the element
    // type must be inferable from an annotation and default-initializable. Once
    // handled, the generic assign check must not re-report `unknown[]` -> `T[]`.
    const bool arrayCtorForm =
        hasInit && checkArrayCtorDeclarator(d, hasAnn, annType, initType);

    Type varType =
        hasAnn ? annType
               : (hasInit ? (asConstInit ? initType
                                          : defaultLiteralTypeFor(initType,
                                                                  d.init->span))
                          : Type::undefined());

    if (hasAnn && hasInit) {
        if (d.init->kind == NodeKind::ArrayLiteral &&
            (annType.kind == TypeKind::Array || isTupleType(annType))) {
            checkArrayLiteral(static_cast<ArrayLiteral&>(*d.init), annType);
        } else if (!arrayCtorForm) {
            // Slice A: a numeric literal initializer fitting several
            // native-integer alternatives of a hetero union is CP3411.
            checkAmbiguousNumericLiteral(initType, annType, d.init->span);
            checkAssign(initType, annType, d.init->span,
                        d.init->kind == NodeKind::ObjectLiteral);
        }
    }

    setType(d, varType);
    // Drop the pre-declared placeholder (only if we inserted it: a shadowing
    // inner-scope name must stay intact) and declare the real binding.
    if (preDeclared) scopes_.back().erase(preDeclaredName);
    declarePattern(d.id.get(), varType, isConst, d.nodeId, isVar);

    // Slice A: a declaration initializer narrows the new binding's view
    // to the member type the initializer adopts (mirroring assignment
    // narrowing), while the declared slot stays the annotation.
    if (hasAnn && hasInit && !asConstInit &&
        (annType.isUnion() || annType.isNullable()) &&
        d.id && d.id->kind == NodeKind::Identifier &&
        !initType.isError()) {
        const Type view = narrowedViewForStored(initType, annType);
        if (!view.isError() && !(view == annType)) {
            const auto& ident = static_cast<const Identifier&>(*d.id);
            overrideBinding(ident.name, view, ident.span);
        }
    }

    // Preserve an arrow literal's optional/rest parameter shape so calls
    // through the binding get correct arity checking: the frozen `Type` cannot
    // carry per-parameter optionality.
    if (d.init && d.init->kind == NodeKind::ArrowFunction && d.id &&
        d.id->kind == NodeKind::Identifier) {
        auto& id = static_cast<Identifier&>(*d.id);
        auto it = scopes_.back().find(id.name);
        auto as = arrowSigs_.find(d.init->nodeId);
        if (it != scopes_.back().end() && as != arrowSigs_.end()) {
            it->second.isFunction = true;
            it->second.sig = as->second;
        }
    }

    // Record constant-number and typed-array-length facts for simple `const`
    // bindings. A `const` binding can never be rebound, so its recorded values
    // stay sound for the typed-array index proof (typed-array length and loop
    // bounds are compile-time constants here).
    if (isConst && d.id && d.id->kind == NodeKind::Identifier && d.init) {
        const std::string name = static_cast<Identifier&>(*d.id).name;
        auto it = scopes_.back().find(name);
        if (it != scopes_.back().end()) {
            if (auto v = constantNumber(*d.init)) it->second.constNumber = *v;
            if (auto len = knownTypedLength(*d.init)) it->second.typedLength = *len;
        }
    }
    // v0.2.6 `as const`: a direct binding to an as-const assertion carries
    // readonly semantics; remember the declarator so writes through it fail.
    if (asConstInit && d.id && d.id->kind == NodeKind::Identifier) {
        constBindings_.insert(d.nodeId);
    }
    // v0.2.6 `typeof <identifier>`: a const binding with a literal
    // initializer keeps the literal type in a type query, even though the
    // binding itself is widened by default (D51).
    if (isConst && !hasAnn && hasInit && initType.isLiteral()) {
        constLiteralTypes_[d.nodeId] = initType;
    }
}

bool Analyzer::isMixedArray(const Type& t) const {
    if (t.kind != TypeKind::Array || t.parts.empty()) return false;
    const Type& e = t.parts.front();
    if (!e.isUnion()) return false;
    std::size_t nonNull = 0;
    for (const Type& m : e.parts) {
        if (!m.isNullish()) ++nonNull;
    }
    return nonNull >= 2;
}

void Analyzer::checkArrayLiteral(ArrayLiteral& lit, const Type& target) {
    // A native element type (`r_'u8'[]`) takes the element's own literal type,
    // not its widened base: the literal must reach `checkAssign` so the
    // integral range rule can accept `[1, 2, 3]` for an `i64[]`.
    const bool nativeElement =
        target.kind == TypeKind::Array && !target.parts.empty() &&
        isNativeType(target.parts.front());
    // A tuple element (`[["a", 1]]` for `[string, number][]`): the inner
    // literal is checked slot by slot against the tuple's types and gets the
    // tuple type itself (a bare inner literal would widen to a variant
    // array and never match).
    const Type elemTarget =
        target.kind == TypeKind::Array && !target.parts.empty()
            ? target.parts.front()
            : Type::unknown();
    // Slice A: a union/nullable element slot (or a tuple slot that is one)
    // keeps each element's literal type, exactly as a native element does:
    // widening first would turn `10` into f64, which no i32 member accepts,
    // while the un-widened literal fits a member by range (the scalar
    // declaration path). Non-literal elements are unaffected (`widen` is
    // the identity on them), so their assignability is unchanged.
    const bool unionElement =
        target.kind == TypeKind::Array && !target.parts.empty() &&
        (elemTarget.isUnion() || elemTarget.isNullable());
    bool tupleUnionElement = false;
    if (isTupleType(target)) {
        if (Shape* sh = shapeOf(target)) {
            for (const Type& slot : sh->tupleElems) {
                if (slot.isUnion() || slot.isNullable()) {
                    tupleUnionElement = true;
                }
            }
        }
    }
    const bool keepLiteral =
        nativeElement || unionElement || tupleUnionElement;
    std::vector<Type> elems;
    std::vector<SourceSpan> elemSpans;
    bool hasSpread = false;
    for (auto& e : lit.elements) {
        if (!e) {
            elems.push_back(Type::undefined());
            elemSpans.push_back(lit.span);
            continue;
        }
        if (e->kind == NodeKind::SpreadElement) {
            hasSpread = true;
            auto& sp = static_cast<SpreadElement&>(*e);
            Type at = sp.argument ? inferExpr(*sp.argument) : Type::unknown();
            if (at.kind == TypeKind::Array) {
                elems.push_back(elemOf(at));
            } else if (at.kind == TypeKind::Class && at.name == "Set" &&
                       !at.parts.empty()) {
                // `[...set]`: the elements are the set's values.
                elems.push_back(at.parts.front());
            } else if (at.kind == TypeKind::Class && at.name == "Map" &&
                       at.parts.size() >= 2) {
                // `[...map]`: the elements are the `[key, value]` entries.
                elems.push_back(makeObjectType({}, false, true,
                                               {at.parts[0], at.parts[1]}));
            } else {
                elems.push_back(Type::unknown());
            }
            elemSpans.push_back(e->span);
            continue;
        }
        if (elemTarget.kind == TypeKind::Array && e->kind == NodeKind::ArrayLiteral) {
            checkArrayLiteral(static_cast<ArrayLiteral&>(*e), elemTarget);
            elems.push_back(elemTarget);
            elemSpans.push_back(e->span);
            continue;
        }
        if (isTupleType(elemTarget) && e->kind == NodeKind::ArrayLiteral) {
            auto& inner = static_cast<ArrayLiteral&>(*e);
            Shape* sh = shapeOf(elemTarget);
            const std::vector<Type>* ts =
                sh ? &sh->tupleElems : nullptr;
            if (ts && inner.elements.size() == ts->size()) {
                for (std::size_t i = 0; i < ts->size(); ++i) {
                    if (inner.elements[i]) {
                        const Type innerType =
                            inferExpr(*inner.elements[i]);
                        checkAmbiguousNumericLiteral(
                            innerType, (*ts)[i], inner.elements[i]->span);
                        checkAssign(innerType, (*ts)[i], inner.span, false);
                    }
                }
                withType(inner, elemTarget);
                elems.push_back(elemTarget);
                elemSpans.push_back(e->span);
                continue;
            }
        }
        const Type inferred = e->kind == NodeKind::ObjectLiteral
            ? inferForTarget(*e, elemTarget) : inferExpr(*e);
        elems.push_back(keepLiteral ? inferred : widen(inferred));
        elemSpans.push_back(e->span);
    }
    if (isTupleType(target)) {
        // A tuple's shape is fixed (`[A, B]`), so a spread element has no
        // position in it.
        if (hasSpread) {
            report(diagcode::kTypeMismatch, lit.span,
                   "type mismatch: a spread element has no fixed position in a "
                   "tuple literal");
            return;
        }
        Shape* sh = shapeOf(target);
        const std::vector<Type>* ts = sh ? &sh->tupleElems : nullptr;
        if (!ts || ts->size() != elems.size()) {
            report(diagcode::kTypeMismatch, lit.span,
                   "type mismatch: tuple literal does not match the declared "
                   "tuple type");
            return;
        }
        for (std::size_t i = 0; i < elems.size(); ++i) {
            // Slice A: a literal fitting several native-integer members
            // of a union slot is ambiguous (CP3411), as for a scalar
            // declaration; the check itself no-ops on non-union slots.
            checkAmbiguousNumericLiteral(elems[i], (*ts)[i], elemSpans[i]);
            checkAssign(elems[i], (*ts)[i], lit.span, false);
        }
        withType(lit, target);
        return;
    }
    Type et = target.parts.empty() ? Type::unknown() : target.parts.front();
    for (std::size_t i = 0; i < elems.size(); ++i) {
        // Slice A: same ambiguity rule against the union element type,
        // reported at the element (the scalar path reports at the
        // initializer); assignability keeps the literal-span anchor.
        checkAmbiguousNumericLiteral(elems[i], et, elemSpans[i]);
        checkAssign(elems[i], et, lit.span, false);
    }
    // The contextual type is the literal's type from here on (codegen reads
    // the exact array spelling instead of the widened inference).
    withType(lit, target);
}

void Analyzer::declarePattern(Node* id, const Type& type, bool isConst,
                              std::uint32_t declNodeId, bool isVar) {
    if (!id) return;
    switch (id->kind) {
        case NodeKind::Identifier: {
            auto& ident = static_cast<Identifier&>(*id);
            setType(ident, type);
            declareBinding(ident.name, type, ident.span,
                           BindingSpec{.isConst = isConst, .isVar = isVar,
                                       .declNodeId = declNodeId});
            return;
        }
        case NodeKind::AssignmentPattern: {
            auto& ap = static_cast<AssignmentPattern&>(*id);
            Type t = type;
            if (t.isUnknown() && ap.right) t = widen(inferExpr(*ap.right));
            declarePattern(ap.left.get(), t, isConst, declNodeId, isVar);
            return;
        }
        case NodeKind::RestElement:
            declareRestPattern(static_cast<RestElement&>(*id), type, isConst,
                               declNodeId);
            return;
        case NodeKind::ArrayPattern:
            declareArrayPattern(static_cast<ArrayPattern&>(*id), type, isConst,
                                declNodeId);
            return;
        case NodeKind::ObjectPattern:
            declareObjectPattern(static_cast<ObjectPattern&>(*id), type, isConst,
                                 declNodeId);
            return;
        default:
            return;
    }
}

void Analyzer::declareRestPattern(RestElement& re, const Type& type, bool isConst,
                                  std::uint32_t declNodeId) {
    Type elem = type.kind == TypeKind::Array ? elemOf(type) : Type::unknown();
    declarePattern(re.argument.get(), Type::array(elem), isConst, declNodeId);
}

void Analyzer::declareArrayPattern(ArrayPattern& ap, const Type& type,
                                   bool isConst, std::uint32_t declNodeId) {
    Shape* sh = shapeOf(type);
    std::size_t index = 0;
    for (auto& el : ap.elements) {
        if (!el) {
            ++index;
            continue;
        }
        Type et = Type::unknown();
        if (sh && sh->tuple && index < sh->tupleElems.size()) {
            et = sh->tupleElems[index];
        } else if (type.kind == TypeKind::Array) {
            et = elemOf(type);
        }
        declarePattern(el.get(), et, isConst, declNodeId);
        ++index;
    }
    if (ap.rest) {
        Type elem = Type::unknown();
        if (type.kind == TypeKind::Array) {
            elem = elemOf(type);
        } else if (sh && sh->tuple) {
            // The tail of a tuple is an array of the remaining slot types:
            // `let [a, ...rest] = t` types `rest` as `Array<...tail>` (an
            // empty tail spells `number | undefined`, whose out-of-range
            // read is `undefined`, matching the codegen desugar).
            if (index < sh->tupleElems.size()) {
                elem = sh->tupleElems[index];
                for (std::size_t i = index + 1; i < sh->tupleElems.size(); ++i) {
                    elem = unify(elem, sh->tupleElems[i]);
                }
            } else {
                elem = Type::unionOf({Type::f64(), Type::undefined()});
            }
        }
        declarePattern(ap.rest.get(), Type::array(elem), isConst, declNodeId);
    }
}

void Analyzer::declareObjectPattern(ObjectPattern& op, const Type& type,
                                    bool isConst, std::uint32_t declNodeId) {
    Shape* sh = shapeOf(type);
    std::vector<std::string> named;
    for (auto& prop : op.properties) {
        if (!prop) continue;
        std::string name = keyName(prop->key.get());
        Type pt = Type::unknown();
        if (const Field* f = findField(sh, name)) pt = f->type;
        named.push_back(name);
        declarePattern(prop->value.get(), pt, isConst, declNodeId);
    }
    if (!op.rest) return;
    // The rest binding is the source's shape MINUS the properties the pattern
    // named (TypeScript's Omit): `let { a, ...rest } = obj` types `rest` as
    // `obj` without `a`. The removed property is gone from the type, not read
    // as its default value.
    const auto& re = static_cast<RestElement&>(*op.rest);
    if (!isRestSource(type)) {
        // A rest object needs an object source (TypeScript: "Rest types may
        // only be created from object types"). A source whose type is known
        // and is not an object is a type error; a source whose type is not
        // known yet stays a skip, and the codegen reports the reason.
        if (!type.isUnknown() && !type.isError()) {
            report(diagcode::kTypeMismatch, re.span,
                   "type mismatch: a rest object pattern needs an object "
                   "source");
        }
    }
    declarePattern(re.argument.get(), omitShape(type, named), isConst,
                   declNodeId);
}

void Analyzer::declareForBinding(Node* left, const Type& elemType) {
    if (!left) return;
    if (left->kind == NodeKind::VariableDeclaration) {
        auto& vd = static_cast<VariableDeclaration&>(*left);
        const bool isConst = vd.kind == VarKind::Const;
        const bool isVar = vd.kind == VarKind::Var;
        for (auto& d : vd.declarations) {
            if (!d) continue;
            Type t = d->type ? resolveType(*d->type) : elemType;
            setType(*d, t);
            declarePattern(d->id.get(), t, isConst, d->nodeId, isVar);
        }
    } else if (auto* e = dynamicExpr(*left)) {
        inferExpr(*e);
    }
}

// =============================================================================
// Imports + interfaces
// =============================================================================
void Analyzer::analyzeImport(ImportDeclaration& d) {
    const auto imported = [this](const std::string& local)
        -> const ImportedBinding* {
        if (imports_ == nullptr || local.empty()) return nullptr;
        const auto it = imports_->find(local);
        return it == imports_->end() ? nullptr : &it->second;
    };
    const auto declareOne = [this, &imported](const std::string& local,
                                              const SourceSpan& span,
                                              std::uint32_t nodeId) {
        if (local.empty()) return false;
        if (const ImportedBinding* binding = imported(local)) {
            declareImported(local, *binding, span, nodeId);
            return true;
        }
        declareAmbient(local, span, nodeId);
        return false;
    };

    (void)declareOne(d.defaultBinding, d.span, d.nodeId);
    if (!d.namespaceBinding.empty())
        declareAmbient(d.namespaceBinding, d.span, d.nodeId);
    // A native import's alias was declared by the native pre-pass
    // (collectNativeAliases), which knows the binding behind it.
    if (!d.alias.empty() && d.kind != ImportKind::Native)
        declareAmbient(d.alias, d.span, d.nodeId);
    const bool fromStd = d.source.rfind("std/", 0) == 0;
    for (auto& sp : d.specifiers) {
        if (!sp) continue;
        if (declareSharedMemoryImport(d, *sp)) continue;
        if (declareMessagingImport(d, *sp)) continue;
        const std::string& local = sp->local.empty() ? sp->imported : sp->local;
        const bool typed = declareOne(local, sp->span, sp->nodeId);
        if (!typed) {
            // An unresolved/std named import may also be a type (an exported
            // local enum used as a worker channel payload). Registering the
            // name as an ambient nominal type keeps that historical surface;
            // a resolved module import carries its real exported type instead
            // (declareImported registers it only when the export is a type).
            typeNames_.emplace(local, Type::named(TypeKind::Class, local));
        }
        // A named std import keeps the exported name it was bound to, so a
        // construct that keys on the canonical export (`new M<...>()` where
        // `M` is `Map`) still reaches the family lowering.
        if (fromStd && !sp->imported.empty() && !local.empty() &&
            local != sp->imported) {
            stdImportAliases_[local] = sp->imported;
        }
    }
}

std::string Analyzer::importedName(const std::string& local) const {
    const auto it = stdImportAliases_.find(local);
    return it == stdImportAliases_.end() ? local : it->second;
}

void Analyzer::registerInterface(InterfaceDeclaration& i) {
    // A second interface declaration reusing the same name in one file is a
    // duplicate declaration. Registration happens both through `hoistType`
    // and through `visitInterfaceDecl`; distinguish re-registration of one
    // AST node from two declarations by using (file, nodeId) as the key.
    const std::string declKey =
        std::to_string(i.nodeId) + ":" +
        (i.span.file ? i.span.file->path : std::string());
    if (!registeredInterfaceDecls_.insert(declKey).second) {
        return;  // re-registration of one declaration (not a duplicate)
    }
    {
        const std::string nameKey =
            (i.span.file ? i.span.file->path : std::string());
        const auto found = interfaceDeclsByName_.find(i.name);
        if (found != interfaceDeclsByName_.end() && found->second == nameKey) {
            report(diagcode::kDuplicateDeclaration, i.span,
                   "duplicate declaration of '" + i.name + "'");
            return;
        }
        interfaceDeclsByName_[i.name] = nameKey;
    }
    std::vector<Field> fields;
    bool open = false;
    Type indexType;
    bool hasIndex = false;
    // A generic interface's own type parameters are in scope while its members
    // are resolved, so `value: T` resolves to a type parameter (D26).
    TypeParamScope saved;
    enterClassTypeParams(i.typeParams, saved);
    // Self-references (`interface Node { kids: Node[] }`) need the interface's
    // own name in the type table while its members resolve; register a
    // placeholder first, replaced by the real object type below (the same
    // trick type aliases use).
    typeNames_[i.name] = Type::unknown();
    for (auto& m : i.members) {
        if (!m) continue;
        if (m->kind == NodeKind::PropertySignature) {
            addPropertySignature(fields, open,
                                 static_cast<PropertySignature&>(*m));
        } else if (m->kind == NodeKind::MethodSignature) {
            addMethodSignature(fields, open, static_cast<MethodSignature&>(*m));
        } else if (m->kind == NodeKind::IndexSignature) {
            addIndexSignature(fields, indexType, hasIndex,
                              static_cast<IndexSignature&>(*m));
        }
    }
    leaveClassTypeParams(saved);
    if (!i.typeParams.empty()) {
        // A generic interface keeps its members: every use substitutes the
        // type arguments into them (resolveNamedType).
        GenericInterface generic;
        generic.fields = fields;
        generic.open = open;
        generic.hasIndex = hasIndex;
        generic.indexType = indexType;
        for (const auto& tp : i.typeParams) {
            if (tp) generic.typeParams.push_back(tp->name);
        }
        genericInterfaces_[i.name] = std::move(generic);
    }
    typeNames_[i.name] = makeObjectType(std::move(fields), open, false, {},
                                        std::move(indexType), hasIndex);
    // Publish the interface as a resolvable declaration: queries that look
    // up names (hover, definition fallback, ...) need an entry in the same
    // symbol table every other declaration uses.
    publishInterfaceSymbol(i);
    // A doc comment above the declaration is hover documentation.
    publishDoc(i.nodeId, i.span);
    // The cycle analysis identifies an interface by its shape label (an
    // interface is a structural type), so the label -> the interface name
    // mapping is recorded here.
    interfaceByLabel_[typeNames_[i.name].name].push_back(i.name);
}

// =============================================================================
// Declaration statements (dispatched from visitStmt via visitDeclStmt)
// =============================================================================
void Analyzer::visitDeclStmt(Stmt& s) {
    switch (s.kind) {
        case NodeKind::ClassDeclaration:
            visitClassDecl(static_cast<ClassDeclaration&>(s));
            return;
        case NodeKind::EnumDeclaration:
            visitEnumDecl(static_cast<EnumDeclaration&>(s));
            return;
        case NodeKind::TypeAliasDeclaration:
            visitTypeAlias(static_cast<TypeAliasDeclaration&>(s));
            return;
        case NodeKind::InterfaceDeclaration:
            visitInterfaceDecl(static_cast<InterfaceDeclaration&>(s));
            return;
        case NodeKind::ImportDeclaration:
            analyzeImport(static_cast<ImportDeclaration&>(s));
            return;
        case NodeKind::ExportDeclaration:
            visitExport(static_cast<ExportDeclaration&>(s));
            return;
        default:
            return;
    }
}

void Analyzer::visitClassDecl(ClassDeclaration& c) {
    // Decorators are compile-time macros; CP3 emits no runtime metadata and does
    // not run code while a class is being defined. A decorator must name a
    // `comptime function` that rewrites the AST before native codegen, and
    // this version has no comptime macro resolution, so any attached decorator
    // is rejected here rather than silently ignored.
    auto rejectDecorator = [this](const ExprPtr& d) {
        report(diagcode::kDecoratorsUnsupported, d ? d->span : SourceSpan{},
               "TypeScript allows runtime decorators on classes and members; "
               "CP3 does not run code while a class is being defined and "
               "emits no runtime metadata. A decorator must name a "
               "compile-time macro (a `comptime function`) that rewrites the "
               "AST before native codegen; without one, the decorator cannot "
               "be applied");
    };
    for (const ExprPtr& d : c.decorators) rejectDecorator(d);
    for (const ClassMemberPtr& mp : c.members) {
        if (!mp) continue;
        for (const ExprPtr& d : mp->decorators) rejectDecorator(d);
    }
    // resolveClasses (checkStmts) already built the member table; an exported
    // class visited without that pre-pass is resolved here instead.
    if (classResolved_.insert(c.nodeId).second) resolveClass(c);
    checkClassBodies(c);
}

void Analyzer::visitEnumDecl(EnumDeclaration& e) {
    // The resolution pass already ran from `hoistType` (checkStmts hoists the
    // block's type declarations before visiting it); registerEnum is
    // idempotent, so this is the export-wrapped / nested fallback.
    registerEnum(e);
}

void Analyzer::visitTypeAlias(TypeAliasDeclaration& t) {
    // The hoisting pass resolved the alias already (scopes.cpp); a nested
    // alias is resolved here.
    if (declaredTypes_.count(t.nodeId) != 0) return;
    declareTypeAlias(t);
}

namespace {

// True when `t` mentions a type parameter leaf (Slice A: a generic alias
// body records no acknowledgement now; its instantiations are gated at
// the use site instead).
bool containsTypeParamType(const Type& t) {
    if (t.kind == TypeKind::TypeParam) return true;
    for (const Type& part : t.parts) {
        if (containsTypeParamType(part)) return true;
    }
    return false;
}

// The span of the first UnionType node in an alias body (through array,
// parenthesized and tuple wrappers), for directive adjacency at the
// alias declaration. Falls back to no span when there is none.
const SourceSpan* firstUnionTypeSpan(const TypeNode* node) {
    if (node == nullptr) return nullptr;
    switch (node->kind) {
        case NodeKind::UnionType:
            return &node->span;
        case NodeKind::ArrayType: {
            const auto& at = static_cast<const ArrayType&>(*node);
            return firstUnionTypeSpan(at.element.get());
        }
        case NodeKind::ParenthesizedType: {
            const auto& pt = static_cast<const ParenthesizedType&>(*node);
            return firstUnionTypeSpan(pt.inner.get());
        }
        case NodeKind::TupleType: {
            const auto& tt = static_cast<const TupleType&>(*node);
            for (const auto& elem : tt.elements) {
                if (const SourceSpan* found = firstUnionTypeSpan(elem.get())) {
                    return found;
                }
            }
            return nullptr;
        }
        default:
            return nullptr;
    }
}

}  // namespace

// A type alias declares a compile-time name for a type. The alias's own type
// parameters are in scope while the aliased type is resolved, so
// `type Pair<T> = [T, T]` resolves `T` to a type parameter; a use site
// substitutes its type arguments into the aliased type.
void Analyzer::declareTypeAlias(TypeAliasDeclaration& t) {
    declaredTypes_.insert(t.nodeId);
    std::vector<std::string> params;
    for (const auto& tp : t.typeParams) {
        if (tp) params.push_back(tp->name);
    }
    // The class scope helper binds a type-parameter list to the type-name
    // scope; a type alias uses the same binding.
    TypeParamScope saved;
    enterClassTypeParams(t.typeParams, saved);
    // Self-recursive aliases (`type Resp = string | number | Resp[];`) name
    // the alias inside its own body, so register a placeholder before
    // resolving it. The real type replaces the placeholder below.
    typeNames_[t.name] = Type::unknown();
    typeNames_[t.name] = t.type ? resolveType(*t.type) : Type::unknown();
    leaveClassTypeParams(saved);
    // Slice A: record the alias's acknowledgement. A hetero-requiring
    // body (a union, or an array of one) whose relevant category is
    // acknowledged by package config or by a directive immediately above
    // the alias body's union line carries that bit to every use; the
    // stored type is marked perfAcked. A generic body records nothing.
    {
        Type stored = typeNames_[t.name];
        Type* target = nullptr;
        bool isArray = false;
        if (stored.kind == TypeKind::Array && !stored.parts.empty() &&
            (stored.parts[0].isUnion() || stored.parts[0].isNullable())) {
            target = &stored.parts[0];
            isArray = true;
        } else if (stored.isUnion() || stored.isNullable()) {
            target = &stored;
        }
        if (target != nullptr && !containsTypeParamType(stored)) {
            const PerfHeteroInfo info = perfHeteroInfoFor(*target);
            const bool bothNullish = info.hasNull && info.hasUndefined;
            if (info.nonNullish.size() >= 2 && !info.grandfathered &&
                !bothNullish) {
                const std::string category =
                    isArray ? std::string(kPerfCostCategoryArray)
                            : std::string(kPerfCostCategoryUnion);
                const SourceSpan* unionSpan =
                    firstUnionTypeSpan(t.type.get());
                bool acked = stored.perfAcked ||
                             configAllowsPerfCost(category) ||
                             (unionSpan != nullptr &&
                              perfDirectiveSatisfies(*unionSpan, category));
                if (acked) {
                    aliasPerf_[t.name] |=
                        static_cast<std::uint8_t>(isArray ? 2 : 1);
                    stored.perfAcked = true;
                    if (isArray) target->perfAcked = true;
                    typeNames_[t.name] = stored;
                }
            }
        }
    }
    // The alias is a compile-time name queries can jump to: publish it like an
    // interface (the same node id keys the symbol table entry).
    publishTypeAliasSymbol(t);
    // A doc comment above the declaration is hover documentation.
    publishDoc(t.nodeId, t.span);
    if (params.empty()) {
        typeAliasParams_.erase(t.name);
        return;
    }
    typeAliasParams_[t.name] = std::move(params);
}

// The aliased type of a type alias: the alias's own type arguments are
// substituted for its type parameters, so `Pair<number>` is `[number, number]`.
Type Analyzer::resolveTypeAlias(const std::string& name,
                                const std::vector<Type>& args) const {
    const auto it = typeNames_.find(name);
    if (it == typeNames_.end()) return Type::unknown();
    const auto params = typeAliasParams_.find(name);
    if (params == typeAliasParams_.end() || params->second.empty() ||
        args.empty()) {
        return it->second;
    }
    return substituteTypeParams(it->second, params->second, args);
}

// The type `t` with the type arguments `args` substituted for the type
// parameters `names` (the parameter at the same position).
Type Analyzer::substituteTypeParams(const Type& t,
                                    const std::vector<std::string>& names,
                                    const std::vector<Type>& args) const {
    if (t.kind == TypeKind::TypeParam) {
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (names[i] != t.name) continue;
            if (i < args.size()) return args[i];
            return t;
        }
        return t;
    }
    Type out = t;
    for (Type& part : out.parts) {
        part = substituteTypeParams(part, names, args);
    }
    return out;
}

void Analyzer::visitInterfaceDecl(InterfaceDeclaration& i) {
    if (declaredTypes_.insert(i.nodeId).second) registerInterface(i);
}

void Analyzer::visitExport(ExportDeclaration& e) {
    if (e.defaultExpr) inferExpr(*e.defaultExpr);
    if (e.declaration) visitStmt(*e.declaration);
}

}  // namespace cp3
