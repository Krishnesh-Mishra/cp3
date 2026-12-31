// =============================================================================
// src/sema/src/checks/ops_check.cpp - operator expression inference.
//
// Owns unary/update, binary (arithmetic + comparison), logical, conditional and
// assignment inference, including the compound-assignment result rules and the
// assignment-target checks (`targetTypeOf` / `checkAssignToTarget`). Primary and
// member/call inference live in expr_check.cpp / member_check.cpp (STYLE.md §8).
// =============================================================================
#include "detail/analyzer.h"

#include "cp3/host/native_bindings.hpp"

#include <cstddef>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_types.hpp"

namespace cp3 {

namespace {

bool isNumberLiteralValue(const Type& t) {
    return t.isLiteral() && t.literalBase == TypeKind::F64;
}

// True for an operand a native arithmetic operator can consume: a native value
// or an ordinary cp3 number (a number literal included).
bool isNumericOperand(const Type& t) {
    return isNativeType(t) || isNumberish(t);
}

// Slice A: a concrete scalar operand a nullish literal may be compared
// against with an equality operator without a native-width mix error
// (`x === null` after assignment narrowing left `x` with a native view).
// Never a nullish or ambient/permissive operand (`isPermissive` covers
// error/unknown/ambient).
bool isNullishEqualityScalar(const Type& t) {
    if (t.isNullish() || isPermissive(t)) return false;
    return isNativeType(t) || isNumberish(t) || isStringish(t) ||
           t.isBoolean() ||
           (t.isLiteral() && t.literalBase == TypeKind::Boolean);
}

// An enum with an integral backing (spec 04): its value has a numeric
// reading, so the operator table can treat it like a number. A
// string-backed enum has none, and an enum name the table does not know
// stays rejected.
bool isNumberBackedEnum(const std::unordered_map<std::string, EnumInfo>& table,
                        const Type& t) {
    if (t.kind != TypeKind::Enum) return false;
    const auto found = table.find(t.name);
    return found != table.end() && !found->second.stringBacked;
}

// spec 04 / TS parity: any pair of number-backed enums reads as numbers for
// arithmetic and relational operators. String-backed enums have no numeric
// reading and cannot take part.
bool hasEnumNumberPair(const std::unordered_map<std::string, EnumInfo>& table,
                       const Type& l, const Type& r) {
    if (isNumericOperand(l) && isNumericOperand(r)) return true;
    const bool lEnum = isNumberBackedEnum(table, l);
    const bool rEnum = isNumberBackedEnum(table, r);
    if (lEnum && rEnum) return true;
    if (lEnum) return isNumericOperand(r);
    if (rEnum) return isNumericOperand(l);
    return false;
}

}  // namespace

// =============================================================================
// Unary + update
// =============================================================================
Type Analyzer::inferUnary(UnaryExpr& u) {
    Type ot = u.operand ? inferExpr(*u.operand) : Type::unknown();
    Type t = Type::unknown();
    switch (u.op) {
        case UnaryOp::Not:
            t = Type::boolean();
            break;
        case UnaryOp::Typeof:
            t = Type::string();
            break;
        case UnaryOp::Delete:
            checkBannedDelete(u.span);
            t = Type::boolean();
            break;
        case UnaryOp::Void:
            t = Type::undefined();
            break;
        case UnaryOp::Negate:
        case UnaryOp::Plus:
        case UnaryOp::BitNot:
            t = arithmeticUnaryResult(u, ot);
            break;
    }
    return withType(u, t);
}

Type Analyzer::arithmeticUnaryResult(UnaryExpr& u, const Type& ot) {
    if (isPermissive(ot)) return Type::f64();
    // Negating a numeric literal keeps a literal type, so `let a: r_'i8' =
    // -1;` sees an integral value in range instead of a widened `number`.
    // (Codegen's integralLiteralValue already folds the same shape.)
    if (u.op == UnaryOp::Negate && ot.isLiteral() &&
        ot.literalBase == TypeKind::F64) {
        // Keep the exact spelling for the 64-bit boundaries: `-9223372036854775808`
        // fits i64 even though its positive magnitude does not fit i64.
        const std::string raw =
            ot.numberRaw.empty() ? std::string() : "-" + ot.numberRaw;
        return Type::numberLiteral(-ot.numberValue, raw);
    }
    if (isNativeType(ot)) {
        // C++ allows `-`, `+` and `~` on every integer, and `-`/`+` on floats.
        // The declared type keeps its native width; the C++ compiler applies
        // any integral promotion in the generated expression.
        if (u.op == UnaryOp::BitNot && !isNativeInteger(ot)) {
            report(diagcode::kInvalidOperandTypes, u.span,
                   "invalid operand type '" + pretty(ot) +
                       "' for unary '~' (an integer type is required)");
            return Type::error();
        }
        return ot;
    }
    if (isNumberish(ot)) return Type::f64();
    if (u.op == UnaryOp::Negate && ot.isUnion()) return Type::f64();
    report(diagcode::kInvalidOperandTypes, u.span,
           "invalid operand type '" + pretty(ot) + "' for unary '" +
               unaryText(u.op) + "'");
    return Type::f64();
}

std::string Analyzer::unaryText(UnaryOp op) const {
    switch (op) {
        case UnaryOp::Not: return "!";
        case UnaryOp::Negate: return "-";
        case UnaryOp::Plus: return "+";
        case UnaryOp::BitNot: return "~";
        case UnaryOp::Typeof: return "typeof";
        case UnaryOp::Delete: return "delete";
        case UnaryOp::Void: return "void";
    }
    return "?";
}

Type Analyzer::inferUpdate(UpdateExpr& up) {
    if (up.operand) {
        if (up.operand->kind == NodeKind::Identifier) {
            auto& id = static_cast<Identifier&>(*up.operand);
            Binding b;
            if (!lookup(id.name, b)) {
                reportUndefinedName(id.span, id.name);
            } else if (b.isConst) {
                report(diagcode::kConstReassignment, up.span,
                       "cannot reassign to const '" + id.name + "'");
            }
            if (b.declNodeId != 0) out_.resolvedBindings[id.nodeId] = b.declNodeId;
            setType(id, b.type);
        } else {
            inferExpr(*up.operand);
            if (up.operand->kind == NodeKind::MemberExpr) {
                // v0.2.6 `as const`: `obj.field++` / `obj.field--` mutate the
                // field, which the assertion forbids (same binding-identity
                // rule as the assignment target).
                const auto& me = static_cast<MemberExpr&>(*up.operand);
                if (me.object && me.object->kind == NodeKind::Identifier) {
                    const auto& objId = static_cast<const Identifier&>(*me.object);
                    Binding ob;
                    if (lookup(objId.name, ob, /*countAsUse*/ false) &&
                        constBindings_.count(ob.declNodeId) != 0) {
                        report(diagcode::kAsConstMutation, up.span,
                               "cannot update property of an as-const value; the "
                               "value is readonly like a const binding");
                    }
                }
            }
        }
    }
    // `++`/`--` keep a native operand's declared width (C++ narrows back to
    // the lvalue type); ordinary numbers stay `number`.
    const Type operandType = up.operand ? typeOfExpr(*up.operand)
                                        : Type::unknown();
    return withType(up, isNativeType(operandType) ? operandType : Type::f64());
}

// =============================================================================
// Binary + logical + conditional
// =============================================================================
Type Analyzer::inferInstanceof(BinaryExpr& be) {
    Type l = be.left ? inferExpr(*be.left) : Type::unknown();
    const Identifier* id =
        be.right && be.right->kind == NodeKind::Identifier
            ? static_cast<const Identifier*>(be.right.get())
            : nullptr;
    const bool targetKnown =
        id != nullptr &&
        (findClass(id->name) != nullptr || isErrorClassName(id->name) ||
         isBufferClassName(id->name));
    if (!targetKnown) {
        report(diagcode::kTypeMismatch, be.right ? be.right->span : be.span,
               "the right operand of 'instanceof' must be a class name");
    }
    bool classLike = l.kind == TypeKind::Class || l.kind == TypeKind::Unknown ||
                     l.kind == TypeKind::Error || l.kind == TypeKind::Null ||
                     l.kind == TypeKind::Undefined || isPermissive(l);
    if (l.kind == TypeKind::Nullable && !l.parts.empty() &&
        l.parts.front().kind == TypeKind::Class) {
        classLike = true;
    }
    if (l.kind == TypeKind::Union) {
        int values = 0;
        bool oneClass = false;
        for (const Type& part : l.parts) {
            if (part.kind == TypeKind::Null ||
                part.kind == TypeKind::Undefined) {
                continue;
            }
            ++values;
            oneClass = part.kind == TypeKind::Class;
        }
        if (values == 1 && oneClass) classLike = true;
    }
    if (!classLike) {
        report(diagcode::kInvalidOperandTypes, be.span,
               "invalid left operand of type '" + pretty(l) +
                   "' for 'instanceof'");
    }
    return withType(be, Type::boolean());
}

Type Analyzer::inferBinary(BinaryExpr& be) {
    if (be.op == BinaryOp::Instanceof) return inferInstanceof(be);
    Type l = be.left ? inferExpr(*be.left) : Type::unknown();
    Type r = be.right ? inferExpr(*be.right) : Type::unknown();
    Type t = evalBinary(be.op, l, r, be.span, &be);
    return withType(be, t);
}

Type Analyzer::evalBinary(BinaryOp op, const Type& l, const Type& r,
                          const SourceSpan& span, const BinaryExpr* be) {
    const bool permissive = isPermissive(l) || isPermissive(r);
    // Native numeric operands (v0.3.0 §3.2/§3.3): an integral literal that
    // fits adopts the native type, so `n % 2` and `n + 1` stay native; any
    // other operand pair is a CP3411 error from evalNativeBinary (no implicit
    // numeric conversions).
    Type ln = l;
    Type rn = r;
    if (isNativeType(ln) && isNumberLiteralValue(r) &&
        nativeCanRepresentLiteral(ln, r)) {
        rn = ln;
    } else if (isNativeType(rn) && isNumberLiteralValue(l) &&
               nativeCanRepresentLiteral(rn, l)) {
        ln = rn;
    }
    // Slice A: a nullish literal compared with a scalar is a boolean
    // question, not a native-width mix. f64 operands always reached the
    // equality arm below (they are not native, so they never entered
    // evalNativeBinary); a narrowed native view (`i32` after `x = 7`)
    // was rejected there with CP3411. Fall through to that same arm,
    // which types the result bool (and keeps the loose-== warning).
    // Genuine mixes (i32 vs string, differing native widths) still error.
    const bool equalityOp =
        op == BinaryOp::Equal || op == BinaryOp::NotEqual ||
        op == BinaryOp::StrictEqual || op == BinaryOp::StrictNotEqual;
    const bool nullishVsScalar =
        equalityOp &&
        ((ln.isNullish() && isNullishEqualityScalar(rn)) ||
         (rn.isNullish() && isNullishEqualityScalar(ln)));
    if (!permissive && (isNativeType(ln) || isNativeType(rn)) &&
        !nullishVsScalar) {
        if (auto native = evalNativeBinary(op, ln, rn, span)) return *native;
    }
    const bool numericPair = hasEnumNumberPair(enums_, ln, rn);
    switch (op) {
        case BinaryOp::Add:
            if (permissive) return ambient();
            if (hasEnumNumberPair(enums_, ln, rn)) return Type::f64();
            if (isStringish(l) && isStringish(r)) return Type::string();
            reportOrSuggest(diagcode::kMixedTypeArithmetic, span, be, l, r,
                            "type mismatch: mixed-type arithmetic with '+' on '" +
                                pretty(l) + "' and '" + pretty(r) +
                                "' (only number+number or string+string is allowed)");
            return Type::error();
        case BinaryOp::Subtract:
        case BinaryOp::Multiply:
        case BinaryOp::Divide:
        case BinaryOp::Modulo:
        case BinaryOp::Power:
        case BinaryOp::BitAnd:
        case BinaryOp::BitOr:
        case BinaryOp::BitXor:
        case BinaryOp::ShiftLeft:
        case BinaryOp::ShiftRight:
        case BinaryOp::UnsignedShiftRight:
            if (permissive) return ambient();
            if (hasEnumNumberPair(enums_, ln, rn)) return Type::f64();
            reportOrSuggest(diagcode::kMixedTypeArithmetic, span, be, l, r,
                            "type mismatch: mixed-type arithmetic with '" +
                                binaryText(op) + "' on '" + pretty(l) + "' and '" +
                                pretty(r) + "' (both operands must be number)");
            return Type::error();
        case BinaryOp::LessThan:
        case BinaryOp::GreaterThan:
        case BinaryOp::LessThanEqual:
        case BinaryOp::GreaterThanEqual:
            if (permissive) return Type::boolean();
            if (numericPair || (isStringish(l) && isStringish(r))) {
                return Type::boolean();
            }
            report(diagcode::kInvalidOperandTypes, span,
                   "invalid operand types '" + pretty(l) + "' and '" +
                       pretty(r) + "' for comparison '" + binaryText(op) + "'");
            return Type::boolean();
        case BinaryOp::Equal:
        case BinaryOp::NotEqual:
        case BinaryOp::StrictEqual:
        case BinaryOp::StrictNotEqual:
            // CP3520: comparing a nullish literal (`null`/`undefined`) loosely.
            // In JS, `null == undefined` is true; in cp3 it is false (flavor
            // must match). Call it out so the reader does not lean on JS semantics.
            if (be && (be->op == BinaryOp::Equal || be->op == BinaryOp::NotEqual)) {
                auto hasNullishLit = [](Expr* e) {
                    return e && (e->kind == NodeKind::NullLiteral ||
                                 e->kind == NodeKind::UndefinedLiteral);
                };
                const bool leftLit = hasNullishLit(be->left.get());
                const bool rightLit = hasNullishLit(be->right.get());
                if (leftLit || rightLit) {
                    reportWarning(diagcode::kLooseEqualityNullish, be->span,
                                  "comparing against a nullish literal (`null` "
                                  "or `undefined`) with `==`: cp3 matches only the "
                                  "same flavor (null == undefined is false; JS "
                                  "coerces them); use === for a literal check");
                }
            }
            return Type::boolean();
        case BinaryOp::In:
            return Type::boolean();
        case BinaryOp::Instanceof:
            return Type::boolean();
    }
    return Type::unknown();
}

std::string Analyzer::binaryText(BinaryOp op) const {
    switch (op) {
        case BinaryOp::Add: return "+";
        case BinaryOp::Subtract: return "-";
        case BinaryOp::Multiply: return "*";
        case BinaryOp::Divide: return "/";
        case BinaryOp::Modulo: return "%";
        case BinaryOp::Power: return "**";
        case BinaryOp::Equal: return "==";
        case BinaryOp::NotEqual: return "!=";
        case BinaryOp::StrictEqual: return "===";
        case BinaryOp::StrictNotEqual: return "!==";
        case BinaryOp::LessThan: return "<";
        case BinaryOp::GreaterThan: return ">";
        case BinaryOp::LessThanEqual: return "<=";
        case BinaryOp::GreaterThanEqual: return ">=";
        case BinaryOp::BitAnd: return "&";
        case BinaryOp::BitOr: return "|";
        case BinaryOp::BitXor: return "^";
        case BinaryOp::ShiftLeft: return "<<";
        case BinaryOp::ShiftRight: return ">>";
        case BinaryOp::UnsignedShiftRight: return ">>>";
        case BinaryOp::In: return "in";
        case BinaryOp::Instanceof: return "instanceof";
    }
    return "?";
}

Type Analyzer::inferLogical(LogicalExpr& le) {
    Type l = le.left ? inferExpr(*le.left) : Type::unknown();
    Type r = Type::unknown();
    if (le.left && le.right &&
        (le.op == LogicalOp::And || le.op == LogicalOp::Or ||
         le.op == LogicalOp::Nullish)) {
        pushScope(/*restoreFlow*/ true);
        std::vector<ConditionNarrowing> narrows;
        // Right operand sees the left's true branch for &&, and its false
        // branch for || and ??.
        collectCondNarrowings(*le.left, le.op == LogicalOp::And, narrows);
        applyConditionNarrowings(narrows, false);
        r = inferExpr(*le.right);
        popScope();
    } else if (le.right) {
        r = inferExpr(*le.right);
    }
    Type t = Type::unknown();
    switch (le.op) {
        case LogicalOp::And:
        case LogicalOp::Or:
            if (isPermissive(l) || isPermissive(r)) {
                t = ambient();
            } else {
                t = unify(widen(l), widen(r));
            }
            break;
        case LogicalOp::Nullish: {
            Type left = stripNullish(l);
            // A statically nullish left side (`null ?? x`) never produces a
            // value, so the result is the right operand. `stripNullish` folds
            // nullish literals to `unknown` too, so test the source type.
            if (isStaticallyNullish(l)) {
                t = isPermissive(r) ? ambient() : widen(r);
            } else if (isPermissive(left) || isPermissive(r)) {
                t = ambient();
            } else if (isNativeInteger(left) && isNumberLiteralValue(r) &&
                       nativeCanRepresentLiteral(left, r)) {
                // Widening the literal first loses its exact spelling and
                // makes an otherwise native join (e.g. i64 ?? 0) an error.
                t = left;
            } else {
                t = unify(widen(left), widen(r));
            }
            break;
        }
    }
    return withType(le, t);
}

Type Analyzer::inferConditional(ConditionalExpr& ce) {
    std::vector<ConditionNarrowing> narrows;
    if (ce.condition) {
        inferExpr(*ce.condition);
        checkCondition(typeOfExpr(*ce.condition), ce.condition->span);
        collectCondNarrowings(*ce.condition, true, narrows);
    }
    pushScope(/*restoreFlow*/ true);
    applyConditionNarrowings(narrows, false);
    Type a = ce.whenTrue ? inferExpr(*ce.whenTrue) : Type::unknown();
    popScope();
    std::vector<ConditionNarrowing> elseNarrows;
    if (ce.condition) collectCondNarrowings(*ce.condition, false, elseNarrows);
    pushScope(/*restoreFlow*/ true);
    applyConditionNarrowings(elseNarrows, false);
    Type b = ce.whenFalse ? inferExpr(*ce.whenFalse) : Type::unknown();
    popScope();
    Type t;
    if (keepLiterals_) {
        // `as const`: literal arms stay literals in a conditional type query
        // (the frozen `unify` always widens literals).
        if (a.isError() || b.isError()) {
            t = Type::unknown();
        } else if (a == b) {
            t = a;
        } else {
            t = Type::unionOf({std::move(a), std::move(b)});
        }
    } else if ((isNativeType(a) && isNumberLiteralValue(b)) ||
               (isNativeType(b) && isNumberLiteralValue(a))) {
        // Keep the exact literal spelling until the native fit check runs.
        t = unify(a, b);
        if (t.isError()) {
            report(diagcode::kMixedTypeArithmetic, ce.span,
                   "type mismatch: the ternary literal does not fit the other branch's native type");
        }
    } else {
        t = unify(widen(a), widen(b));
    }
    return withType(ce, t);
}

// =============================================================================
// Assignment
// =============================================================================
Type Analyzer::inferAssignment(AssignmentExpr& ae) {
    if (!ae.target) {
        if (ae.value) inferExpr(*ae.value);
        return Type::unknown();
    }
    Type valType;
    // Apply the destination width before numeric elements widen, just as
    // for an annotated declaration. This also covers indexed assignments.
    const Type targetArrayType = targetTypeOf(*ae.target);
    if (ae.value && ae.value->kind == NodeKind::ArrayLiteral &&
        (targetArrayType.kind == TypeKind::Array ||
         (isTupleType(targetArrayType) &&
          static_cast<const ArrayLiteral&>(*ae.value).elements.empty()))) {
        checkArrayLiteral(static_cast<ArrayLiteral&>(*ae.value),
                          targetArrayType);
        valType = targetArrayType;
    } else
    if (ae.value && ae.value->kind == NodeKind::ArrowFunction) {
        // A member-typed arrow RHS gets the declared signature as the
        // contextual type, mirroring call arguments: `obj.f = (s) => ...`
        // types `s` from the field's declared parameter type.
        const Type targetType = targetTypeOf(*ae.target);
        if (targetType.kind == TypeKind::Function && ae.value->nodeId != 0) {
            contextualArrowTypes_[ae.value->nodeId] = targetType;
            valType = inferExpr(*ae.value);
            contextualArrowTypes_.erase(ae.value->nodeId);
        } else {
            valType = inferExpr(*ae.value);
        }
    } else {
        valType = ae.value ? inferForTarget(*ae.value, targetArrayType) : Type::unknown();
    }
    // Assignment invalidates member narrowing for that target (fail closed).
    // After the RHS has been read: `cur = cur.next` still sees the old
    // narrowing on the RHS, and only later reads are un-narrowed.
    if (ae.target->kind == NodeKind::Identifier) {
        const std::string prefix =
            static_cast<Identifier&>(*ae.target).name + ":";
        for (auto it = narrowedMembersByKey_.begin();
             it != narrowedMembersByKey_.end();) {
            if (it->first.rfind(prefix, 0) == 0) it = narrowedMembersByKey_.erase(it);
            else ++it;
        }
    } else if (ae.target->kind == NodeKind::MemberExpr) {
        narrowedMembersByKey_.erase(memberKeyFor(*ae.target));
    }
    // Assignment narrows a binding for the remainder of this scope (the same
    // rule as TypeScript assignment narrowing): after `v = 4` a plain read of
    // `v` sees `number`, so `return v + 1` after the early-return branch
    // joins without error. The use narrows the binding to whatever checked
    // shape the assignment lands at.
    // Slice A: a numeric literal fitting several native-integer
    // alternatives of a hetero union slot is ambiguous (CP3411).
    if (ae.op == AssignOp::Assign && ae.value) {
        checkAmbiguousNumericLiteral(valType, targetArrayType,
                                     ae.value->span);
    }
    checkAssignToTarget(*ae.target, valType, ae.span);
    if (!valType.isError()) {
        narrowAssignmentView(*ae.target, valType, ae.span);
    }
    if (ae.op == AssignOp::Assign) {
        return withType(ae, valType);
    }
    Type targetType = targetTypeOf(*ae.target);
    Type result = compoundResult(ae.op, targetType, valType, ae.span);
    if (!result.isError()) {
        // Compound-assignment narrows to the compound result type.
        narrowAssignmentView(*ae.target, result, ae.span);
        checkAssignToTarget(*ae.target, result, ae.span, /*constCheck*/ true);
    }
    return withType(ae, result);
}

// True when an assignment target's member read is always volatile (a `weak`
// field: every read is a weak lock, typed `T | undefined`), so flow narrowing
// of the stored type does not apply to reads of that member.
bool Analyzer::isWeakMemberTarget(const MemberExpr& m) const {
    // Resolve the receiver's class name.
    std::string className;
    if (m.object && m.object->kind == NodeKind::Identifier) {
        Binding b;
        if (!lookup(static_cast<Identifier&>(*m.object).name, b)) return false;
        if (b.type.kind != TypeKind::Class || b.type.name.empty()) return false;
        className = b.type.name;
    } else if (m.object && m.object->kind == NodeKind::ThisExpr) {
        if (classStack_.empty()) return false;
        className = classStack_.back();
    } else {
        return false;
    }
    // Find the member through the class hierarchy.
    const ClassInfo* ci = findClass(className);
    std::set<std::string> seen;
    while (ci && seen.insert(ci->name).second) {
        for (const ClassMemberInfo& mem : ci->members) {
            if (mem.name == m.property) return mem.isWeak;
        }
        if (ci->baseName.empty()) break;
        ci = findClass(ci->baseName);
    }
    return false;
}

// Assignment narrowing: the binding's recorded type lowers to whatever the
// assignment leaves in it (widened through literals), never to an error
// and never beyond what the declared binding accepts.
//
// D65/spec 03 (native literal adoption): under a non-TypeScript vocabulary,
// an integral literal stored into a native-typed slot keeps the slot's
// declared native width (Rust infers the literal against the expected
// type) instead of widening to `number`. The store was range-checked by
// checkAssign just before this runs, so this only picks which type later
// reads see. TypeScript projects keep the literal -> number widening.
Type Analyzer::narrowedViewForStored(const Type& stored, const Type& slot) {
    if (stored.isError()) return stored;
    if (slot.isUnion()) {
        if (stored.isLiteral()) {
            // A literal adopts the first union member it fits (the
            // native-width adoption below, generalized to union slots):
            // `v = 41` into `i32 | string` narrows to i32, never to the
            // widened f64 a bare literal would otherwise become.
            for (const Type& member : slot.parts) {
                if (wouldAccept(stored, member, false)) return member;
            }
            return widen(stored);
        }
        // A precise stored type that fits the slot (a member, a subtype
        // of a member, or a narrower union) narrows to itself.
        if (wouldAccept(stored, slot, false)) return stored;
        return widen(stored);
    }
    if (slot.isNullable() && !slot.parts.empty()) {
        const Type& inner = slot.parts[0];
        if (stored.isNullish()) return stored;
        if (stored.isLiteral()) {
            if (wouldAccept(stored, inner, false)) return inner;
            return widen(stored);
        }
        if (wouldAccept(stored, inner, false)) return stored;
        return widen(stored);
    }
    if (stored.isLiteral() && stored.literalBase == TypeKind::F64 &&
        isNativeType(slot) && nativeCanRepresentLiteral(slot, stored)) {
        return slot;
    }
    return widen(stored);
}

void Analyzer::invalidateNarrowingAfterCall() {
    // Slice A capture-aware invalidation: a call (or await) may rewrite
    // only bindings a nested function/arrow captured (marked in lookup,
    // scopes.cpp). Const bindings cannot be rewritten and keep their
    // views; a non-captured mutable local cannot be reached by the callee
    // and also keeps its narrowed view. Member narrowings never survive.
    narrowedMembersByKey_.clear();
    std::unordered_set<std::uint32_t> invalidated;
    for (auto it = narrowedBindingsByKey_.begin();
         it != narrowedBindingsByKey_.end();) {
        Binding* binding = findBindingByDeclId(it->first);
        const bool captured =
            (binding != nullptr && binding->captured) ||
            capturedDeclIds_.count(it->first) != 0;
        if (binding == nullptr || (!binding->isConst && captured)) {
            invalidated.insert(it->first);
            it = narrowedBindingsByKey_.erase(it);
        } else {
            ++it;
        }
    }
    // overrideBinding records a narrowing as BOTH a scope shadow and a
    // map entry; erasing the map alone would leave same-scope shadows
    // (the common assignment/guard case) still narrowing reads. Reset
    // the shadows of the bindings actually invalidated above (by decl
    // id, or by their own capture mark for id-less shadows) to their
    // declared types; every other shadow keeps its narrowed view.
    for (auto& scope : scopes_) {
        for (auto& [name, binding] : scope) {
            (void)name;
            if (binding.isConst || binding.declaredType.isUnknown()) {
                continue;
            }
            if (binding.type == binding.declaredType) {
                continue;
            }
            if (binding.captured ||
                (binding.declNodeId != 0 &&
                 invalidated.count(binding.declNodeId) != 0)) {
                binding.type = binding.declaredType;
            }
        }
    }
}

void Analyzer::narrowAssignmentView(Expr& ae, const Type& stored,
                                    const SourceSpan& span) {
    if (ae.kind == NodeKind::Identifier) {
        auto& id = static_cast<Identifier&>(ae);
        Binding b;
        if (!lookup(id.name, b)) return;
        const Type slot =
            b.declaredType.isUnknown() ? b.type : b.declaredType;
        Type t = narrowedViewForStored(stored, slot);
        if (t.isError()) return;
        overrideBinding(id.name, t, span);
        return;
    }
    if (ae.kind == NodeKind::MemberExpr) {
        auto& m = static_cast<MemberExpr&>(ae);
        // A weak field's read is `T | undefined` for every read: assignment
        // does not narrow subsequent reads (the lock may be expired).
        if (isWeakMemberTarget(m)) return;
        // Slice B: resolve the field's declared type at this site (the
        // same slot checkAssignToTarget just validated against) and narrow
        // through it, so `this.v = 10` into a `v: i32 | string` field
        // narrows later reads to i32 instead of the widened f64. Class
        // fields come from the class member tables (generic substitution
        // mirrors userClassMember); object-shape fields from the shape.
        // A receiver whose slot cannot be resolved here (ambient, a
        // method, differing slots across a union receiver) keeps the
        // widened view, exactly as before.
        Type recv = Type::unknown();
        if (m.object && m.object->kind == NodeKind::ThisExpr) {
            recv = thisType();
        } else if (m.object && m.object->kind == NodeKind::Identifier) {
            Binding b;
            if (lookup(static_cast<Identifier&>(*m.object).name, b,
                       /*countAsUse*/ false)) {
                recv = b.declaredType.isUnknown() ? b.type : b.declaredType;
            }
        } else if (m.object) {
            recv = typeOfExpr(*m.object);
            if (recv.isUnknown() || recv.isError()) {
                recv = inferExpr(*m.object);
            }
        }
        std::vector<Type> recvParts;
        if (recv.isUnion() || recv.isNullable()) {
            for (const Type& p : recv.parts) {
                if (!p.isNullish()) recvParts.push_back(p);
            }
        } else if (!recv.isUnknown() && !recv.isError()) {
            recvParts.push_back(recv);
        }
        bool weakMember = false;
        bool slotResolved = !recvParts.empty();
        Type slot;
        for (const Type& part : recvParts) {
            Type partSlot = Type::unknown();
            if (part.kind == TypeKind::Class) {
                const ClassInfo* ci = findClass(part.name);
                const ClassMemberInfo* mem =
                    ci ? findClassMemberChain(*ci, m.property, nullptr)
                       : nullptr;
                if (mem != nullptr && mem->isWeak) weakMember = true;
                if (mem != nullptr && !mem->isMethod) {
                    partSlot = classMemberType(*mem);
                    if (!ci->typeParamNames.empty() && !part.parts.empty()) {
                        partSlot = substituteClassTypeParams(partSlot, *ci,
                                                             part.parts);
                    }
                }
            } else if (part.kind == TypeKind::Object) {
                if (Shape* sh = shapeOf(part)) {
                    if (const Field* f = findField(sh, m.property)) {
                        partSlot = f->type;
                    } else if (sh->hasIndex) {
                        partSlot = sh->indexType;
                    }
                }
            }
            if (partSlot.isUnknown() || partSlot.isError()) {
                slotResolved = false;
                break;
            }
            if (slot.isUnknown()) {
                slot = partSlot;
            } else if (!(slot == partSlot)) {
                slotResolved = false;
                break;
            }
        }
        if (weakMember) return;
        narrowedMembersByKey_[memberKeyFor(ae)] =
            slotResolved ? narrowedViewForStored(stored, slot)
                         : widen(stored);
    }
}

Type Analyzer::compoundResult(AssignOp op, const Type& targetType,
                              const Type& valType, const SourceSpan& span) {
    switch (op) {
        case AssignOp::Add:
            return evalBinary(BinaryOp::Add, targetType, valType, span);
        case AssignOp::Subtract:
            return evalBinary(BinaryOp::Subtract, targetType, valType, span);
        case AssignOp::Multiply:
            return evalBinary(BinaryOp::Multiply, targetType, valType, span);
        case AssignOp::Divide:
            return evalBinary(BinaryOp::Divide, targetType, valType, span);
        case AssignOp::Modulo:
            return evalBinary(BinaryOp::Modulo, targetType, valType, span);
        case AssignOp::Power:
            return evalBinary(BinaryOp::Power, targetType, valType, span);
        case AssignOp::BitAnd:
            return evalBinary(BinaryOp::BitAnd, targetType, valType, span);
        case AssignOp::BitOr:
            return evalBinary(BinaryOp::BitOr, targetType, valType, span);
        case AssignOp::BitXor:
            return evalBinary(BinaryOp::BitXor, targetType, valType, span);
        case AssignOp::ShiftLeft:
            return evalBinary(BinaryOp::ShiftLeft, targetType, valType, span);
        case AssignOp::ShiftRight:
            return evalBinary(BinaryOp::ShiftRight, targetType, valType, span);
        case AssignOp::UnsignedShiftRight:
            return evalBinary(BinaryOp::UnsignedShiftRight, targetType, valType,
                              span);
        case AssignOp::LogicalAnd:
        case AssignOp::LogicalOr:
            return (isPermissive(targetType) || isPermissive(valType))
                       ? ambient()
                       : unify(widen(targetType), widen(valType));
        case AssignOp::Nullish: {
            Type left = stripNullish(targetType);
            return (isPermissive(left) || isPermissive(valType))
                       ? ambient()
                       : unify(widen(left), widen(valType));
        }
        default:
            return valType;
    }
}

Type Analyzer::targetTypeOf(Expr& target) {
    switch (target.kind) {
        case NodeKind::Identifier: {
            auto& id = static_cast<Identifier&>(target);
            Binding b;
            if (!lookup(id.name, b)) {
                reportUndefinedName(id.span, id.name);
                return Type::error();
            }
            if (b.declNodeId != 0) out_.resolvedBindings[id.nodeId] = b.declNodeId;
            setType(id, b.type);
            // Compound assignment reads the current value but writes the
            // declared slot: use the declared type (see
            // checkAssignToTarget).
            return b.declaredType.isUnknown() ? b.type : b.declaredType;
        }
        case NodeKind::MemberExpr: {
            auto& m = static_cast<MemberExpr&>(target);
            Type ot = m.object ? inferExpr(*m.object) : Type::unknown();
            if (const auto* global = nativeGlobalFor(m)) return withType(m, global->type);
            const bool prevTarget = assignTarget_;
            assignTarget_ = true;
            Type r = memberOf(ot, m.property, m.span, m.optional);
            assignTarget_ = prevTarget;
            setType(m, r);
            return r;
        }
        case NodeKind::IndexExpr: {
            auto& ix = static_cast<IndexExpr&>(target);
            Type ot = ix.object ? inferExpr(*ix.object) : Type::unknown();
            if (isNativePointerType(ot) && nativePointerReadOnly(ot)) {
                if (ix.index) inferExpr(*ix.index);
                report(diagcode::kInvalidAssignmentTarget, ix.span, "cannot write through a read-only native pointer");
                setType(ix, Type::error());
                return Type::error();
            }
            Type r = indexOf(ot, ix);
            setType(ix, r);
            return r;
        }
        default:
            return inferExpr(target);
    }
}

void Analyzer::checkAssignToTarget(Expr& target, const Type& valType,
                                   const SourceSpan& span, bool constCheck) {
    switch (target.kind) {
        case NodeKind::Identifier: {
            auto& id = static_cast<Identifier&>(target);
            Binding b;
            if (!lookup(id.name, b)) {
                reportUndefinedName(id.span, id.name);
                return;
            }
            if (b.declNodeId != 0) out_.resolvedBindings[id.nodeId] = b.declNodeId;
            setType(id, b.type);
            if (constCheck && b.isConst) {
                report(diagcode::kConstReassignment, span,
                       "cannot reassign to const '" + id.name + "'");
                return;
            }
            // Assignment is checked against the declared type: the current
            // `b.type` may be a narrowed view (`cur` is `Node` inside
            // `while (cur !== null)`), which would reject `cur = cur.next`.
            const Type& declared =
                b.declaredType.isUnknown() ? b.type : b.declaredType;
            checkAssign(valType, declared, span, false);
            return;
        }
        case NodeKind::MemberExpr: {
            auto& m = static_cast<MemberExpr&>(target);
            Type ot = m.object ? inferExpr(*m.object) : Type::unknown();
            if (const auto* global = nativeGlobalFor(m)) {
                setType(m, global->type);
                if (global->readOnly) {
                    report(diagcode::kConstReassignment, span,
                           "cannot assign to read-only native global '" + m.property + "'");
                } else {
                    checkAssign(valType, global->type, span, false);
                }
                return;
            }
            const bool prevTarget = assignTarget_;
            assignTarget_ = true;
            Type mt = memberOf(ot, m.property, m.span, m.optional);
            assignTarget_ = prevTarget;
            setType(m, mt);
            // v0.2.6 `as const`: a write through a direct reference to an
            // as-const-bound object is the readonly violation the assertion
            // forbids (deep writes are tracked per binding; see the wave
            // report for the documented limit).
            if (m.object && m.object->kind == NodeKind::Identifier) {
                const auto& objId = static_cast<const Identifier&>(*m.object);
                Binding ob;
                if (lookup(objId.name, ob, /*countAsUse*/ false) &&
                    constBindings_.count(ob.declNodeId) != 0) {
                    report(diagcode::kAsConstMutation, span,
                           "cannot assign to property '" + m.property +
                               "' of an as-const value; the value is readonly "
                               "like a const binding");
                    return;
                }
            }
            if (isReadOnlyFamilyProp(ot, m.property)) {
                report(diagcode::kTypeMismatch, span,
                       "property '" + m.property +
                           "' of a typed array is read-only");
                return;
            }
            if (isByteBufferReadOnlyProp(ot, m.property)) {
                report(diagcode::kTypeMismatch, span,
                       "property '" + m.property +
                           "' of a Buffer is read-only");
                return;
            }
            if (mt.isError()) return;
            checkAssign(valType, mt, span, false);
            return;
        }
        case NodeKind::IndexExpr: {
            auto& ix = static_cast<IndexExpr&>(target);
            Type ot = ix.object ? inferExpr(*ix.object) : Type::unknown();
            if (isNativePointerType(ot) && nativePointerReadOnly(ot)) {
                if (ix.index) inferExpr(*ix.index);
                report(diagcode::kInvalidAssignmentTarget, ix.span, "cannot write through a read-only native pointer");
                return;
            }
            if (!isTypedArrayClass(ot) && ot.kind == TypeKind::String) {
                // JavaScript does `s[0] = 'x'` silently (strings are
                // immutable there too, writes are ignored). cp3 rejects it,
                // but not with the generic "cannot assign X to number"
                // mismatch that reading an index into a string would
                // otherwise produce.
                if (ix.index) inferExpr(*ix.index);
                report(diagcode::kInvalidAssignmentTarget, span,
                       "cannot assign to the index of a string; strings are "
                       "immutable (use string methods like replace / substring / "
                       "slice)");
                return;
            }
            if (isTypedArrayClass(ot)) {
                // A typed-array element target is `number`: out-of-range
                // stores are ignored at runtime (JS semantics), and a
                // non-number write is CP3401 (src/language/typed-arrays/sema.cpp
                // owns the read refinement).
                if (ix.index) inferExpr(*ix.index);
                setType(ix, Type::f64());
                checkAssign(valType, Type::f64(), span, false);
                return;
            }
            if (isByteBufferClass(ot)) {
                // A Buffer byte target is `number` (`buf[i] = v` stores the
                // truncated byte; out-of-range stores are ignored at
                // runtime, Node-style).
                if (ix.index) inferExpr(*ix.index);
                setType(ix, Type::f64());
                checkAssign(valType, Type::f64(), span, false);
                return;
            }
            Type mt = indexOf(ot, ix);
            setType(ix, mt);
            if (mt.isError()) return;
            checkAssign(valType, mt, span, false);
            return;
        }
        default:
            inferExpr(target);
            return;
    }
}

}  // namespace cp3
