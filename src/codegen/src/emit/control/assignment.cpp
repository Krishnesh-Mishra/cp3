// =============================================================================
// src/codegen/src/emit/assignment.cpp - codegen assignment lowering
// (STYLE.md §8).
//
// The `AssignmentExpr` forms kept out of emit/expr.cpp:
//
//   * the compound arithmetic writes (`+=`, `-=`, `*=`, `/=`, `%=`, `**=`);
//   * the bitwise/shift writes (`&=`, `|=`, `^=`, `<<=`, `>>=`, `>>>=`), which
//     go through cp3/core/bitwise.hpp like their binary forms;
//   * the short-circuit writes (`&&=`, `||=`, `??=`): the ternaries reproduce
//     both the assigned value and the skipped right-hand evaluation.
//
// `emitBinary`/`emitUpdate` stay in emit/expr.cpp; the `IndexExpr` target keeps
// its family write path (src/language/typed-arrays/codegen_methods.cpp).
// =============================================================================
#include "detail/generator/generator.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "detail/generator/cpp_writer.h"
#include "cp3/host/native_types.hpp"
#include "detail/generator/family.h"
#include "detail/generator/mangle.h"
#include "detail/generator/type_map.h"
#include "detail/int/builtin_tables.h"
#include "detail/parallel/parallel.h"

namespace cp3 {

using namespace detail;

namespace {

// `x += y` and the other arithmetic compounds.
std::string arithAssignText(AssignOp op, const std::string& target,
                            const std::string& value) {
    const char* text = nullptr;
    switch (op) {
        case AssignOp::Add: text = "+="; break;
        case AssignOp::Subtract: text = "-="; break;
        case AssignOp::Multiply: text = "*="; break;
        default: text = "/="; break;
    }
    return "(" + target + " " + text + " " + value + ")";
}

// The cp3/core/bitwise.hpp entry point of a compound write, or nullptr when
// `op` is not a bitwise/shift one.
const char* bitwiseHelper(AssignOp op) {
    switch (op) {
        case AssignOp::BitAnd: return "band";
        case AssignOp::BitOr: return "bor";
        case AssignOp::BitXor: return "bxor";
        case AssignOp::ShiftLeft: return "shl";
        case AssignOp::ShiftRight: return "shr";
        case AssignOp::UnsignedShiftRight: return "ushr";
        default: return nullptr;
    }
}

// `x &&= y` / `x ||= y`: the ternary assigns the right operand only when the
// short circuit demands it.
std::string logicalAssignText(AssignOp op, const std::string& target,
                              const std::string& value) {
    if (op == AssignOp::LogicalAnd) {
        return "(" + target + " = cp3_truthy(" + target + ") ? (" + value +
               ") : (" + target + "))";
    }
    return "(" + target + " = cp3_truthy(" + target + ") ? (" + target +
           ") : (" + value + "))";
}

// `x ??= y`. nullopt when the target shape has no spelling here (a Maybe
// target with a nullish right operand; a non-value target). The `decltype`
// re-spells the target's own C++ type so the assignment stays exact.
std::optional<std::string> nullishAssignText(const CppInfo& T, const Expr& rhs,
                                             const std::string& target,
                                             const std::string& value) {
    const bool nullishRhs = isNullishLiteral(rhs);
    if (T.shape == Shape::Optional) {
        const std::string rhsText = nullishRhs ? "std::nullopt" : value;
        return "(" + target + " = " + target + ".has_value() ? " + target +
               " : decltype(" + target + ")(" + rhsText + "))";
    }
    if (T.shape == Shape::Maybe) {
        // A `Maybe<T>` (the three-way nullish union) keeps its flavour: the
        // right operand builds the new flavour (`Maybe<T>(nullptr)` for
        // `null`).
        return "(" + target + " = " + target + ".hasValue() ? " + target +
               " : decltype(" + target + ")(" + value + "))";
    }
    if (isPrimitiveShape(T.shape) || T.shape == Shape::Union) {
        // The target can never be nullish: the right operand is not evaluated
        // at all (JS).
        return "(" + target + ")";
    }
    // Every other shape is never nullish either (an array, a class handle, an
    // object, a function, a buffer, ...), so the write keeps the target's
    // value and the right operand is not evaluated. The binary `??` operator
    // lowers the same way (emit/expr.cpp's `emitNullish`).
    if (!T.type.isUnknown() && !T.type.isError() && !T.type.isNullable() &&
        !T.type.isNullish()) {
        return "(" + target + ")";
    }
    return std::nullopt;
}

// The C++ compound operator a native integer target keeps (full width,
// integer `%`); nullptr for every other operator.
const char* nativeCompoundOp(AssignOp op) {
    switch (op) {
        case AssignOp::Modulo: return "%";
        case AssignOp::BitAnd: return "&";
        case AssignOp::BitOr: return "|";
        case AssignOp::BitXor: return "^";
        case AssignOp::ShiftLeft: return "<<";
        case AssignOp::ShiftRight: return ">>";
        default: return nullptr;
    }
}

// The checked native-integer helper for a compound write, or nullptr.
const char* checkedCompoundName(AssignOp op) {
    switch (op) {
        case AssignOp::Add: return "add";
        case AssignOp::Subtract: return "sub";
        case AssignOp::Multiply: return "mul";
        case AssignOp::Divide: return "div";
        case AssignOp::Modulo: return "mod";
        default: return nullptr;
    }
}

// The compile-time integer value of a divisor operand, when one is proven:
// an integral literal, or an identifier sema bound to a collected numeric
// const (the same resolution Generator::modCall uses in int_mode.cpp).
std::optional<std::int64_t> knownIntegralDivisor(
    const Expr& e,
    const std::unordered_map<std::uint32_t, std::uint32_t>& resolvedBindings,
    const std::unordered_map<std::uint32_t, double>& numericConstBindings) {
    if (const auto k = integralLiteralValue(e)) return k;
    if (e.kind != NodeKind::Identifier) return std::nullopt;
    const auto binding = resolvedBindings.find(e.nodeId);
    if (binding == resolvedBindings.end()) return std::nullopt;
    const auto value = numericConstBindings.find(binding->second);
    if (value == numericConstBindings.end() || !std::isfinite(value->second) ||
        std::floor(value->second) != value->second ||
        value->second < -9007199254740991.0 ||
        value->second > 9007199254740991.0) {
        return std::nullopt;
    }
    return static_cast<std::int64_t>(value->second);
}

// True when `/=`/`%=` by `e` cannot trap: the proven divisor is non-zero,
// representable in the (native integer) result type, and not -1 for a
// signed result (the INT_MIN / -1 case checked::div/mod trap).
bool knownSafeDivisor(
    const Expr& e, const Type& resultType,
    const std::unordered_map<std::uint32_t, std::uint32_t>& resolvedBindings,
    const std::unordered_map<std::uint32_t, double>& numericConstBindings) {
    const auto divisor =
        knownIntegralDivisor(e, resolvedBindings, numericConstBindings);
    if (!divisor || *divisor == 0) return false;
    const NativeTypeInfo* row = nativeById(resultType.name);
    return row != nullptr &&
           nativeCanRepresentLiteral(resultType,
                                     static_cast<double>(*divisor)) &&
           !(row->isSigned && *divisor == -1);
}

// True for a Record<string, V> / Map<string, V> receiver (mirror of
// emit/expr/expr.cpp; only the exact non-nullish Map qualifies).
bool isStringKeyMapTarget(const Type& t) {
    if (t.kind != TypeKind::Class || t.name != "Map" || t.parts.size() < 2) {
        return false;
    }
    const Type& key = t.parts[0];
    return key.isString() ||
           (key.isLiteral() && key.literalBase == TypeKind::String) ||
           key.kind == TypeKind::TypeParam;
}

}  // namespace

namespace detail {

// The identifier-target half of `emitAssignment`: a shared `Cell<T>`, a
// module global (qualified through `moduleRef`), or a plain local. It lives on
// a friend helper so the dispatch function stays within the function budget.
struct AssignEmitter {
    explicit AssignEmitter(Generator& generator) : g(generator) {}

    Generator& g;

    std::string identifier(const AssignmentExpr& a, const Identifier& id);
    std::string stringSelfAppend(const AssignmentExpr& a, const Identifier& id,
                                 const std::string& target);
    // `String.fromCharCode(...)` append inline (worker-transfer fix 2): the
    // byte(s) are evaluated once before `push_back`, so the temporary SSO
    // string and its append disappear. Empty unless the call is the unbound
    // `String` namespace form with every argument a safe append operand.
    bool recognizeFromCharCode(const Expr* value,
                               std::vector<const Expr*>& args);
    std::string fromCharCodeAppend(const CallExpr& call,
                                   const std::string& target,
                                   const std::string& targetName);
    // `s += CONST.charAt(i)` / `s = s + CONST.charAt(i)` byte fast path
    // (hash-string-int): a compile-time ASCII source makes byte index ==
    // code-point index, so an in-range append is a direct push_back of
    // the literal byte. Empty unless the call is exactly that shape.
    std::string constCharAtAppend(const CallExpr& call,
                                  const std::string& target);
    // Loop-local int64 sites (support/int/int_mode.cpp plan, consulted via
    // `activeLoopInt64_`): the append/accumulate statements of a promoted
    // loop, spelled on the int64 aliases. A spelling failure sets the
    // active plan's `failed` flag so control.cpp discards the int64 loop.
    std::string loopInt64Append(const AssignmentExpr& a, const Identifier& id,
                                const std::string& target);
    std::string loopInt64Accumulate(const AssignmentExpr& a,
                                    const Identifier& id);
    std::optional<std::string> loopInt64Affine(const Expr& e, bool root);
    std::optional<std::int64_t> constAffineValue(const Expr& e);
    std::optional<std::int64_t> plainCounterOffset(const Expr& e);
    bool safeAppendOperand(const Expr& operand);
    bool referencesName(const Expr& operand, const std::string& name);
    // The one proven R2 write, in the int64 register (empty when this
    // assignment is not it).
    std::string int64WriteText(const AssignmentExpr& a);
    // A compound write to a shared cell: the cell's value is read, combined
    // and written back. Every operator has a cell form.
    std::string cell(AssignOp op, const CppInfo& T, const std::string& target,
                     const std::string& value, const Expr& rhs);
    // The arithmetic/bitwise half of a cell write.
    std::string cellValue(AssignOp op, const CppInfo& T,
                          const std::string& target, const std::string& value,
                          const Expr& rhs);
    // A Record<string, V> / Map<string, V> index write (`r[k] = v` and the
    // compounds): `set` with a read-modify-write through `get`. Empty when
    // the target is not a string-keyed Map, so the family path keeps it.
    std::string mapIndexWrite(const AssignmentExpr& a);
    // `a[i] = a[i] + c` (and the `-`/`*` twins): one checked slot instead
    // of a checked read plus a checked write. Empty whenever any gate in
    // the implementation cannot prove the fused form identical, so the
    // family write keeps the site.
    std::string sameIndexWrite(const AssignmentExpr& a);
    // Structural equality of two pure slot subexpressions (see the
    // implementation for the exact rules).
    bool sameSlotExpr(const Expr& a, const Expr& b);
};

// A compound write to a shared cell: the cell's own value is read, combined
// and written back, so the enclosing frame and every closure see the new
// value. Every operator is covered (the arithmetic ones, the modulo, the
// power, the bitwise/shift ones, the short-circuit ones and the nullish one).
std::string AssignEmitter::cell(AssignOp op, const CppInfo& T,
                                const std::string& target,
                                const std::string& value, const Expr& rhs) {
    const std::string current = target + ".get()";
    switch (op) {
        case AssignOp::Assign:
            return "(" + target + ".set(" + value + "), " + current + ")";
        case AssignOp::LogicalAnd:
        case AssignOp::LogicalOr:
            // The short circuit: the right operand is written only when the
            // target is falsy (`&&=`) or truthy (`||=`).
            return "(" + target + ".set(cp3_truthy(" + current + ") ? (" +
                   value + ") : (" + current + ")), " + current + ")";
        case AssignOp::Nullish: {
            const bool nullishRhs = isNullishLiteral(rhs);
            if (T.shape == Shape::Optional) {
                const std::string rhsText = nullishRhs ? "std::nullopt" : value;
                return "(" + target + ".set(" + current + ".has_value() ? " +
                       current + " : " + rhsText + "), " + current + ")";
            }
            if (T.shape == Shape::Maybe) {
                // A `Maybe<T>` keeps its flavour: the right operand builds the
                // new one (`Maybe<T>(nullptr)` for `null`).
                return "(" + target + ".set(" + current + ".hasValue() ? " +
                       current + " : " + value + "), " + current + ")";
            }
            // A target that is never nullish keeps its value; the right
            // operand is not evaluated at all (JS).
            return current;
        }
        default:
            return cellValue(op, T, target, value, rhs);
    }
}

// The arithmetic and bitwise half of a cell write: the cell's value is
// combined with the assigned one and written back.
std::string AssignEmitter::cellValue(AssignOp op, const CppInfo& T,
                                     const std::string& target,
                                     const std::string& value, const Expr& rhs) {
    const std::string current = target + ".get()";
    if (T.shape == Shape::Native && isNativeInteger(T.type)) {
        if (const char* fn = checkedCompoundName(op); fn != nullptr) {
            if ((op == AssignOp::Divide || op == AssignOp::Modulo) &&
                knownSafeDivisor(rhs, T.type, g.sema_.resolvedBindings,
                                 g.numericConstBindings_)) {
                return "(" + target + ".set(" + current +
                       (op == AssignOp::Divide ? " / " : " % ") + value +
                       "), " + current + ")";
            }
            return "(" + target + ".set(::cp3::runtime::checked::" + fn +
                   "<" + T.cpp + ">(" + current + ", " + value + ")), " +
                   current + ")";
        }
    }
    switch (op) {
        case AssignOp::Add:
        case AssignOp::Subtract:
        case AssignOp::Multiply:
        case AssignOp::Divide: {
            const char* text = nullptr;
            switch (op) {
                case AssignOp::Add: text = "+="; break;
                case AssignOp::Subtract: text = "-="; break;
                case AssignOp::Multiply: text = "*="; break;
                default: text = "/="; break;
            }
            return "(" + target + ".set(" + current + " " + text + " " + value +
                   "), " + current + ")";
        }
        case AssignOp::Modulo:
            return "(" + target + ".set(" + g.modCall(current, rhs, value) +
                   "), " + current + ")";
        case AssignOp::Power:
            return "(" + target + ".set(std::pow(" + current + ", " + value +
                   ")), " + current + ")";
        case AssignOp::BitAnd:
        case AssignOp::BitOr:
        case AssignOp::BitXor:
        case AssignOp::ShiftLeft:
        case AssignOp::ShiftRight:
        case AssignOp::UnsignedShiftRight: {
            // The bitwise/shift writes keep the ECMAScript ToInt32 semantics
            // of their binary forms (cp3/core/bitwise.hpp).
            const char* helper = bitwiseHelper(op);
            return "(" + target + ".set(::cp3::runtime::bitwise::" + helper +
                   "(" + current + ", " + value + ")), " + current + ")";
        }
        default:
            return "(" + target + ".set(" + value + "), " + current + ")";
    }
}

// `r[k] = v` and the compounds over a Record<string, V> / Map<string, V>:
// `set` with a read-modify-write through `get`, never through a temporary
// object property. Receiver and key are bound once; the assigned value is
// bound once and returned (JS assignment yields the stored value).
std::string AssignEmitter::mapIndexWrite(const AssignmentExpr& a) {
    if (!a.target || a.target->kind != NodeKind::IndexExpr || !a.value) {
        return std::string();
    }
    const auto& ix = static_cast<const IndexExpr&>(*a.target);
    if (!ix.object || !ix.index) return std::string();
    Type recv = g.effectiveType(*ix.object);
    if (recv.isLiteral()) recv = recv.literalBaseType();
    if (!isStringKeyMapTarget(recv)) return std::string();
    g.needsCollections_ = true;
    const Type valueType = recv.parts[1];
    const std::string recvText = g.expr(*ix.object);
    const std::string keyText = g.expr(*ix.index);
    // The assigned value against V (the map's value type).
    const std::optional<Type> savedExpected = g.expected_;
    g.expected_ = valueType;
    const std::string valueText = g.expr(*a.value);
    g.expected_ = savedExpected;
    if (a.op == AssignOp::Assign) {
        return "([&]{ auto cp3_m = " + recvText + "; auto cp3_k = " + keyText +
               "; auto cp3_v = " + valueText +
               "; cp3_m->set(cp3_k, cp3_v); return cp3_v; }())";
    }
    // Short-circuit compounds must not evaluate the right operand eagerly.
    // The right operand text appears only inside the taken branch, so an
    // effectful right operand runs exactly when JS demands it.
    if (a.op == AssignOp::LogicalAnd || a.op == AssignOp::LogicalOr ||
        a.op == AssignOp::Nullish) {
        const std::string head = "([&]{ auto cp3_m = " + recvText +
                                 "; auto cp3_k = " + keyText +
                                 "; auto cp3_o = cp3_m->get(cp3_k); ";
        if (a.op == AssignOp::LogicalAnd) {
            return head +
                   "if (cp3_o.has_value() && cp3_truthy(*cp3_o)) { auto cp3_r = " +
                   valueText +
                   "; cp3_m->set(cp3_k, cp3_r); return cp3_m->get(cp3_k); } "
                   "return cp3_o; }())";
        }
        if (a.op == AssignOp::LogicalOr) {
            return head +
                   "if (cp3_o.has_value() && cp3_truthy(*cp3_o)) return cp3_o; "
                   "auto cp3_r = " +
                   valueText +
                   "; cp3_m->set(cp3_k, cp3_r); return cp3_m->get(cp3_k); }())";
        }
        // Nullish: the result is V (the stored value), not the optional.
        return head +
               "if (cp3_o.has_value()) return *cp3_o; auto cp3_r = " +
               valueText +
               "; cp3_m->set(cp3_k, cp3_r); return cp3_r; }())";
    }
    // Arithmetic / bitwise / shift / modulo / power: read-modify-write.
    const CppInfo vc = classify(valueType);
    if (vc.shape != Shape::Number && vc.shape != Shape::Native) {
        g.reportTypeError(a, "this compound assignment operator has no C++ lowering");
        return "0.0";
    }
    // Missing-key seed per op family: NaN for double arithmetic, 0 for
    // ToInt32/native (JS `undefined` coerces to NaN, then to 0 for `&` etc.).
    const bool bitwise = bitwiseHelper(a.op) != nullptr;
    const std::string seed = (vc.shape == Shape::Native || bitwise)
                                 ? std::string("0")
                                 : std::string("std::numeric_limits<double>::quiet_NaN()");
    const std::string head =
        "([&]{ auto cp3_m = " + recvText + "; auto cp3_k = " + keyText +
        "; auto cp3_o = cp3_m->get(cp3_k); auto cp3_old = cp3_o.value_or(" +
        seed + "); auto cp3_r = " + valueText + "; ";
    std::string next;
    if (vc.shape == Shape::Native && isNativeInteger(valueType)) {
        if (const char* fn = checkedCompoundName(a.op); fn != nullptr) {
            if ((a.op == AssignOp::Divide || a.op == AssignOp::Modulo) &&
                knownSafeDivisor(*a.value, valueType,
                                 g.sema_.resolvedBindings,
                                 g.numericConstBindings_)) {
                next = "(cp3_old " +
                       std::string(a.op == AssignOp::Divide ? "/" : "%") +
                       " cp3_r)";
            } else {
                next = "::cp3::runtime::checked::" + std::string(fn) + "<" +
                       vc.cpp + ">(cp3_old, cp3_r)";
            }
        } else if (const char* raw = nativeCompoundOp(a.op); raw != nullptr) {
            next = "(cp3_old " + std::string(raw) + " cp3_r)";
        } else {
            g.reportTypeError(a, "this compound assignment operator has no C++ lowering");
            return "0.0";
        }
    } else if (const char* helper = bitwiseHelper(a.op)) {
        next = "::cp3::runtime::bitwise::" + std::string(helper) + "(cp3_old, cp3_r)";
    } else {
        switch (a.op) {
            case AssignOp::Add: next = "(cp3_old + cp3_r)"; break;
            case AssignOp::Subtract: next = "(cp3_old - cp3_r)"; break;
            case AssignOp::Multiply: next = "(cp3_old * cp3_r)"; break;
            case AssignOp::Divide: next = "(cp3_old / cp3_r)"; break;
            case AssignOp::Modulo:
                next = g.modCall("cp3_old", *a.value, "cp3_r");
                break;
            case AssignOp::Power: next = "std::pow(cp3_old, cp3_r)"; break;
            default:
                g.reportTypeError(a, "this compound assignment operator has no C++ lowering");
                return "0.0";
        }
    }
    return head + "auto cp3_new = " + next +
           "; cp3_m->set(cp3_k, cp3_new); return cp3_new; }())";
}

// Structural equality of two pure slot subexpressions: same node kinds
// and leaves throughout, identifiers resolved to the same binding when
// sema recorded one, and no optional member/index anywhere (an optional
// read yields a different value kind than the checked slot the fusion
// binds). Anything else -- calls, assignments, arrows, templates -- is
// not the same slot by this test and keeps the ordinary read/write form.
bool AssignEmitter::sameSlotExpr(const Expr& a, const Expr& b) {
    if (a.kind != b.kind) return false;
    switch (a.kind) {
        case NodeKind::Identifier: {
            const auto& ia = static_cast<const Identifier&>(a);
            const auto& ib = static_cast<const Identifier&>(b);
            if (ia.name != ib.name) return false;
            const auto ba = g.sema_.resolvedBindings.find(a.nodeId);
            const auto bb = g.sema_.resolvedBindings.find(b.nodeId);
            if ((ba == g.sema_.resolvedBindings.end()) !=
                (bb == g.sema_.resolvedBindings.end())) {
                return false;
            }
            return ba == g.sema_.resolvedBindings.end() ||
                   ba->second == bb->second;
        }
        case NodeKind::NumberLiteral:
            return static_cast<const NumberLiteral&>(a).value ==
                   static_cast<const NumberLiteral&>(b).value;
        case NodeKind::StringLiteral:
            return static_cast<const StringLiteral&>(a).value ==
                   static_cast<const StringLiteral&>(b).value;
        case NodeKind::BoolLiteral:
            return static_cast<const BoolLiteral&>(a).value ==
                   static_cast<const BoolLiteral&>(b).value;
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
        case NodeKind::ThisExpr:
            return true;
        case NodeKind::MemberExpr: {
            const auto& ma = static_cast<const MemberExpr&>(a);
            const auto& mb = static_cast<const MemberExpr&>(b);
            return !ma.optional && !mb.optional &&
                   ma.property == mb.property && ma.object && mb.object &&
                   sameSlotExpr(*ma.object, *mb.object);
        }
        case NodeKind::IndexExpr: {
            const auto& ia = static_cast<const IndexExpr&>(a);
            const auto& ib = static_cast<const IndexExpr&>(b);
            return !ia.optional && !ib.optional && ia.object && ib.object &&
                   ia.index && ib.index &&
                   sameSlotExpr(*ia.object, *ib.object) &&
                   sameSlotExpr(*ia.index, *ib.index);
        }
        case NodeKind::UnaryExpr: {
            const auto& ua = static_cast<const UnaryExpr&>(a);
            const auto& ub = static_cast<const UnaryExpr&>(b);
            return ua.op == ub.op && ua.operand && ub.operand &&
                   sameSlotExpr(*ua.operand, *ub.operand);
        }
        case NodeKind::BinaryExpr: {
            const auto& ba = static_cast<const BinaryExpr&>(a);
            const auto& bb = static_cast<const BinaryExpr&>(b);
            return ba.op == bb.op && ba.left && ba.right && bb.left &&
                   bb.right && sameSlotExpr(*ba.left, *bb.left) &&
                   sameSlotExpr(*ba.right, *bb.right);
        }
        case NodeKind::LogicalExpr: {
            const auto& la = static_cast<const LogicalExpr&>(a);
            const auto& lb = static_cast<const LogicalExpr&>(b);
            return la.op == lb.op && la.left && la.right && lb.left &&
                   lb.right && sameSlotExpr(*la.left, *lb.left) &&
                   sameSlotExpr(*la.right, *lb.right);
        }
        case NodeKind::ConditionalExpr: {
            const auto& ca = static_cast<const ConditionalExpr&>(a);
            const auto& cb = static_cast<const ConditionalExpr&>(b);
            return ca.condition && ca.whenTrue && ca.whenFalse &&
                   cb.condition && cb.whenTrue && cb.whenFalse &&
                   sameSlotExpr(*ca.condition, *cb.condition) &&
                   sameSlotExpr(*ca.whenTrue, *cb.whenTrue) &&
                   sameSlotExpr(*ca.whenFalse, *cb.whenFalse);
        }
        default:
            return false;
    }
}

// `a[i] = a[i] + c` (and the `-`/`*` twins, either operand order): one
// checked slot instead of a checked read plus a checked write.
// Fail-closed throughout -- every gate below returns "" for the family
// write:
//   * plain assignment to a non-optional index whose value is a binary
//     +,-,* with one operand structurally the same index (sameSlotExpr);
//   * receiver, index and the other operand are safeAppendOperand-pure
//     (no user calls, no writes: evaluating the other operand while the
//     slot reference is live cannot move or mutate the slot);
//   * no int64/int-mode plan is spelling this site, and the receiver's
//     root binding is in no narrowed/snapshot/rolling/scalar-field plan
//     (those rewrites change the slot or the index spelling);
//   * the receiver is a plain (non-parallel) Array<number> or
//     Array<native-integer> whose binary result is exactly the element
//     type, so the fused operator is the one emitBinary would emit
//     (plain double op, or checked::*<E>).
// The bounds check and panic are arrayAtRef's -- the same check, panic
// and D99 adjustment the read and the write each ran. The Array<E>
// overloads return a const element reference over the owned mutable
// storage (the class_expr.cpp precedent), hence the const_cast to the
// element slot; vector*/std::array* receivers already return E& and the
// cast is the identity there.
std::string AssignEmitter::sameIndexWrite(const AssignmentExpr& a) {
    if (a.op != AssignOp::Assign || !a.target || !a.value ||
        a.target->kind != NodeKind::IndexExpr ||
        a.value->kind != NodeKind::BinaryExpr) {
        return {};
    }
    const auto& ix = static_cast<const IndexExpr&>(*a.target);
    const auto& bin = static_cast<const BinaryExpr&>(*a.value);
    if (ix.optional || !ix.object || !ix.index || !bin.left || !bin.right ||
        (bin.op != BinaryOp::Add && bin.op != BinaryOp::Subtract &&
         bin.op != BinaryOp::Multiply)) {
        return {};
    }
    const bool leftSame = sameSlotExpr(*bin.left, *a.target);
    const bool rightSame = sameSlotExpr(*bin.right, *a.target);
    if (!leftSame && !rightSame) return {};
    const Expr& other = leftSame ? *bin.right : *bin.left;
    const bool bothSame = leftSame && rightSame;
    if (!safeAppendOperand(*ix.object) || !safeAppendOperand(*ix.index) ||
        !safeAppendOperand(other)) {
        return {};
    }
    if (g.intOn() || g.activeLoopInt64_.active) return {};
    const Expr* root = ix.object.get();
    while (root && (root->kind == NodeKind::MemberExpr ||
                    root->kind == NodeKind::IndexExpr)) {
        root = root->kind == NodeKind::MemberExpr
                   ? static_cast<const MemberExpr&>(*root).object.get()
                   : static_cast<const IndexExpr&>(*root).object.get();
    }
    if (root && root->kind == NodeKind::Identifier) {
        const auto& rootId = static_cast<const Identifier&>(*root);
        if (g.isCell(rootId.name)) return {};
        const auto binding = g.sema_.resolvedBindings.find(root->nodeId);
        if (binding != g.sema_.resolvedBindings.end() &&
            (g.narrowU8ArrayDecls_.count(binding->second) != 0 ||
             g.activeArraySnapshots_.count(binding->second) != 0 ||
             g.rollingPlans_.count(binding->second) != 0 ||
             g.scalarArrayFields_.count(binding->second) != 0 ||
             g.interfaceValueArrayTypes_.count(binding->second) != 0)) {
            return {};
        }
    }
    Type recvType = g.effectiveType(*ix.object);
    if (recvType.isLiteral()) recvType = recvType.literalBaseType();
    if (recvType.kind != TypeKind::Array || isParallelRunType(recvType)) {
        return {};
    }
    Type elem = arrayElemOf(recvType);
    if (elem.isLiteral()) elem = elem.literalBaseType();
    CppInfo ec;
    if (!arrayElementInfo(elem, ec) || !ec.representable) return {};
    const bool numberElem =
        elem.kind == TypeKind::F64 && ec.shape == Shape::Number;
    const bool nativeIntElem =
        isNativeInteger(elem) && ec.shape == Shape::Native;
    if (!numberElem && !nativeIntElem) return {};
    Type resultType = g.effectiveType(bin);
    if (resultType.isLiteral()) resultType = resultType.literalBaseType();
    const CppInfo otherInfo = g.info(other);
    if (!otherInfo.representable || otherInfo.shape == Shape::String ||
        otherInfo.shape == Shape::Enum) {
        return {};
    }
    std::optional<std::int64_t> literalToken;
    if (numberElem) {
        if (resultType.kind != TypeKind::F64 ||
            (otherInfo.shape != Shape::Number &&
             otherInfo.shape != Shape::Native &&
             otherInfo.shape != Shape::Bool)) {
            return {};
        }
    } else {
        // emitBinary checks at the usual-arithmetic result type; fused
        // only when that is exactly the element type, so checked::<E>
        // here is the call the operand would have emitted.
        if (!isNativeInteger(resultType) || resultType.name != elem.name) {
            return {};
        }
        if (!bothSame && otherInfo.shape != Shape::Native) {
            // A native binary keeps an integral literal as an integer
            // token (emitBinary); any other number-typed operand keeps
            // the ordinary read/write path.
            if (otherInfo.type.isNative()) return {};
            const auto k = integralLiteralValue(other);
            if (!k) return {};
            literalToken = k;
        }
    }
    g.needsTypedArray_ = true;
    const std::string recvText = g.expr(*ix.object);
    const std::string idxText = g.indexOperandText(*ix.index);
    std::string otherText;
    if (bothSame) {
        otherText = "cp3_slot";
    } else if (literalToken) {
        otherText = std::to_string(*literalToken);
    } else {
        const std::optional<Type> savedExpected = g.expected_;
        g.expected_ = elem;
        otherText = g.expr(other);
        g.expected_ = savedExpected;
    }
    otherText = "(" + otherText + ")";
    std::string opText;
    if (nativeIntElem) {
        const char* fn = checkedCompoundName(
            bin.op == BinaryOp::Add        ? AssignOp::Add
            : bin.op == BinaryOp::Subtract ? AssignOp::Subtract
                                           : AssignOp::Multiply);
        opText = "::cp3::runtime::checked::" + std::string(fn) + "<" +
                 ec.cpp + ">(" +
                 (leftSame ? std::string("cp3_slot, ") + otherText
                           : otherText + ", cp3_slot") +
                 ")";
    } else {
        const char* op = bin.op == BinaryOp::Add    ? "+"
                         : bin.op == BinaryOp::Subtract ? "-"
                                                          : "*";
        opText = leftSame ? "(cp3_slot " + std::string(op) + " " + otherText + ")"
                          : "(" + otherText + " " + std::string(op) +
                                " cp3_slot)";
    }
    return "([&]{ auto& cp3_slot = const_cast<" + ec.cpp +
           "&>(::cp3::runtime::arrayAtRef<" + ec.cpp + ">(" + recvText +
           ", " + idxText + ")); cp3_slot = " + opText +
           "; return cp3_slot; }())";
}

std::string AssignEmitter::int64WriteText(const AssignmentExpr& a) {
    const auto it = g.int64Writes_.find(a.nodeId);
    if (it == g.int64Writes_.end()) return std::string();
    // The one proven R2 write, in the int64 register (the product and
    // remainder are exact because the value stays below 2^53). The cast keeps
    // the expression's C++ type the `double` the original assignment had, so
    // a nested write hands back the same value in the same type as before: the
    // formatter and the numeric operators see a `number`, not an int64.
    const TopInt64Binding& b = *it->second;
    return "(static_cast<double>(" + b.alias + " = " + b.alias +
           " * std::int64_t(" + std::to_string(b.mul) + ") % std::int64_t(" +
           std::to_string(b.mod) + ")))";
}

// String self-appends can reuse the destination buffer if computing the suffix
// cannot write through the binding or call user code. Member/index reads and
// logical operands are admitted exactly as in push_reserve.cpp's
// `isSimpleValue` (reads only, no calls beyond the pure builtins below);
// assignments, updates, general calls, awaits and template literals are not,
// so those keep the temporary-and-assign lowering.
bool AssignEmitter::safeAppendOperand(const Expr& operand) {
    switch (operand.kind) {
        case NodeKind::NumberLiteral:
        case NodeKind::StringLiteral:
        case NodeKind::BoolLiteral:
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
        case NodeKind::ThisExpr:
        case NodeKind::Identifier:
            return true;
        case NodeKind::MemberExpr: {
            const auto& member = static_cast<const MemberExpr&>(operand);
            if (member.optional || !member.object ||
                !safeAppendOperand(*member.object)) {
                return false;
            }
            // A getter/setter read executes user code that may mutate the
            // append target. The temp-and-assign form snapshots the target
            // before evaluating the suffix (a getter's writes are then
            // overwritten by the assignment); the append form would apply
            // to the mutated target instead. Admit only `.length` and
            // proven plain data fields (mirrors the snapshot scan's
            // memberAllowed in control.cpp).
            if (member.property == "length") {
                const Type ot = g.effectiveType(*member.object);
                return ot.kind == TypeKind::Array || ot.kind == TypeKind::String;
            }
            const Type* objectType = g.sema_.typeOf(member.object->nodeId);
            if (objectType == nullptr) return false;
            Type base = *objectType;
            if (base.isLiteral()) base = base.literalBaseType();
            if (base.isUnknown() || base.isError() || base.isNullish() ||
                base.isNullable() || base.isUnion()) {
                return false;
            }
            base = detail::stripNullish(base);
            if (base.isNullable() || base.isUnion()) return false;
            if (const detail::ClassModel* cm = detail::classModelOf(base)) {
                if (detail::findClassAccessor(*cm, member.property, true) ||
                    detail::findClassAccessor(*cm, member.property, false)) {
                    return false;
                }
                const detail::ClassMemberModel* field =
                    detail::findClassMemberChain(*cm, member.property, nullptr);
                return field != nullptr && !field->isMethod &&
                       !field->isStatic && !field->isWeak &&
                       !field->isGetter && !field->accessor;
            }
            if (const detail::ObjectModel* om = detail::objectModelOf(base)) {
                if (om->isInterface) return false;
                if (!detail::ModelRegistry::get().objectUsable(om->label) ||
                    !detail::objectModelUsed(*om)) {
                    return false;
                }
                const detail::ObjectFieldModel* field =
                    detail::findObjectField(*om, member.property);
                return field != nullptr && !field->isMethod &&
                       !field->optional;
            }
            return false;
        }
        case NodeKind::IndexExpr: {
            const auto& index = static_cast<const IndexExpr&>(operand);
            return index.object && index.index &&
                   safeAppendOperand(*index.object) &&
                   safeAppendOperand(*index.index);
        }
        case NodeKind::LogicalExpr: {
            const auto& logical = static_cast<const LogicalExpr&>(operand);
            return logical.left && logical.right &&
                   safeAppendOperand(*logical.left) &&
                   safeAppendOperand(*logical.right);
        }
        case NodeKind::UnaryExpr: {
            const auto& unary = static_cast<const UnaryExpr&>(operand);
            return unary.op != UnaryOp::Delete && unary.operand &&
                   safeAppendOperand(*unary.operand);
        }
        case NodeKind::BinaryExpr: {
            const auto& binary = static_cast<const BinaryExpr&>(operand);
            return binary.left && binary.right && safeAppendOperand(*binary.left) &&
                   safeAppendOperand(*binary.right);
        }
        case NodeKind::ConditionalExpr: {
            const auto& branch = static_cast<const ConditionalExpr&>(operand);
            return branch.condition && branch.whenTrue && branch.whenFalse &&
                   safeAppendOperand(*branch.condition) &&
                   safeAppendOperand(*branch.whenTrue) && safeAppendOperand(*branch.whenFalse);
        }
        case NodeKind::CallExpr: {
            const auto& call = static_cast<const CallExpr&>(operand);
            if (!call.callee || call.optional) return false;
            bool builtin = false;
            if (call.callee->kind == NodeKind::Identifier) {
                const auto& name = static_cast<const Identifier&>(*call.callee).name;
                builtin = name == "parseTo" && !g.hasValueBinding(name) &&
                          !g.functions_.contains(name) &&
                          g.importBindings_.find(name) == g.importBindings_.end();
            } else if (call.callee->kind == NodeKind::MemberExpr) {
                const auto& member = static_cast<const MemberExpr&>(*call.callee);
                if (!member.object || member.optional) return false;
                builtin = ((member.property == "charAt" ||
                            member.property == "slice" ||
                            member.property == "substring") &&
                           g.info(*member.object).shape == Shape::String &&
                           safeAppendOperand(*member.object)) ||
                          (member.property == "fromCharCode" &&
                           isNamespaceObject(member.object.get(), "String") &&
                           !g.hasValueBinding("String"));
            }
            return builtin && std::all_of(call.arguments.begin(), call.arguments.end(),
                [&](const ExprPtr& arg) { return arg && safeAppendOperand(*arg); });
        }
        default:
            return false;
    }
}

// True when `operand` mentions `name` anywhere (the assignment target's
// source name). A suffix that mentions the target is materialized through
// concatViews before the append, so reading the destination -- directly,
// through a ternary branch, a charAt/slice view of it, or a member/index
// rooted at it -- never races the buffer growth.
bool AssignEmitter::referencesName(const Expr& operand, const std::string& name) {
    switch (operand.kind) {
        case NodeKind::Identifier:
            return static_cast<const Identifier&>(operand).name == name;
        case NodeKind::UnaryExpr: {
            const auto& unary = static_cast<const UnaryExpr&>(operand);
            return unary.operand && referencesName(*unary.operand, name);
        }
        case NodeKind::BinaryExpr: {
            const auto& binary = static_cast<const BinaryExpr&>(operand);
            return (binary.left && referencesName(*binary.left, name)) ||
                   (binary.right && referencesName(*binary.right, name));
        }
        case NodeKind::LogicalExpr: {
            const auto& logical = static_cast<const LogicalExpr&>(operand);
            return (logical.left && referencesName(*logical.left, name)) ||
                   (logical.right && referencesName(*logical.right, name));
        }
        case NodeKind::ConditionalExpr: {
            const auto& branch = static_cast<const ConditionalExpr&>(operand);
            return (branch.condition && referencesName(*branch.condition, name)) ||
                   (branch.whenTrue && referencesName(*branch.whenTrue, name)) ||
                   (branch.whenFalse && referencesName(*branch.whenFalse, name));
        }
        case NodeKind::MemberExpr: {
            const auto& member = static_cast<const MemberExpr&>(operand);
            return member.object && referencesName(*member.object, name);
        }
        case NodeKind::IndexExpr: {
            const auto& index = static_cast<const IndexExpr&>(operand);
            return (index.object && referencesName(*index.object, name)) ||
                   (index.index && referencesName(*index.index, name));
        }
        case NodeKind::CallExpr: {
            const auto& call = static_cast<const CallExpr&>(operand);
            if (call.callee && referencesName(*call.callee, name)) return true;
            for (const auto& arg : call.arguments) {
                if (arg && referencesName(*arg, name)) return true;
            }
            return false;
        }
        default:
            return false;
    }
}

// The unbound `String.fromCharCode` call shape both append forms share:
// a non-optional namespace member call whose arguments are all safe append
// operands (the stringSelfAppend precedent) of number/native/bool shape
// (`scalar::byteOf` has double and integral spellings for exactly those).
bool AssignEmitter::recognizeFromCharCode(
    const Expr* value, std::vector<const Expr*>& args) {
    if (!value || value->kind != NodeKind::CallExpr) return false;
    const auto& call = static_cast<const CallExpr&>(*value);
    if (call.optional || !call.callee ||
        call.callee->kind != NodeKind::MemberExpr || call.arguments.empty()) {
        return false;
    }
    const auto& member = static_cast<const MemberExpr&>(*call.callee);
    if (member.optional || member.property != "fromCharCode" ||
        !isNamespaceObject(member.object.get(), "String") ||
        g.hasValueBinding("String")) {
        return false;
    }
    args.clear();
    for (const ExprPtr& arg : call.arguments) {
        if (!arg || arg->kind == NodeKind::SpreadElement ||
            !safeAppendOperand(*arg)) {
            return false;
        }
        const Shape shape = g.info(*arg).shape;
        if (shape != Shape::Number && shape != Shape::Native &&
            shape != Shape::Bool) {
            return false;
        }
        args.push_back(arg.get());
    }
    return !args.empty();
}

// `s += String.fromCharCode(e)` (and the `s = s + ...` twin): one
// `push_back` of the byte `scalar::byteOf` computes from `e`, evaluated as
// the call argument before the push. The lambda keeps the assignment
// expression's value (the target string, as the append form returns).
// Multi-argument lists materialize every byte first, and only when no
// argument reads the target itself.
std::string AssignEmitter::fromCharCodeAppend(const CallExpr& call,
                                              const std::string& target,
                                              const std::string& targetName) {
    std::vector<const Expr*> args;
    if (!recognizeFromCharCode(&call, args)) return std::string();
    if (args.size() > 1) {
        for (const Expr* arg : args) {
            if (referencesName(*arg, targetName)) return std::string();
        }
    }
    g.needsString_ = true;
    const std::optional<Type> savedExpected = g.expected_;
    g.expected_ = Type::f64();
    std::vector<std::string> texts;
    for (const Expr* arg : args) texts.push_back(g.expr(*arg));
    g.expected_ = savedExpected;
    if (texts.size() == 1) {
        // `auto&`, not decltype(auto): decltype(auto) on the target
        // variable deduces its declared type BY VALUE here, copying the
        // whole string on every append.
        return "([&]() -> auto& { " + target +
               ".push_back(static_cast<char>(::cp3::runtime::scalar::byteOf(" +
               texts.front() + "))); return " + target + "; }())";
    }
    std::string lambda = "([&]() -> auto& { ";
    for (std::size_t i = 0; i < texts.size(); ++i) {
        lambda += "const auto cp3_fcc" + std::to_string(i) +
                  " = ::cp3::runtime::scalar::byteOf(" + texts[i] + "); ";
    }
    for (std::size_t i = 0; i < texts.size(); ++i) {
        lambda += target + ".push_back(static_cast<char>(cp3_fcc" +
                  std::to_string(i) + ")); ";
    }
    lambda += "return " + target + "; }())";
    return lambda;
}

// `target += CONST.charAt(i)` byte fast path: CONST is a compile-time
// ASCII string (literal or top-level const from constStringLiterals_),
// so byte index == code-point index and an in-range append pushes the
// literal byte directly -- no code-point scan, no substr temporary. The
// index is evaluated once into cp3_idx before the push; out-of-range
// (and every unrecognized shape) falls back to the generic charAt
// append with identical semantics (negative/NaN indices included).
std::string AssignEmitter::constCharAtAppend(const CallExpr& call,
                                             const std::string& target) {
    if (call.optional || !call.callee ||
        call.callee->kind != NodeKind::MemberExpr ||
        call.arguments.size() != 1 || !call.arguments.front() ||
        call.arguments.front()->kind == NodeKind::SpreadElement) {
        return std::string();
    }
    const auto& method = static_cast<const MemberExpr&>(*call.callee);
    if (method.optional || !method.object || method.property != "charAt") {
        return std::string();
    }
    std::string literal;
    if (method.object->kind == NodeKind::StringLiteral) {
        literal = static_cast<const StringLiteral&>(*method.object).value;
        for (const unsigned char ch : literal) {
            if (ch >= 0x80) return std::string();
        }
    } else if (method.object->kind == NodeKind::Identifier) {
        const auto& srcId = static_cast<const Identifier&>(*method.object);
        const auto b = g.sema_.resolvedBindings.find(srcId.nodeId);
        if (b == g.sema_.resolvedBindings.end()) return std::string();
        const auto it = g.constStringLiterals_.find(b->second);
        if (it == g.constStringLiterals_.end()) return std::string();
        literal = it->second;
    } else {
        return std::string();
    }
    g.needsString_ = true;
    const std::optional<Type> savedExpected = g.expected_;
    g.expected_ = Type::f64();
    const std::string idx = g.expr(*call.arguments.front());
    const std::string src = g.expr(*method.object);
    g.expected_ = savedExpected;
    // `auto&`, not decltype(auto): decltype(auto) on the target variable
    // deduces its declared type BY VALUE here, copying the whole string
    // on every append (see fromCharCodeAppend).
    return "([&]() -> auto& { const auto cp3_idx = (" + idx +
           "); if (cp3_idx >= 0 && cp3_idx < " +
           std::to_string(literal.size()) + ") " + target +
           ".push_back(" + cppStringLiteral(literal) +
           "[static_cast<std::size_t>(cp3_idx)]); else " + target +
           ".append(::cp3::runtime::strings::charAt(" + src +
           ", cp3_idx)); return " + target + "; }())";
}

// A compile-time constant of the affine grammar (literal or numeric const,
// `+`/`-`/`*` over those), or nullopt. `%` is deliberately absent: a
// remainder is a bounded atom in the analysis, never a plain multiplier.
std::optional<std::int64_t> AssignEmitter::constAffineValue(const Expr& e) {
    if (const auto k = integralLiteralValue(e)) return k;
    if (e.kind == NodeKind::Identifier) {
        const auto binding = g.sema_.resolvedBindings.find(e.nodeId);
        if (binding == g.sema_.resolvedBindings.end()) return std::nullopt;
        const auto value = g.numericConstBindings_.find(binding->second);
        if (value == g.numericConstBindings_.end() ||
            !std::isfinite(value->second) ||
            std::floor(value->second) != value->second ||
            value->second < -9007199254740991.0 ||
            value->second > 9007199254740991.0) {
            return std::nullopt;
        }
        return static_cast<std::int64_t>(value->second);
    }
    if (e.kind == NodeKind::UnaryExpr) {
        const auto& unary = static_cast<const UnaryExpr&>(e);
        if (!unary.operand) return std::nullopt;
        const auto inner = constAffineValue(*unary.operand);
        if (!inner) return std::nullopt;
        if (unary.op == UnaryOp::Negate) {
            const __int128 v = -static_cast<__int128>(*inner);
            if (v < -9007199254740991LL || v > 9007199254740991LL) {
                return std::nullopt;
            }
            return static_cast<std::int64_t>(v);
        }
        if (unary.op == UnaryOp::Plus) return inner;
        return std::nullopt;
    }
    if (e.kind == NodeKind::BinaryExpr) {
        const auto& binary = static_cast<const BinaryExpr&>(e);
        if (!binary.left || !binary.right ||
            (binary.op != BinaryOp::Add && binary.op != BinaryOp::Subtract &&
             binary.op != BinaryOp::Multiply)) {
            return std::nullopt;
        }
        const auto left = constAffineValue(*binary.left);
        const auto right = constAffineValue(*binary.right);
        if (!left || !right) return std::nullopt;
        __int128 v = 0;
        if (binary.op == BinaryOp::Add) {
            v = static_cast<__int128>(*left) + *right;
        } else if (binary.op == BinaryOp::Subtract) {
            v = static_cast<__int128>(*left) - *right;
        } else {
            v = static_cast<__int128>(*left) * *right;
        }
        if (v < -9007199254740991LL || v > 9007199254740991LL) {
            return std::nullopt;
        }
        return static_cast<std::int64_t>(v);
    }
    return std::nullopt;
}

// The affine spelling of a promoted-loop argument: int64 literals, aliases
// for the counter/bound/invariants, `+`/`-`/`*`-by-constant and `%`-by-
// constant in the integer domain, and one root conditional (its test keeps
// the ordinary double spelling - the analysis rejected counter/accumulator
// roots there, and every other read still names its double original).
std::optional<std::string> AssignEmitter::loopInt64Affine(const Expr& e,
                                                          bool root) {
    switch (e.kind) {
        case NodeKind::NumberLiteral: {
            if (const auto k = integralLiteralValue(e)) {
                return "std::int64_t(" + std::to_string(*k) + ")";
            }
            return std::nullopt;
        }
        case NodeKind::Identifier: {
            const auto binding = g.sema_.resolvedBindings.find(e.nodeId);
            if (binding != g.sema_.resolvedBindings.end()) {
                const auto alias =
                    g.activeLoopInt64_.aliases.find(binding->second);
                if (alias != g.activeLoopInt64_.aliases.end()) {
                    return alias->second;
                }
            }
            if (const auto k = constAffineValue(e)) {
                return "std::int64_t(" + std::to_string(*k) + ")";
            }
            return std::nullopt;
        }
        case NodeKind::UnaryExpr: {
            const auto& unary = static_cast<const UnaryExpr&>(e);
            if (!unary.operand) return std::nullopt;
            const auto inner = loopInt64Affine(*unary.operand, false);
            if (!inner) return std::nullopt;
            if (unary.op == UnaryOp::Negate) return "(-(" + *inner + "))";
            if (unary.op == UnaryOp::Plus) return inner;
            return std::nullopt;
        }
        case NodeKind::BinaryExpr: {
            const auto& binary = static_cast<const BinaryExpr&>(e);
            if (!binary.left || !binary.right) return std::nullopt;
            if (binary.op == BinaryOp::Add || binary.op == BinaryOp::Subtract) {
                const auto left = loopInt64Affine(*binary.left, false);
                const auto right = loopInt64Affine(*binary.right, false);
                if (!left || !right) return std::nullopt;
                return "(" + *left +
                       (binary.op == BinaryOp::Add ? " + " : " - ") + *right +
                       ")";
            }
            if (binary.op == BinaryOp::Multiply) {
                if (const auto k = constAffineValue(*binary.left)) {
                    const auto right = loopInt64Affine(*binary.right, false);
                    if (!right) return std::nullopt;
                    return "(std::int64_t(" + std::to_string(*k) + ") * " +
                           *right + ")";
                }
                if (const auto k = constAffineValue(*binary.right)) {
                    const auto left = loopInt64Affine(*binary.left, false);
                    if (!left) return std::nullopt;
                    return "(" + *left + " * std::int64_t(" +
                           std::to_string(*k) + "))";
                }
                return std::nullopt;
            }
            if (binary.op == BinaryOp::Modulo) {
                const auto divisor = constAffineValue(*binary.right);
                if (!divisor || *divisor == 0) return std::nullopt;
                const auto left = loopInt64Affine(*binary.left, false);
                if (!left) return std::nullopt;
                return "(" + *left + " % std::int64_t(" +
                       std::to_string(*divisor) + "))";
            }
            return std::nullopt;
        }
        case NodeKind::ConditionalExpr: {
            if (!root) return std::nullopt;
            const auto& cond = static_cast<const ConditionalExpr&>(e);
            if (!cond.condition || !cond.whenTrue || !cond.whenFalse) {
                return std::nullopt;
            }
            const auto whenTrue = loopInt64Affine(*cond.whenTrue, false);
            const auto whenFalse = loopInt64Affine(*cond.whenFalse, false);
            if (!whenTrue || !whenFalse) return std::nullopt;
            return "(" + g.cond(*cond.condition) + " ? " + *whenTrue +
                   " : " + *whenFalse + ")";
        }
        default:
            return std::nullopt;
    }
}

// `counter`, `counter + const`, `const + counter`, `counter - const` with
// integral literals only (the plain snapshot index forms), by binding.
std::optional<std::int64_t> AssignEmitter::plainCounterOffset(const Expr& e) {
    if (e.kind == NodeKind::Identifier) {
        const auto binding = g.sema_.resolvedBindings.find(e.nodeId);
        if (binding != g.sema_.resolvedBindings.end() &&
            binding->second == g.activeLoopInt64_.counterBinding) {
            return std::int64_t(0);
        }
        return std::nullopt;
    }
    if (e.kind != NodeKind::BinaryExpr) return std::nullopt;
    const auto& binary = static_cast<const BinaryExpr&>(e);
    if (!binary.left || !binary.right) return std::nullopt;
    if (binary.op == BinaryOp::Add) {
        if (const auto left = plainCounterOffset(*binary.left)) {
            if (const auto k = integralLiteralValue(*binary.right)) {
                return *left + *k;
            }
        }
        if (const auto right = plainCounterOffset(*binary.right)) {
            if (const auto k = integralLiteralValue(*binary.left)) {
                return *right + *k;
            }
        }
        return std::nullopt;
    }
    if (binary.op == BinaryOp::Subtract) {
        if (const auto left = plainCounterOffset(*binary.left)) {
            if (const auto k = integralLiteralValue(*binary.right)) {
                return *left - *k;
            }
        }
    }
    return std::nullopt;
}

std::string AssignEmitter::loopInt64Append(const AssignmentExpr& a,
                                           const Identifier& id,
                                           const std::string& target) {
    const Expr* callExpr = nullptr;
    if (a.op == AssignOp::Add) {
        callExpr = a.value.get();
    } else if (a.op == AssignOp::Assign && a.value &&
               a.value->kind == NodeKind::BinaryExpr) {
        const auto& add = static_cast<const BinaryExpr&>(*a.value);
        if (add.op == BinaryOp::Add && add.left && add.right) {
            const auto isTarget = [&](const Expr* e) {
                return e->kind == NodeKind::Identifier &&
                       static_cast<const Identifier&>(*e).name == id.name;
            };
            if (isTarget(add.left.get())) callExpr = add.right.get();
            else if (isTarget(add.right.get())) callExpr = add.left.get();
        }
    }
    std::vector<const Expr*> args;
    std::optional<std::string> affine;
    if (callExpr && recognizeFromCharCode(callExpr, args) &&
        args.size() == 1) {
        affine = loopInt64Affine(*args.front(), true);
    }
    if (!affine) {
        g.activeLoopInt64_.failed = true;
        return "(" + target + ")";
    }
    g.needsString_ = true;
    return "([&]() -> auto& { " + target +
           ".push_back(static_cast<char>(::cp3::runtime::scalar::byteOf(" +
           *affine + "))); return " + target + "; }())";
}

std::string AssignEmitter::loopInt64Accumulate(const AssignmentExpr& a,
                                               const Identifier& id) {
    (void)id;
    const Expr* site = nullptr;
    if (a.op == AssignOp::Add) {
        site = a.value.get();
    } else if (a.op == AssignOp::Assign && a.value &&
               a.value->kind == NodeKind::BinaryExpr) {
        const auto& add = static_cast<const BinaryExpr&>(*a.value);
        if (add.op == BinaryOp::Add && add.left && add.right) {
            const auto isAcc = [&](const Expr* e) {
                return e->kind == NodeKind::Identifier &&
                       static_cast<const Identifier&>(*e).name == id.name;
            };
            if (isAcc(add.left.get())) site = add.right.get();
            else if (isAcc(add.right.get())) site = add.left.get();
        }
    }
    const Expr* index = nullptr;
    if (site && site->kind == NodeKind::CallExpr) {
        const auto& call = static_cast<const CallExpr&>(*site);
        if (!call.optional && call.callee &&
            call.callee->kind == NodeKind::MemberExpr &&
            call.arguments.size() == 1 && call.arguments.front()) {
            const auto& member =
                static_cast<const MemberExpr&>(*call.callee);
            if (!member.optional && member.property == "charCodeAt") {
                index = call.arguments.front().get();
            }
        }
    } else if (site && site->kind == NodeKind::IndexExpr) {
        const auto& bracket = static_cast<const IndexExpr&>(*site);
        if (!bracket.optional) index = bracket.index.get();
    }
    const auto& active = g.activeLoopInt64_;
    const auto expected = active.accumulateNodes.find(a.nodeId);
    const std::optional<std::int64_t> offset =
        index ? plainCounterOffset(*index) : std::nullopt;
    if (!offset || expected == active.accumulateNodes.end() ||
        *offset != expected->second || active.snapshotData.empty() ||
        active.accumulatorAlias.empty()) {
        g.activeLoopInt64_.failed = true;
        return "0.0";
    }
    std::string subscript = active.counterAlias;
    if (*offset > 0) {
        subscript += " + " + std::to_string(*offset);
    } else if (*offset < 0) {
        subscript += " - " + std::to_string(-*offset);
    }
    const std::string byte = "static_cast<std::int64_t>(static_cast<unsigned char>(" +
                             active.snapshotData +
                             "[static_cast<std::size_t>(" + subscript + ")]))";
    return "([&]() -> decltype(auto) { return static_cast<double>(" +
           active.accumulatorAlias + " += " + byte + "); }())";
}

std::string AssignEmitter::stringSelfAppend(const AssignmentExpr& a, const Identifier& id,
                                            const std::string& target) {
    if (a.op != AssignOp::Assign) return {};
    // A primitive identifier inside a template needs no user formatter
    // and cannot mutate the destination. Leave calls, getters, captures
    // through objects and self references on the snapshot path.
    const auto safeTemplate = [&](const Expr& suffix) {
        if (suffix.kind != NodeKind::TemplateLiteral) return false;
        const auto& tl = static_cast<const TemplateLiteral&>(suffix);
        for (const auto& part : tl.expressions) {
            if (!part || part->kind != NodeKind::Identifier ||
                static_cast<const Identifier&>(*part).name == id.name) return false;
            const auto type = g.effectiveType(*part);
            if (type.kind != TypeKind::String && type.kind != TypeKind::Boolean &&
                type.kind != TypeKind::F64 && !isNativeInteger(type)) return false;
        }
        return true;
    };
    const Expr* first = a.value.get();
    std::vector<const Expr*> tail;
    while (first && first->kind == NodeKind::BinaryExpr) {
        const auto& add = static_cast<const BinaryExpr&>(*first);
        if (add.op != BinaryOp::Add || !add.left || !add.right ||
            g.info(*add.left).shape != Shape::String ||
            g.info(*add.right).shape != Shape::String ||
            (!safeAppendOperand(*add.right) && !safeTemplate(*add.right))) return {};
        tail.push_back(add.right.get());
        first = add.left.get();
    }
    // Both identifiers are in the same lexical scope, with only binary
    // operators between the assignment and the leftmost operand.
    if (tail.empty() || !first || first->kind != NodeKind::Identifier ||
        static_cast<const Identifier&>(*first).name != id.name) return {};
    if (tail.size() == 1) {
        const Expr* only = tail.front();
        // `s = s + String.fromCharCode(e)`: the inline push_back form (the
        // byte is evaluated before the push, and the safe-operand proof
        // above rules out a mutation of the target in between).
        if (only->kind == NodeKind::CallExpr) {
            if (std::string t = constCharAtAppend(
                    static_cast<const CallExpr&>(*only), target);
                !t.empty()) {
                return t;
            }
            if (std::string t = fromCharCodeAppend(
                    static_cast<const CallExpr&>(*only), target, id.name);
                !t.empty()) {
                return t;
            }
        }
        if (referencesName(*only, id.name)) {
            // The suffix reads the destination itself (`s = s + s`): copy it
            // out first -- concatViews builds a fresh string before append
            // can grow (or move) the destination buffer.
            g.needsString_ = true;
            return "(" + target +
                   ".append(::cp3::runtime::strings::concatViews({" +
                   g.expr(*only) + "})))";
        }
        return "(" + target + ".append(" + g.expr(*only) + "))";
    }
    // Materialize the suffix before modifying the destination. Braced
    // initialization sequences operands and keeps their string temporaries
    // alive through concatViews, including views of the destination itself.
    g.needsString_ = true;
    std::string call = target + ".append(::cp3::runtime::strings::concatViews({";
    for (auto it = tail.rbegin(); it != tail.rend(); ++it) {
        if (it != tail.rbegin()) call += ", ";
        call += g.expr(**it);
    }
    return "(" + call + "})))";
}

std::string AssignEmitter::identifier(const AssignmentExpr& a,
                                      const Identifier& id) {
    const auto binding = g.lookup(id.name);
    const std::string target =
        (binding && binding->global) ? g.moduleRef(id.name) : mapIdent(id.name);
    if (const std::string r2 = int64WriteText(a); !r2.empty()) return r2;
    // The binding's declared type spells the C++ variable; the narrowed
    // type only describes how the slot reads at this site. An optional
    // narrowed to `number` still needs the optional's ternary, not a
    // primitive's keep-the-target no-op.
    const CppInfo T =
        (binding && binding->type.kind != TypeKind::Error)
            ? classify(binding->type)
            : g.info(*a.target);
    // Loop-local int64 promotion sites (plan-proven in int_mode.cpp): the
    // whitelisted append/accumulate statements of a promoted loop spell on
    // the int64 aliases instead of the double originals.
    if (g.activeLoopInt64_.active) {
        if (g.activeLoopInt64_.appendNodes.count(a.nodeId) != 0) {
            return loopInt64Append(a, id, target);
        }
        if (g.activeLoopInt64_.accumulateNodes.count(a.nodeId) != 0) {
            return loopInt64Accumulate(a, id);
        }
    }
    if (binding && !binding->cell && T.shape == Shape::String) {
        // `s += String.fromCharCode(e)`: push the byte directly instead of
        // materializing a one-char temporary string and appending it.
        if (a.op == AssignOp::Add && a.value &&
            a.value->kind == NodeKind::CallExpr) {
            if (std::string t = constCharAtAppend(
                    static_cast<const CallExpr&>(*a.value), target);
                !t.empty()) {
                return t;
            }
            if (std::string t = fromCharCodeAppend(
                    static_cast<const CallExpr&>(*a.value), target, id.name);
                !t.empty()) {
                return t;
            }
        }
        if (std::string append = stringSelfAppend(a, id, target); !append.empty()) return append;
    }
    // The assigned value is emitted against the target's type (an object
    // literal assigned to a fresh field, a lambda stored in a function slot).
    const std::optional<Type> savedExpected = g.expected_;
    if (binding) g.expected_ = binding->type;
    std::string value = g.expr(*a.value);
    g.expected_ = savedExpected;
    if (binding && binding->cell) {
        // A shared cell: `x = v` is `(x.set(v), x.get())`, so the assignment
        // expression still evaluates to the assigned value. Every compound
        // operator has a cell form.
        return cell(a.op, T, target, value, *a.value);
    }
    // A native target takes an in-range integral literal as an integer token.
    if (T.shape == Shape::Native) {
        if (const auto k = integralLiteralValue(*a.value)) value = std::to_string(*k);
    }

    // Native integer arithmetic is checked (overflow/division by zero throw).
    if (T.shape == Shape::Native && isNativeInteger(T.type)) {
        if (const char* fn = checkedCompoundName(a.op); fn != nullptr) {
            if ((a.op == AssignOp::Divide || a.op == AssignOp::Modulo) &&
                knownSafeDivisor(*a.value, T.type, g.sema_.resolvedBindings,
                                 g.numericConstBindings_)) {
                return "(" + target +
                       (a.op == AssignOp::Divide ? " /= " : " %= ") + value +
                       ")";
            }
            // Counted-loop condition proof (support/int/loop_proof): the
            // head test `x < B` (or mirror) proves this unit step cannot
            // overflow, so the plain compound spells the same value.
            if ((a.op == AssignOp::Add || a.op == AssignOp::Subtract) &&
                g.loopProvenNoOverflow_.count(a.nodeId) != 0) {
                return "(" + target +
                       (a.op == AssignOp::Add ? " += " : " -= ") + value + ")";
            }
            return "(" + target + " = ::cp3::runtime::checked::" + fn + "<" +
                   T.cpp + ">(" + target + ", " + value + "))";
        }
    }
    // A native integer keeps the C++ compound operator for the bitwise/shift
    // forms; the helpers below are the ToInt32 `number` path.
    if (T.shape == Shape::Native) {
        if (const char* op = nativeCompoundOp(a.op); op != nullptr) {
            return "(" + target + " " + op + "= " + value + ")";
        }
    }
    if (const char* helper = bitwiseHelper(a.op)) {
        // ECMAScript ToInt32 on both operands, a double result.
        return "(" + target + " = ::cp3::runtime::bitwise::" + helper + "(" +
               target + ", " + value + "))";
    }
    switch (a.op) {
        case AssignOp::Assign:
            if (T.shape == Shape::Optional && isNullishLiteral(*a.value)) {
                return "(" + target + " = std::nullopt)";
            }
            return "(" + target + " = " + value + ")";
        case AssignOp::Add:
        case AssignOp::Subtract:
        case AssignOp::Multiply:
        case AssignOp::Divide:
            return arithAssignText(a.op, target, value);
        case AssignOp::Modulo:
            return "(" + target + " = " + g.modCall(target, *a.value, value) + ")";
        case AssignOp::Power:
            return "(" + target + " = std::pow(" + target + ", " + value + "))";
        case AssignOp::LogicalAnd:
        case AssignOp::LogicalOr:
            if (T.representable) {
                return logicalAssignText(a.op, target, value);
            }
            break;
        case AssignOp::Nullish:
            if (auto text = nullishAssignText(T, *a.value, target, value)) {
                return *text;
            }
            break;
        default:
            break;
    }
    g.reportTypeError(a, "this compound assignment operator has no C++ lowering");
    return "0.0";
}

}  // namespace detail

std::string Generator::emitAssignment(const AssignmentExpr& a) {
    if (a.target->kind == NodeKind::MemberExpr) {
        const auto& member = static_cast<const MemberExpr&>(*a.target);
        // webserver locals / res.statusMessage writes (settings family).
        if (std::string w = emitwebserverLocalsAssign(a, member); !w.empty()) {
            return w;
        }
        // `signal.onabort = fn` (std/network AbortSignal): the writable
        // handler slot lowers to the runtime's setOnAbort registration.
        if (a.op == AssignOp::Assign && a.value && member.object &&
            member.property == "onabort" &&
            effectiveType(*member.object).name == "$network:AbortSignal") {
            needsNetwork_ = true;
            return "(" + expr(*member.object) + ").setOnAbort(" +
                   expr(*a.value) + ")";
        }
        // A class/interface/structural-object field write (spec 15).
        if (std::string w = emitModelAssign(a, member); !w.empty()) {
            return w;
        }
        // A structural object's field write (`h.onEvent = f`, `box.v = 1`).
        if (std::string w = emitMemberAssign(a, member); !w.empty()) {
            return w;
        }
        reportCodegenError(
            a, diagcode::kInvalidAssignmentTarget,
            "invalid assignment target: this target has no C++ write form");
        return "0.0";
    }
    if (a.target->kind != NodeKind::Identifier) {
        // Array/typed-view element writes (`a[1] = 9`, `u8[0] = 5`) lower to
        // the family's checked writes first
        // (src/language/typed-arrays/codegen_methods.cpp).
        if (a.target->kind == NodeKind::IndexExpr) {
            // Record<string, V> / Map<string, V> writes (`r[k] = v` and the
            // compounds) lower to the collections `set`/`get` forms, before
            // the family's checked writes (typed array / array).
            if (std::string w = detail::AssignEmitter(*this).mapIndexWrite(a);
                !w.empty()) {
                return w;
            }
            if (std::string w = emitwebserverLocalsIndexWrite(a); !w.empty()) return w;
            // `a[i] = a[i] + c`: one checked slot (see AssignEmitter).
            if (std::string w = detail::AssignEmitter(*this).sameIndexWrite(a);
                !w.empty()) {
                return w;
            }
            if (std::string w = emitFamilyIndexWrite(a); !w.empty()) return w;
            // A tuple slot (`t[0] = 2`): std::get<i> is the lvalue.
            const auto& ix = static_cast<const IndexExpr&>(*a.target);
            if (a.op == AssignOp::Assign && a.value && ix.object && ix.index) {
                const Type tuple = effectiveType(*ix.object);
                if (isTupleType(tuple)) {
                    const auto index = integralLiteralValue(*ix.index);
                    if (index && *index >= 0 &&
                        static_cast<std::size_t>(*index) < tuple.parts.size()) {
                        const CppInfo ec = classify(tuple.parts[*index]);
                        if (ec.representable) {
                            needsTuple_ = true;
                            const std::optional<Type> savedExpected = expected_;
                            expected_ = tuple.parts[*index];
                            const std::string elementValue = expr(*a.value);
                            expected_ = savedExpected;
                            return "(std::get<" + std::to_string(*index) + ">(" +
                                   expr(*ix.object) + ") = " + elementValue +
                                   ")";
                        }
                    }
                }
            }
        }
        // A destructuring assignment (`[a, b] = expr`, `{ x } = expr`): the
        // parser reads the target as an array/object literal whose elements
        // are the assignment targets. A target form the write does not cover
        // falls through to the report below.
        if (a.target->kind == NodeKind::ArrayLiteral ||
            a.target->kind == NodeKind::ObjectLiteral) {
            std::string text = emitDestructuringAssign(a);
            if (!text.empty()) return text;
        }
        reportCodegenError(
            a, diagcode::kInvalidAssignmentTarget,
            "invalid assignment target: this target has no C++ write form");
        return "0.0";
    }
    return detail::AssignEmitter(*this).identifier(
        a, static_cast<const Identifier&>(*a.target));
}

}  // namespace cp3
