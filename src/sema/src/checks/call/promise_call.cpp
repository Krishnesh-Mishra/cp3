// =============================================================================
// src/sema/src/checks/promise_call.cpp - the Promise statics (spec 14).
//
// The `Promise` surface (spec 14, DECISIONS D40/D42):
//
//   Promise.resolve(v)     -> the promise carries `v`'s type (an explicit
//                             `<T>` or a concrete contextual `Promise<T>`
//                             narrows a compatible literal instead of
//                             widening it to `number`)
//   p.then(handler)        -> the promise carries the handler's result,
//                             unwrapped one level (see below)
//   Promise.reject(reason) -> `Promise<void>` (a rejection has no value)
//   Promise.all(iterable)  -> the values, in input order (`Promise<V[]>`)
//   Promise.race(iterable) -> the first promise to settle (`Promise<V>`)
//   Promise.any(iterable)  -> the first promise to fulfil (`Promise<V>`)
//   Promise.withResolvers<T>() -> `{ promise, resolve, reject }` (`$withResolvers`)
//
// The operand of a combinator is an array of promises; a plain value counts as
// an already-resolved promise, exactly like JS, so the result carries the
// promises' value type. Codegen (emit/async_promise.cpp) derives the exact C++
// spelling from these types.
// =============================================================================
#include "detail/analyzer.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"

namespace cp3 {

Type Analyzer::combinatorOperandValue(CallExpr& call, const std::string& prop) {
    if (call.arguments.size() != 1 || !call.arguments.front()) {
        return Type::unknown();
    }
    const Type operand = typeOfExpr(*call.arguments.front());
    if (operand.kind != TypeKind::Array || operand.parts.empty()) {
        return Type::unknown();
    }
    const Type elem = operand.parts.front();
    // Mixed arrays: plain values count as already-resolved promises (JS
    // parity), exactly like the literal-path codegen. Each arm is folded in
    // turn - a promise arm unwraps to its value, a plain arm stays itself -
    // so `[1, Promise.resolve(2), 3]` carries `Promise<number>`.
    if (elem.kind == TypeKind::Union) {
        Type acc;
        int seen = 0;
        bool sawVoid = false;
        for (const Type& m : elem.parts) {
            if (isPromiseType(m)) {
                const Type v = promiseValue(m);
                if (v.isVoid()) {
                    sawVoid = true;
                    continue;
                }
                acc = seen == 0 ? widen(v) : unify(acc, widen(v));
                ++seen;
                continue;
            }
            if (m.isVoid()) {
                sawVoid = true;
                continue;
            }
            acc = seen == 0 ? widen(m) : unify(acc, widen(m));
            ++seen;
        }
        if (seen == 0) return sawVoid ? Type::voidType() : Type::unknown();
        if (sawVoid) acc = unify(acc, Type::undefined());
        return acc;
    }
    return isPromiseType(elem) ? promiseValue(elem) : elem;
}

bool Analyzer::tryInferPromiseStaticCall(CallExpr& call, MemberExpr& m,
                                         Type& out) {
    // Instance `.then(handler)` (spec 14): the derived promise carries the
    // handler's result, unwrapped one level when the handler itself returns
    // a promise - the runtime's `unwrap_t` (cp3/async/promise.hpp:
    // `Promise<U> -> U`, else the result itself, so a no-return handler
    // yields `undefined` and a `void` handler yields `void`; see
    // `invokeFulfilled`/`resolveWith` in promise_impl.hpp). The member type
    // in member_check.cpp cannot know the handler, so it stays the
    // `Promise<unknown>` fallback for non-call reads; the call site types
    // the call here, mirroring the array callback folds
    // (src/language/arrays/sema_methods.cpp). Shapes this hook declines
    // (arity, a spread handler, explicit type arguments, a non-promise or
    // bare receiver) fall through to that generic signature unchanged.
    if (m.property == "then") {
        const Type recv = m.object ? typeOfExpr(*m.object) : Type::unknown();
        if (isPromiseType(recv) && !recv.parts.empty() &&
            call.typeArgs.empty() && call.arguments.size() == 1 &&
            call.arguments.front() &&
            call.arguments.front()->kind != NodeKind::SpreadElement) {
            Expr* handler = call.arguments.front().get();
            const Type value = promiseValue(recv);
            if (!value.isError()) {
                // `Promise<void>` hands over no value: the handler is
                // nullary, mirroring promiseMemberOf / the codegen.
                const Type handlerFn =
                    value.isVoid()
                        ? Type::function({}, promiseOf(Type::unknown()))
                        : Type::function({value}, promiseOf(Type::unknown()));
                Type ret = Type::unknown();
                bool typed = false;
                if (handler->kind == NodeKind::ArrowFunction) {
                    auto& arrow = static_cast<ArrowFunction&>(*handler);
                    const bool contextual = arrow.nodeId != 0;
                    if (contextual) {
                        contextualArrowTypes_[arrow.nodeId] = handlerFn;
                    }
                    const Type fnType = inferExpr(*handler);
                    if (contextual) {
                        contextualArrowTypes_.erase(arrow.nodeId);
                    }
                    if (fnType.kind == TypeKind::Function &&
                        !fnType.parts.empty()) {
                        ret = fnType.parts.back();
                        typed = true;
                        // The extra-required-parameter diagnostic checkArgs
                        // reports for a contextually typed arrow (the
                        // handler may declare fewer parameters than the
                        // promise supplies, never more required ones).
                        const std::size_t supplied = value.isVoid() ? 0 : 1;
                        for (std::size_t pi = supplied;
                             pi < arrow.params.size(); ++pi) {
                            const Parameter* extra = arrow.params[pi].get();
                            if (extra == nullptr || extra->optional ||
                                extra->defaultValue || extra->isRest) {
                                continue;
                            }
                            const Identifier* name =
                                asIdentifier(extra->name.get());
                            const std::string label =
                                name != nullptr && !name->name.empty()
                                    ? " '" + name->name + "'"
                                    : std::string();
                            report(diagcode::kTypeMismatch, extra->span,
                                   "callback parameter" + label +
                                       " has no corresponding argument; the "
                                       "callback provides only " +
                                       std::to_string(supplied));
                        }
                    }
                } else {
                    // A named function / function-typed binding: its own
                    // signature types the call (the runtime takes any
                    // callable). Function assignability is deferred in
                    // wouldAccept, so this only reports a handler that is
                    // not callable at all, as checkArgs did.
                    const Type fnType = inferExpr(*handler);
                    checkAssign(fnType, handlerFn, handler->span, false);
                    if (fnType.kind == TypeKind::Function &&
                        !fnType.parts.empty()) {
                        ret = fnType.parts.back();
                        typed = true;
                    }
                }
                if (!typed) {
                    // Fail closed to today's member typing, without
                    // inferring the handler a second time.
                    out = withType(call, promiseOf(Type::unknown()));
                    return true;
                }
                Type result = ret;
                if (isPromiseType(result)) {
                    result = promiseValue(result);
                }
                result = widen(result);
                if (result.isError() || isAmbientType(result)) {
                    result = Type::unknown();
                }
                out = withType(call, promiseOf(result));
                return true;
            }
        }
    }
    if (!m.object || m.object->kind != NodeKind::Identifier ||
        static_cast<Identifier&>(*m.object).name != "Promise") {
        return false;
    }
    if (m.property == "allSettled") {
        // The runtime result is an array of settlement records. The record is
        // carried by the `$settled` object marker; codegen spells it
        // `cp3::runtime::Settled<T>` so the binding and the runtime result
        // agree (the array surface then types normally).
        inferArgs(call);
        const Type value = combinatorOperandValue(call, m.property);
        out = withType(call,
                       promiseOf(Type::array(promiseSettledRecordType(value))));
        return true;
    }
    if (m.property == "all" || m.property == "race" || m.property == "any") {
        inferArgs(call);
        const Type value = combinatorOperandValue(call, m.property);
        out = withType(call, promiseOf(m.property == "race" ||
                                             m.property == "any"
                                                 ? value
                                                 : Type::array(value)));
        return true;
    }
    if (m.property == "withResolvers") {
        // The type argument names the value the promise carries; omitting it
        // leaves `unknown` (as in TypeScript's `Promise.withResolvers()`).
        if (call.arguments.size() != 0) {
            report(diagcode::kArityMismatch, call.span,
                   "arity mismatch: Promise.withResolvers takes no arguments");
            out = withType(call, Type::unknown());
            return true;
        }
        Type value = Type::unknown();
        if (!call.typeArgs.empty() && call.typeArgs.front()) {
            value = resolveType(*call.typeArgs.front());
        }
        out = withType(call, promiseWithResolversRecordType(value));
        return true;
    }
    if (m.property != "resolve" && m.property != "reject") return false;
    inferArgs(call);
    if (m.property == "reject") {
        // A rejection carries no observable value; cp3 models it as
        // `Promise<void>` (JS types it `Promise<never>`).
        out = withType(call, promiseOf(Type::voidType()));
        return true;
    }
    // `Promise.resolve(v)`: the promise carries `v`'s type. An existing promise
    // passes through unchanged (JS identity); no argument resolves with
    // `undefined`.
    Type value = Type::undefined();
    Expr* arg = call.arguments.empty() ? nullptr : call.arguments.front().get();
    if (arg) {
        if (arg->kind == NodeKind::SpreadElement) {
            // `Promise.resolve(...values)`: the promise carries the source
            // array's element type - the spread is the literal form of a
            // one-parameter call, so the first element is the value.
            auto& sp = static_cast<SpreadElement&>(*arg);
            Type st = sp.argument ? typeOfExpr(*sp.argument) : Type::unknown();
            Type elem = st.kind == TypeKind::Array && !st.parts.empty()
                            ? st.parts.front() : Type::unknown();
            if (elem.isLiteral()) elem = elem.literalBaseType();
            out = withType(call, promiseOf(elem));
            return true;
        }
        const Type raw = typeOfExpr(*arg);
        value = raw;
        // TS infers `Promise<number>` (not `Promise<1>`) for
        // `Promise.resolve(1)`: a literal widens in a generic instantiation.
        if (value.isLiteral()) value = value.literalBaseType();
        if (isPromiseType(value)) {
            out = withType(call, value);
            return true;
        }
        // An explicit `Promise.resolve<T>(v)` type argument, or a concrete
        // contextual `Promise<T>` (a call parameter type recorded by
        // checkArgs in call_check.cpp, or the annotation of the declarator
        // whose initializer is being inferred - declareDeclarator
        // pre-declares that binding, unpublished and un-numbered, in the
        // innermost scope while the initializer runs), narrows the literal
        // instead of widening it - but only when the argument actually fits
        // `T` (an integral literal adopts a native `T` by range via
        // wouldAccept; a `number` variable never narrows to `i64`), so an
        // incompatible argument keeps today's inferred type and the
        // surrounding assignment reports the mismatch as before.
        std::optional<Type> expected;
        bool explicitArg = false;
        bool contextualSeen = false;
        if (!call.typeArgs.empty() && call.typeArgs.front()) {
            explicitArg = true;
            expected = resolveType(*call.typeArgs.front());
        } else {
            if (call.nodeId != 0) {
                const auto ctx = contextualArrowTypes_.find(call.nodeId);
                if (ctx != contextualArrowTypes_.end() &&
                    isPromiseType(ctx->second) &&
                    ctx->second.parts.size() == 1) {
                    contextualSeen = true;
                    expected = promiseValue(ctx->second);
                }
            }
            if (!expected && !contextualSeen && !scopes_.empty()) {
                int candidates = 0;
                Type found;
                for (const auto& entry : scopes_.back()) {
                    const Binding& b = entry.second;
                    if (b.publish || b.declNodeId != 0 || b.isFunction) {
                        continue;
                    }
                    if (!isPromiseType(b.type) || b.type.parts.size() != 1) {
                        continue;
                    }
                    const Type cand = b.type.parts.front();
                    if (cand.isUnknown() || cand.isError() ||
                        isAmbientType(cand) ||
                        cand.kind == TypeKind::TypeParam) {
                        continue;
                    }
                    found = cand;
                    ++candidates;
                }
                if (candidates == 1) expected = found;
            }
        }
        const bool usable =
            expected && !expected->isError() && !expected->isUnknown() &&
            !isAmbientType(*expected) &&
            (explicitArg || expected->kind != TypeKind::TypeParam);
        if (usable && !raw.isError() &&
            wouldAccept(raw, *expected, false)) {
            out = withType(call, promiseOf(*expected));
            return true;
        }
    }
    out = withType(call, promiseOf(value));
    return true;
}

Type Analyzer::promiseSettledRecordType(const Type& value) {
    const Type reason = Type::named(TypeKind::Class, "Error");
    std::vector<Field> fields{
        Field{"ok", Type::boolean(), false},
        // The runtime struct default-constructs the slot on rejection; the
        // `ok` flag carries the status.
        Field{"value", value, false},
        Field{"reason", reason, false},
    };
    Type st = makeObjectType(std::move(fields), false, false, {});
    const auto label = shapes_.find(st.name);
    if (label != shapes_.end()) {
        Shape shape = label->second;
        st.name = "$settled";
        shapes_[st.name] = std::move(shape);
    }
    st.parts.push_back(value);
    return st;
}

Type Analyzer::promiseWithResolversRecordType(const Type& value) {
    const Type error = Type::named(TypeKind::Class, "Error");
    Type promiseClass = Type::named(TypeKind::Class, "Promise");
    promiseClass.parts.push_back(value);
    const bool isVoid = value.isVoid();
    std::vector<Type> resolveParams;
    if (!isVoid) resolveParams.push_back(value);
    // The documented surface (docs/.../promise.md) types both resolvers
    // `(...) => undefined`; spelling the field `undefined`-returning keeps
    // the destructured binding's C++ shape identical to a source-annotated
    // `(value: T) => undefined` function, so the two classify to one
    // std::function spelling. The runtime record keeps its
    // std::function<void(...)> members; codegen bridges the ABI at the
    // accessor (it is the one boundary that crosses between the two).
    std::vector<Field> fields{
        Field{"promise", promiseClass, false},
        Field{"resolve",
              Type::function(std::move(resolveParams), Type::undefined()),
              false},
        Field{"reject", Type::function({error}, Type::undefined()), false},
    };
    Type st = makeObjectType(std::move(fields), false, false, {});
    const auto label = shapes_.find(st.name);
    if (label != shapes_.end()) {
        Shape shape = label->second;
        st.name = "$withResolvers";
        shapes_[st.name] = std::move(shape);
    }
    st.parts.push_back(value);
    return st;
}

}  // namespace cp3
