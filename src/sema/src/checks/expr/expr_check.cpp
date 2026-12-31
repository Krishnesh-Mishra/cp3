// =============================================================================
// src/sema/src/checks/expr_check.cpp - primary expression inference.
//
// Owns `inferExpr` (the expression dispatch), the literal/identifier/template/
// array/object cases, arrow-function inference and the `new` / `await` /
// range / weak / spread cases, plus `typeOfExpr` and `dynamicExpr`. Member,
// index and call inference live in member_check.cpp; operators in ops_check.cpp
// (STYLE.md §8).
// =============================================================================
#include "detail/analyzer.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_types.hpp"

namespace cp3 {

Type Analyzer::typeOfExpr(Expr& e) {
    if (e.nodeId != 0) {
        const auto it = out_.nodeTypes.find(e.nodeId);
        if (it != out_.nodeTypes.end()) return it->second;
    }
    return Type::unknown();
}

Type Analyzer::inferExpr(Expr& e) {
    switch (e.kind) {
        case NodeKind::NumberLiteral: {
            auto& n = static_cast<NumberLiteral&>(e);
            return withType(n, Type::numberLiteral(n.value, n.raw));
        }
        case NodeKind::StringLiteral: {
            auto& s = static_cast<StringLiteral&>(e);
            return withType(s, Type::stringLiteral(s.value));
        }
        case NodeKind::BoolLiteral: {
            auto& b = static_cast<BoolLiteral&>(e);
            return withType(b, Type::boolLiteral(b.value));
        }
        case NodeKind::NullLiteral:
            return withType(e, Type::nullType());
        case NodeKind::UndefinedLiteral:
            return withType(e, Type::undefined());
        case NodeKind::TemplateLiteral:
            return inferTemplate(static_cast<TemplateLiteral&>(e));
        case NodeKind::RegExpLiteral:
            // Core regex literal (D48): the nominal RegExp class; the member
            // surface lives in checks/regex_check.cpp. The compile-time
            // classification side table is published alongside the type;
            // it is silent and changes no diagnostic.
            publishRegexLiteral(static_cast<RegExpLiteral&>(e));
            return withType(e, regexLiteralType());
        case NodeKind::Identifier:
            return inferIdentifier(static_cast<Identifier&>(e));
        case NodeKind::ThisExpr:
            return withType(e, thisType());
        case NodeKind::ArrayLiteral:
            return inferArray(static_cast<ArrayLiteral&>(e));
        case NodeKind::ObjectLiteral:
            return inferObject(static_cast<ObjectLiteral&>(e));
        case NodeKind::MemberExpr:
            return inferMember(static_cast<MemberExpr&>(e));
        case NodeKind::IndexExpr:
            return inferIndex(static_cast<IndexExpr&>(e));
        case NodeKind::CallExpr: {
            // Slice A: any completed call invalidates mutable narrowings
            // (the callee may have rewritten them through a closure/alias).
            Type result = inferCallOrFamily(static_cast<CallExpr&>(e));
            invalidateNarrowingAfterCall();
            return result;
        }
        case NodeKind::NewExpr:
            return inferNew(static_cast<NewExpr&>(e));
        case NodeKind::UnaryExpr:
            return inferUnary(static_cast<UnaryExpr&>(e));
        case NodeKind::UpdateExpr:
            return inferUpdate(static_cast<UpdateExpr&>(e));
        case NodeKind::BinaryExpr:
            return inferBinary(static_cast<BinaryExpr&>(e));
        case NodeKind::LogicalExpr:
            return inferLogical(static_cast<LogicalExpr&>(e));
        case NodeKind::ConditionalExpr:
            return inferConditional(static_cast<ConditionalExpr&>(e));
        case NodeKind::AssignmentExpr:
            return inferAssignment(static_cast<AssignmentExpr&>(e));
        case NodeKind::ArrowFunction:
            return withType(e, inferArrow(static_cast<ArrowFunction&>(e)));
        case NodeKind::AwaitExpr: {
            Type result = inferAwait(static_cast<AwaitExpr&>(e));
            invalidateNarrowingAfterCall();
            return result;
        }
        case NodeKind::RangeExpr:
            return inferRange(static_cast<RangeExpr&>(e));
        case NodeKind::AsExpr:
            return inferAs(static_cast<AsExpr&>(e));
        case NodeKind::NonNullExpr:
            return inferNonNull(static_cast<NonNullExpr&>(e));
        case NodeKind::WeakExpr:
            return inferWeak(static_cast<WeakExpr&>(e));
        case NodeKind::SpreadElement:
            return inferSpread(static_cast<SpreadElement&>(e));
        default:
            return withType(e, ambient());
    }
}

Type Analyzer::inferTemplate(TemplateLiteral& tl) {
    for (auto& q : tl.quasis) {
        if (q) setType(*q, Type::string());
    }
    for (auto& ex : tl.expressions) {
        if (ex) inferExpr(*ex);
    }
    return withType(tl, Type::string());
}

Type Analyzer::inferIdentifier(Identifier& id) {
    usedNames_.insert(id.name);
    if (id.name == "arguments") {
        reportBannedArguments(id.span);
        return withType(id, ambient());
    }
    // D22: `super` names the base instance inside a derived class body.
    if (id.name == "super") {
        if (!classStack_.empty()) {
            const ClassInfo* ci = findClass(classStack_.back());
            if (ci != nullptr && !ci->baseName.empty()) {
                return withType(id,
                                Type::named(TypeKind::Class, ci->baseName));
            }
        }
        reportUndefinedName(id.span, id.name);
        return withType(id, Type::error());
    }
    Binding b;
    if (!lookup(id.name, b)) {
        reportUndefinedName(id.span, id.name);
        return withType(id, Type::error());
    }
    if (id.nodeId != 0 && b.declNodeId != 0) {
        out_.resolvedBindings[id.nodeId] = b.declNodeId;
    }
    return withType(id, b.type);
}

Type Analyzer::inferArray(ArrayLiteral& al) {
    std::vector<Type> elems;
    bool sawSpread = false;
    for (auto& e : al.elements) {
        if (!e) continue;
        if (e->kind == NodeKind::SpreadElement) {
            sawSpread = true;
            auto& sp = static_cast<SpreadElement&>(*e);
            Type at = sp.argument ? inferExpr(*sp.argument) : Type::unknown();
            if (at.kind == TypeKind::Array) {
                elems.push_back(keepLiterals_ ? elemOf(at) : widen(elemOf(at)));
            } else if (at.kind == TypeKind::Class && at.name == "Set" &&
                       !at.parts.empty()) {
                elems.push_back(keepLiterals_ ? at.parts.front()
                                              : widen(at.parts.front()));
            } else if (at.kind == TypeKind::Class && at.name == "Map" &&
                       at.parts.size() >= 2) {
                if (keepLiterals_) {
                    elems.push_back(makeObjectType({}, false, true,
                                                   {at.parts[0], at.parts[1]}));
                } else {
                    elems.push_back(widen(makeObjectType(
                        {}, false, true, {at.parts[0], at.parts[1]})));
                }
            } else {
                elems.push_back(Type::unknown());
            }
            continue;
        }
        elems.push_back(keepLiterals_ ? inferExpr(*e) : widen(inferExpr(*e)));
    }
    // `as const` on a literal without spread: an array of the union of the
    // literal element types (cp3 has no readonly-array variant; the closest
    // readonly shape is this one - see the wave report). A tuple type cannot
    // lower here: the `as const` wrapper defeats the annotated-tuple emission
    // path, and the element spelling stays exact through the union.
    if (keepLiterals_ && !sawSpread) {
        Type elem = elems.empty() ? Type::unknown() : elems.front();
        for (std::size_t i = 1; i < elems.size(); ++i) {
            elem = Type::unionOf({std::move(elem), elems[i]});
        }
        return withType(al, Type::array(std::move(elem)));
    }
    Type elem = Type::unknown();
    if (!elems.empty()) {
        elem = elems.front();
        for (std::size_t i = 1; i < elems.size(); ++i) {
            elem = unify(elem, elems[i]);
        }
        // A nested-array mix (`[1, 2, [3, 4]]`): the element union has no
        // single C++ spelling, so the literal is a heterogeneous container
        // (`unknown[]`, the JS shape) instead of an error.
        if (elem.isUnion()) {
            bool hasArray = false, hasScalar = false;
            for (const Type& m : elem.parts) {
                if (m.isNullish()) continue;
                if (m.kind == TypeKind::Array) hasArray = true;
                else hasScalar = true;
            }
            if (hasArray && hasScalar) elem = Type::unknown();
        }
    }
    return withType(al, Type::array(elem));
}

Type Analyzer::inferForTarget(Expr& expr, const Type& target) {
    if (expr.kind == NodeKind::ObjectLiteral) {
        return inferObject(static_cast<ObjectLiteral&>(expr), &target);
    }
    if (expr.kind == NodeKind::ArrayLiteral &&
        (target.kind == TypeKind::Array || isTupleType(target))) {
        checkArrayLiteral(static_cast<ArrayLiteral&>(expr), target);
        return target;
    }
    Type inferred = inferExpr(expr);
    // Use the same range and precision rules as assignment checking, before
    // an enclosing expression widens the literal and loses its exact spelling.
    if (isNativeType(target) && inferred.isLiteral() &&
        inferred.literalBase == TypeKind::F64 && wouldAccept(inferred, target, false)) {
        return withType(expr, target);
    }
    return inferred;
}

Type Analyzer::inferObject(ObjectLiteral& ol, const Type* target) {
    std::vector<Field> fields;
    bool open = false;
    for (auto& p : ol.properties) {
        if (!p) continue;
        if (p->value && p->value->kind == NodeKind::SpreadElement) {
            // `{ ...src, b: 2 }`: a spread of a closed object shape contributes
            // its fields (earlier fields win, JS order); any other source keeps
            // the result open.
            const Type st = inferExpr(*p->value);
            const Shape* shape = shapeOf(st);
            if (st.isUnknown() || shape == nullptr || shape->open ||
                shape->tuple) {
                open = true;
                continue;
            }
            for (const Field& f : shape->fields) {
                if (!hasFieldNamed(fields, f.name)) fields.push_back(f);
            }
            continue;
        }
        std::string name;
        Type vt = Type::unknown();
        if (p->key && p->key->kind == NodeKind::Identifier && !p->computed) {
            name = static_cast<Identifier&>(*p->key).name;
        } else if (p->key && p->key->kind == NodeKind::StringLiteral) {
            name = static_cast<StringLiteral&>(*p->key).value;
        } else if (p->key && p->key->kind == NodeKind::NumberLiteral) {
            name = static_cast<NumberLiteral&>(*p->key).raw;
        } else {
            open = true;
        }
        if (p->value) {
            const Field* field = target && !name.empty() ? findField(shapeOf(*target), name) : nullptr;
            vt = field ? inferForTarget(*p->value, field->type) : inferExpr(*p->value);
            if (!keepLiterals_) vt = widen(vt);
        } else if (!name.empty()) {
            // D13: shorthand `{ a }` behaves as `{ a: a }`.
            Binding b;
            if (lookup(name, b)) {
                if (keepLiterals_) {
                    const auto it = constLiteralTypes_.find(b.declNodeId);
                    vt = it != constLiteralTypes_.end() ? it->second : b.type;
                } else {
                    vt = widen(b.type);
                }
            } else {
                reportUndefinedName(p->span, name);
            }
        }
        if (!name.empty() && !hasFieldNamed(fields, name)) {
            fields.push_back(Field{name, vt, false});
        }
    }
    // `as const`: the shape is built with literal field types; the label
    // itself stays an ordinary `$o{...}` one so codegen spells the value as a
    // plain all-primitive record struct, exactly like a mutable literal.
    return withType(ol, makeObjectType(std::move(fields), open, false, {}));
}

Type Analyzer::inferNew(NewExpr& n) {
    // The JS-compat family constructors (`new Int8Array(...)`, `new Array(2)`,
    // `new DataView(buf)`): nominal types from the family grammar
    // (src/language/typed-arrays/sema.cpp). A name the program shadowed is not
    // ambient, so user declarations keep the generic path below.
    if (n.callee && n.callee->kind == NodeKind::Identifier) {
        auto& id = static_cast<Identifier&>(*n.callee);
        Binding b;
        if (lookup(id.name, b)) {
            Type shared = inferSharedMemoryNew(n, b.type);
            if (!shared.isUnknown()) return withType(n, shared);
            Type message = inferMessagingNew(n, b.type);
            if (!message.isUnknown()) return withType(n, message);
        }
        // A named std import may be bound under another spelling
        // (`import { Map as M } from "std/collections"`); the construct tables
        // key on the exported name, so resolve the alias first.
        const std::string ctor = importedName(id.name);
        // `new EventEmitter()` (D74, spec §14): a language builtin, always in
        // scope. The type is nominal; its members are typed in
        // member_check.cpp and codegen lowers the construction to the runtime.
        if (lookup(id.name, b) && isAmbientType(b.type) &&
            ctor == "EventEmitter") {
            setType(id, b.type);
            // `new EventEmitter<Events>()`: an event map (v0.2.4). The map is
            // an interface / object shape whose members (or its index
            // signature) are listener function types. The bus carries it in
            // `parts[0]` so the member calls and the payload lowering can
            // check against it. A bad map fails the constructor, not the
            // bus, so the error points at the map.
            Type eventMap;
            const bool typed = !n.typeArgs.empty();
            if (typed) {
                if (n.typeArgs.size() != 1) {
                    report(diagcode::kTypeArgsOnNonGeneric, n.span,
                           "EventEmitter takes at most one type argument");
                    return withType(n, Type::error());
                }
                const Type map = resolveType(*n.typeArgs[0]);
                eventMap = map;
                const Shape* sh = map.kind == TypeKind::Object
                                      ? shapeOf(map)
                                      : nullptr;
                if (sh == nullptr || !sh->hasIndex) {
                    bool ok = false;
                    if (sh != nullptr) {
                        ok = true;
                        for (const Field& field : sh->fields) {
                            if (field.type.kind != TypeKind::Function) {
                                report(diagcode::kTypeMismatch, n.span,
                                       "the Events map's member '" + field.name +
                                           "' is not a listener function type");
                                ok = false;
                            }
                        }
                    }
                    if (!ok) {
                        report(diagcode::kTypeMismatch, n.span,
                               "an Events map is an interface or object shape "
                               "whose members are listener function types "
                               "(or an index signature of that kind)");
                        return withType(n, Type::error());
                    }
                } else if (sh->indexType.kind != TypeKind::Function) {
                    report(diagcode::kTypeMismatch, n.span,
                           "the index signature of the Events map must be a "
                           "listener function type");
                    return withType(n, Type::error());
                }
            }
            for (auto& a : n.arguments) {
                if (a) inferExpr(*a);
            }
            if (!n.arguments.empty()) {
                // The builtin has no constructor parameters (spec 14), so an
                // argument is a program error, not a missing feature.
                report(diagcode::kArityMismatch, n.span,
                       "arity mismatch: EventEmitter's constructor takes no "
                       "arguments, got " +
                           std::to_string(n.arguments.size()));
            }
            Type emitter = Type::named(TypeKind::Class, "EventEmitter");
            if (typed) emitter.parts.push_back(std::move(eventMap));
            return withType(n, std::move(emitter));
        }
        if (lookup(id.name, b) && isAmbientType(b.type) &&
            isFamilyCtorName(ctor)) {
            setType(id, b.type);
            return withType(n, inferFamilyConstruct(ctor, n.typeArgs,
                                                    n.arguments, n.span));
        }
        if (lookup(id.name, b) && isAmbientType(b.type)) {
            // `new WebSocket(url)` / `new WebSocketServer({ port })`: an
            // ambient name the network table knows (src/std/network/sema.cpp).
            setType(id, b.type);
            Type net = inferNetworkConstruct(ctor, n.arguments, n.span);
            if (!net.isUnknown()) return withType(n, net);
        }
        if (lookup(id.name, b) && isAmbientType(b.type)) {
            // `new Map<string, number>()` / `new Set<number>()`: the
            // std/collections family (src/std/collections/sema.cpp).
            setType(id, b.type);
            Type coll = inferCollectionsConstruct(ctor, n.typeArgs);
            if (!coll.isUnknown()) {
                for (auto& a : n.arguments) {
                    if (a) inferExpr(*a);
                }
                // The from-iterable forms (`new Set<T>(elements)`,
                // `new Map<K, V>(entries)`) are contextually typed: a
                // literal's elements are checked against the constructor's
                // type arguments and the literal gets the exact array type
                // (a bare literal would otherwise widen to a variant array).
                // They run after plain inference so the exact types survive.
                if (!n.arguments.empty() && n.arguments.front() &&
                    n.arguments.front()->kind == NodeKind::ArrayLiteral &&
                    coll.kind == TypeKind::Class && !coll.parts.empty()) {
                    auto& lit =
                        static_cast<ArrayLiteral&>(*n.arguments.front());
                    const Type key = coll.parts.front();
                    if (coll.name == "Set") {
                        checkArrayLiteral(lit, Type::array(key));
                    } else if (coll.parts.size() >= 2) {
                        Type entry = makeObjectType({}, false, true,
                                                    {key, coll.parts[1]});
                        checkArrayLiteral(lit, Type::array(entry));
                    }
                }
                return withType(n, coll);
            }
        }
        if (lookup(id.name, b) && isAmbientType(b.type)) {
            // `new TextEncoder(...)` / `new TextDecoder(...)`: std/text.
            setType(id, b.type);
            Type txt = inferTextConstruct(ctor, n.arguments, n.span);
            if (!txt.isUnknown()) return withType(n, txt);
        }
        if ((ctor == "Blob" || ctor == "File") && lookup(id.name, b) &&
            isAmbientType(b.type)) {
            // `new Blob(parts, options?)` / `new File(parts, name, options?)`:
            // std/data (src/std/buffer/sema.cpp).
            setType(id, b.type);
            Type data = inferDataConstruct(ctor, n.arguments, n.span);
            if (!data.isUnknown()) return withType(n, data);
        }

        if (lookup(id.name, b) && isAmbientType(b.type)) {
            // `new URL(...)` / `new URLSearchParams(...)`: std/url.
            setType(id, b.type);
            Type u = inferUrlConstruct(ctor, n.arguments, n.span);
            if (!u.isUnknown()) return withType(n, u);
        }
        if (ctor == "Date" && lookup(id.name, b) && isAmbientType(b.type)) {
            // `new Date()` / `new Date(ms)`: std/date global.
            setType(id, b.type);
            for (auto& a : n.arguments) if (a) inferExpr(*a);
            if (n.arguments.size() > 1) {
                report(diagcode::kArityMismatch, n.span,
                       "arity mismatch: Date's constructor takes 0 or 1 "
                       "arguments (optional milliseconds), got " +
                           std::to_string(n.arguments.size()));
            }
            return withType(n, Type::named(TypeKind::Class, "Date"));
        }
        // `new Promise<T>(executor)` (spec §14, DECISIONS D40): the one
        // core-language generic class whose construction is in every unit, no
        // import required. The executor is checked against the signature the
        // runtime ABI hands it: `resolve(value: T): void` and
        // `reject(reason: Error): void` for a non-`void` value, and a nullary
        // resolver for `Promise<void>`.
        if (lookup(id.name, b) && isAmbientType(b.type) && ctor == "Promise") {
            setType(id, b.type);
            if (n.typeArgs.size() > 1) {
                report(diagcode::kTypeMismatch, n.span,
                       "type mismatch: Promise takes a single type argument "
                       "(Promise<T>), got " +
                           std::to_string(n.typeArgs.size()));
            }
            Type value = Type::unknown();
            if (!n.typeArgs.empty() && n.typeArgs.front()) {
                value = resolveType(*n.typeArgs.front());
            }
            const Type resolveFn = value.isVoid()
                ? Type::function({}, Type::voidType())
                : Type::function({value}, Type::voidType());
            // The reason is an Error handle: cp3's one throw law is "only
            // `Error` and its subclasses may be thrown" (the `throw` lowering
            // boxes those handles), and the runtime ABI types the rejection
            // resolver the same way (`WithResolvers::reject` takes a
            // `Ref<::cp3::Error>`). An `$ambient` reason cannot work: a
            // void-returning function over unrepresentable parameters is the
            // D74 `Listener` shape (cp3/async/emitter.hpp), which boxes its
            // argument into an `EventValue` - no `EventValue(Ref<Error>)`
            // constructor exists, so `reject(new Error("x"))` would not
            // compile. The `.catch` handler keeps reading the reason as
            // `any`: it observes rejections, it does not create them.
            const Type rejectFn =
                Type::function({Type::named(TypeKind::Class, "Error")},
                               Type::voidType());
            const Type expected =
                Type::function({resolveFn, rejectFn}, Type::voidType());
            Expr* executor = nullptr;
            if (n.arguments.size() == 1 && n.arguments.front()) {
                executor = n.arguments.front().get();
            } else {
                report(diagcode::kArityMismatch, n.span,
                       "arity mismatch: the Promise constructor takes exactly "
                       "1 argument (the executor), got " +
                           std::to_string(n.arguments.size()));
            }
            if (executor && executor->kind != NodeKind::ArrowFunction) {
                report(diagcode::kTypeMismatch, executor->span,
                       "type mismatch: the Promise constructor's argument "
                       "must be the executor arrow");
                executor = nullptr;
            }
            if (executor) {
                auto& arrow = static_cast<ArrowFunction&>(*executor);
                if (arrow.params.size() > 2) {
                    report(diagcode::kArityMismatch, arrow.span,
                           "arity mismatch: the Promise executor takes at "
                           "most (resolve, reject), got " +
                               std::to_string(arrow.params.size()) +
                               " parameters");
                }
                if (arrow.nodeId != 0) {
                    contextualArrowTypes_[arrow.nodeId] = expected;
                    inferExpr(*executor);
                    contextualArrowTypes_.erase(arrow.nodeId);
                    return withType(n, promiseOf(value));
                }
            }
            for (auto& a : n.arguments) {
                if (a) inferExpr(*a);
            }
            return withType(n, promiseOf(value));
        }
        // User classes (spec 15): `new C(args)` checks the constructor and
        // yields the nominal instance type; abstract classes are CP3413
        // (class_conform_check.cpp).
        if (lookup(id.name, b) && b.type.kind == TypeKind::Class &&
            findClass(id.name)) {
            return withType(n, inferUserConstruct(id, b, n));
        }
    }
    if (n.callee) inferExpr(*n.callee);
    for (auto& a : n.arguments) {
        if (a && a->kind == NodeKind::SpreadElement) {
            auto& sp = static_cast<SpreadElement&>(*a);
            if (sp.argument) inferExpr(*sp.argument);
        } else if (a) {
            inferExpr(*a);
        }
    }
    // Preserve pool identity through module exports for task-lifetime checks.
    // The file entry scan fills the directional payloads during program linking.
    if (auto* id = asIdentifier(n.callee.get()); id && id->name == "WorkerPool")
        return withType(n, Type::named(TypeKind::Class, "$poolHandle"));
    return withType(n, ambient());
}

Type Analyzer::inferAwait(AwaitExpr& a) {
    // Only an `async` function (or an async arrow) and the top level may
    // await: a plain function or a non-async arrow has no coroutine to
    // suspend in.
    if (!funcStack_.empty() && !funcStack_.back().isAsync) {
        report(diagcode::kAwaitOutsideAsync, a.span,
               "'await' is only allowed in an async function or at the top "
               "level");
    }
    Type arg = a.argument ? inferExpr(*a.argument) : Type::unknown();
    if (arg.isError()) return withType(a, Type::error());
    // `Promise<T>` unwraps to T; DECISIONS D41: any other value yields itself.
    if (isPromiseType(arg)) {
        Type value = promiseValue(arg);
        // Awaiting a `Promise<void>` yields `undefined` in JS; a binding
        // cannot hold a `void` expression, so surface it as the value.
        if (value.isVoid()) return withType(a, Type::undefined());
        return withType(a, value);
    }
    return withType(a, arg);
}

Type Analyzer::inferRange(RangeExpr& r) {
    if (r.start) inferExpr(*r.start);
    if (r.end) inferExpr(*r.end);
    return withType(r, Type::array(Type::f64()));
}

Type Analyzer::inferWeak(WeakExpr& w) {
    if (w.value) inferExpr(*w.value);
    return withType(w, ambient());
}

// `expr as Type` - a compile-time-checked type assertion (TypeScript `as`).
// Only assertions between related class types (or one of them being unknown)
// and numeric conversions are legal; anything else is CP3401 (TS-only
// diagnostics rule §7 - no generic cast syntax).
Type Analyzer::inferAs(AsExpr& a) {
    // `<expr> as const` (v0.2.6): the assertion keeps the literal shape the
    // operand already has (literal types, tuples, readonly-like object
    // shapes). It emits nothing; sema does all the work.
    if (a.isConst) {
        if (!a.expression) return withType(a, Type::unknown());
        const bool prevKeep = keepLiterals_;
        keepLiterals_ = true;
        const Type t = inferExpr(*a.expression);
        keepLiterals_ = prevKeep;
        return withType(a, t);
    }
    const Type operand = a.expression ? inferExpr(*a.expression) : Type::unknown();
    Type target = Type::unknown();
    if (a.type) {
        target = resolveType(*a.type);
    }
    // Unrelated types: reject with a clear diagnostic.
    const bool operandIsClass =
        operand.kind == TypeKind::Class;
    const bool targetIsClass = target.kind == TypeKind::Class;
    // Any scalar numeric pair is a legal assertion: number <-> native and
    // native <-> native. The runtime conversion is explicit and checked.
    const bool operandIsNumeric = operand.isNumber() || isNativeType(operand) ||
                                  (operand.isLiteral() &&
                                   operand.literalBaseType().isNumber());
    const bool targetIsNumeric = target.isNumber() || isNativeType(target);
    const bool numericPair = operandIsNumeric && targetIsNumeric;
    // An empty array literal is coercible to any array/tuple target (the `[]`
    // in `[] as string[]`). Only the literal shape is granted this: a value
    // of unknown[] is not automatically an arbitrary T[].
    const bool operandIsEmptyArrayLiteral =
        a.expression && a.expression->kind == NodeKind::ArrayLiteral &&
        static_cast<const ArrayLiteral&>(*a.expression).elements.empty();
    const bool targetIsArrayOrTuple =
        target.kind == TypeKind::Array || isTupleType(target);
    const bool emptyArrayCast =
        operandIsEmptyArrayLiteral && targetIsArrayOrTuple;
    // An erased `object` holds whatever was passed in; the generated C++
    // cannot reinterpret an erased value as a concrete handle type, so an
    // assertion OUT of `object` to a non-ambient target is CP3401 - it used
    // to slip past here and fail in the C++ step with a raw clang error.
    if (isAmbientType(operand) && !isAmbientType(target) && !target.isUnknown()) {
        report(diagcode::kTypeMismatch, a.span,
               "type mismatch: '" + pretty(operand) +
                   "' cannot be asserted as '" + pretty(target) +
                   "' (an 'object' value has no concrete handle to reinterpret)");
        return withType(a, target);
    }
    if (!operandIsClass && !targetIsClass && !numericPair && !emptyArrayCast &&
        !isAmbientType(operand) && !isAmbientType(target)) {
        report(diagcode::kTypeMismatch, a.span,
               "type mismatch: '" + pretty(operand) +
                   "' cannot be asserted as '" + pretty(target) +
                   "' (unrelated types)");
    }
    return withType(a, target);
}

// `expr!` - a non-null assertion: emits a null check that throws an `Error`
// on null. Nothing else.
Type Analyzer::inferNonNull(NonNullExpr& n) {
    Type operand = n.expression ? inferExpr(*n.expression) : Type::unknown();
    if (operand.isNullable() && !operand.parts.empty()) {
        operand = operand.parts.front();
    } else if (operand.isUnion()) {
        std::vector<Type> nonNull;
        for (const Type& m : operand.parts) {
            if (!m.isNullish()) nonNull.push_back(m);
        }
        if (!nonNull.empty()) {
            operand = nonNull.size() == 1 ? nonNull.front()
                                          : Type::unionOf(std::move(nonNull));
        }
    }
    if (operand.isNullish()) {
        report(diagcode::kTypeMismatch, n.span,
               "'!' assertion on a null/undefined value");
    }
    return withType(n, operand);
}

Type Analyzer::inferSpread(SpreadElement& sp) {
    Type t = sp.argument ? inferExpr(*sp.argument) : Type::unknown();
    return withType(sp, t);
}

Expr* Analyzer::dynamicExpr(Node& n) {
    // Best-effort: treat the node as an expression if it is one.
    switch (n.kind) {
        case NodeKind::Identifier:
        case NodeKind::NumberLiteral:
        case NodeKind::StringLiteral:
        case NodeKind::BoolLiteral:
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
        case NodeKind::CallExpr:
        case NodeKind::MemberExpr:
        case NodeKind::IndexExpr:
        case NodeKind::BinaryExpr:
        case NodeKind::LogicalExpr:
        case NodeKind::UnaryExpr:
        case NodeKind::UpdateExpr:
        case NodeKind::AssignmentExpr:
        case NodeKind::ConditionalExpr:
        case NodeKind::ArrayLiteral:
        case NodeKind::ObjectLiteral:
        case NodeKind::TemplateLiteral:
            return static_cast<Expr*>(&n);
        default:
            return nullptr;
    }
}

// =============================================================================
// Arrow functions
// =============================================================================
Type Analyzer::inferArrow(ArrowFunction& arrow) {
    // A generic arrow (spec §16): the arrow owns its type parameters, so they
    // are registered before its signature is built - `T` then resolves to a
    // TypeParam inside every annotation of the parameter list, the return
    // type and the body, exactly like a generic function's.
    registerTypeParams(arrow.typeParams);

    std::vector<Type> params;
    std::vector<bool> optional;
    const auto contextual = contextualArrowTypes_.find(arrow.nodeId);
    const Type* contextualType = contextual == contextualArrowTypes_.end()
                                     ? nullptr
                                     : &contextual->second;
    buildArrowParamTypes(arrow, params, optional, contextualType);
    // A rest parameter (`...rest: T[]`) is ONE array in the arrow's type, but
    // the call signature takes the trailing arguments one by one: its
    // parameter is the element type and the signature is variadic - the shape
    // a declared function's rest parameter has (buildSig).
    std::vector<Type> callParams = params;
    std::vector<bool> callOptional = optional;
    bool rest = false;
    for (std::size_t i = 0; i < arrow.params.size() && i < params.size(); ++i) {
        const Parameter* p = arrow.params[i].get();
        if (!p || !p->isRest) continue;
        rest = true;
        Type elem = Type::unknown();
        if (p->type) {
            const Type ann = resolveType(*p->type);
            if (ann.kind == TypeKind::Array) elem = elemOf(ann);
        }
        callParams[i] = elem;
        callOptional[i] = true;
    }
    Type ret = inferArrowReturn(arrow, params);
    if (arrow.isAsync && !isPromiseType(ret)) {
        // spec §14 / D40: calling an async arrow yields a Promise.
        ret = promiseOf(ret);
    }
    Type ft = Type::function(params, ret);
    if (arrow.nodeId != 0) {
        FuncSig as;
        as.params = callParams;
        as.optional = callOptional;
        as.rest = rest;
        as.ret = ret;
        as.isAsync = arrow.isAsync;
        as.asyncValueRet = isPromiseType(ret) ? promiseValue(ret) : ret;
        as.declNodeId = arrow.nodeId;
        // The arrow's own type parameters: a call through the binding infers
        // them from the argument types, or takes them from an explicit
        // type-argument list (`f<number>(x)`).
        for (auto& tp : arrow.typeParams) {
            if (!tp) continue;
            auto it = typeNames_.find(tp->name);
            if (it != typeNames_.end()) as.typeParams.push_back(it->second);
        }
        publishFunction(as, "");
        arrowSigs_[arrow.nodeId] = std::move(as);
    }
    return ft;
}

void Analyzer::buildArrowParamTypes(ArrowFunction& arrow,
                                    std::vector<Type>& params,
                                    std::vector<bool>& optional,
                                    const Type* contextualType) {
    for (std::size_t i = 0; i < arrow.params.size(); ++i) {
        auto& p = arrow.params[i];
        if (!p) {
            params.push_back(Type::unknown());
            optional.push_back(false);
            continue;
        }
        Type pt = ambient();
        if (p->type) {
            pt = resolveType(*p->type);
        } else if (contextualType != nullptr &&
                   contextualType->kind == TypeKind::Function &&
                   i + 1 < contextualType->parts.size()) {
            // Function types store parameters followed by the return type.
            pt = contextualType->parts[i];
        } else if (p->defaultValue) {
            pt = defaultLiteralTypeFor(inferExpr(*p->defaultValue),
                                       p->defaultValue->span);
        }
        params.push_back(pt);
        optional.push_back(p->optional || p->defaultValue != nullptr);
    }
}

void Analyzer::declareArrowParams(ArrowFunction& arrow,
                                  const std::vector<Type>& params) {
    for (std::size_t i = 0; i < arrow.params.size() && i < params.size(); ++i) {
        Parameter* p = arrow.params[i].get();
        if (!p) continue;
        Type t = nullableIf(p->optional, params[i]);
        declarePattern(p->name.get(), t, false, p->nodeId);
    }
}

Type Analyzer::inferArrowReturn(ArrowFunction& arrow,
                                const std::vector<Type>& params) {
    // Slice B (contextual array literals): an array/tuple return
    // annotation is resolved once, up front, and seeds the FuncCtx so
    // `return [10, "x"];` (and an expression-body literal) is checked
    // against it single-pass - hetero-union elements keep their literal
    // types instead of the widened inference. Every other annotation
    // keeps today's unchecked-arrow behavior exactly.
    Type annRet;
    bool hasAnnRet = false;
    Type annValue;
    bool contextualArrayRet = false;
    if (arrow.returnType) {
        annRet = resolveType(*arrow.returnType);
        hasAnnRet = true;
        annValue = (arrow.isAsync && isPromiseType(annRet))
                       ? promiseValue(annRet)
                       : annRet;
        contextualArrayRet = annValue.kind == TypeKind::Array ||
                             isTupleType(annValue);
    }
    pushScope();
    declareArrowParams(arrow, params);
    Type ret = Type::unknown();
    FuncCtx ctx;
    ctx.annotated = contextualArrayRet;
    if (contextualArrayRet) ctx.ret = annValue;
    // Only an async arrow may await inside its body.
    ctx.isAsync = arrow.isAsync;
    funcStack_.push_back(ctx);
    // An arrow is a function of its own: a `break`/`continue` inside its body
    // binds to its own loops, never to a loop of the enclosing function.
    const FunctionContext outer = enterFunctionBody();
    if (arrow.body) {
        if (contextualArrayRet && arrow.expressionBody &&
            arrow.body->kind == NodeKind::ArrayLiteral) {
            checkArrayLiteral(
                static_cast<ArrayLiteral&>(*arrow.body.get()), annValue);
            ret = annValue;
        } else if (arrow.expressionBody) {
            auto& body = *static_cast<Expr*>(arrow.body.get());
            ret = widen(hasAnnRet ? inferForTarget(body, annValue) : inferExpr(body));
        } else {
            visitStmt(*static_cast<Stmt*>(arrow.body.get()));
        }
    }
    leaveFunctionBody(outer);
    FuncCtx finalCtx = funcStack_.back();
    funcStack_.pop_back();
    popScope();
    if (!arrow.expressionBody) {
        // `void` is removed (docs/design/remove-void-unknown.md): a
        // no-return body infers `undefined`, not `voidType`. Async arrows
        // get `Promise<undefined>` via the existing `promiseOf` wrap in
        // `inferArrow`. This mirrors the function-declaration site in
        // `checks/stmt/stmt_check.cpp`.
        ret = finalCtx.returnTypes.empty() ? Type::undefined()
                                           : Type::unionOf(finalCtx.returnTypes);
        // The return annotation (if any) is resolved exactly once below.
    } else if (!arrow.returnType && arrow.body &&
               arrow.body->kind != NodeKind::ReturnStatement) {
        ret = widen(ret);
    }
    if (hasAnnRet) ret = annRet;
    return ret;
}

}  // namespace cp3
