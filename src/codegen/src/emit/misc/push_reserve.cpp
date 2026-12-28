// =============================================================================
// src/codegen/src/emit/push_reserve.cpp - capacity hints for counted push
// loops (STYLE.md section 8).
//
// A loop of the shape
//
//     while (i < bound) { a.push(value); i = i + 1; }
//
// performs the bound-minus-i pushes it has left, one per iteration. Emitting
// one `arrayReservePush(a, bound - i)` before the loop lets the vector allocate
// once instead of growing geometrically. Capacity is not an observable cp3
// value: the hint cannot change sizes, element values, aliasing or lifetimes,
// and `arrayReservePush` ignores a failed reservation. The pattern is matched
// structurally and conservatively: a plain counter compared with `<` or `<=`,
// exactly one push executed per iteration (including one side-effect-free
// conditional push, and the multi-statement branch shape below), and a
// proven counter advance (one unit increment, or a positive-constant step
// on every path). A conditional
// push uses the iteration count as an upper bound unless a native integer
// remainder test proves a tighter bound. Break, continue, nested loops and,
// outside the branch shape below, multiple push sites skip the hint.
// Calls may appear in the push
// argument or an extra assignment: the reserve is computed once before the
// loop and capacity is unobservable, so such a call can only over- or
// under-reserve (the runtime caps the hint). Those positions must still
// contain no direct write to the counter, bound, or array, and the push
// argument no member call on the array. The same call relaxation applies to
// a conditional push's branch condition (an if/else whose both arms push the
// same array still counts exactly one push per iteration), checked with the
// same tracked-write scanner once the pushed array is known. A multi-
// statement if/else (or else-if chain) whose every arm -- and whose implicit
// no-else fallthrough, when present -- provably executes exactly one push to
// the same array and at least one positive-constant counter step per
// iteration (a per-branch step, possibly of different sizes, or one common
// top-level step) is admitted on the same terms: the per-path push count is
// structural (see matchExactOnePushBranchBody), every other statement in a
// branch passes the same extra-statement / tracked-write scanners as a
// top-level statement once the pushed array is known, and the reserve count
// `bound - counter` remains an upper bound because every push path also
// advances the counter by at least one. The bound may
// also be the builtin `parseTo<T>(x)` / `parseTo(x, T)` of an accepted bound
// form (unshadowed; the reserve evaluates the identical bound text once,
// immediately before the loop, and the intrinsic conversion is pure), or
// `<array>.length` for a plain array identifier other than the one
// being pushed: the remaining count is then that length minus the counter,
// evaluated once before the loop, and the array's root is tracked exactly
// like an identifier bound (no write or member call on it in the body). A
// self-growing loop bounded by the pushed array's own length is rejected:
// its trip count is not the pre-loop length. The reserve runs before the
// loop, so its allocation attempt can precede the first push (or an early
// throw in a push argument); `arrayReservePush` caps the hint at 256 MiB,
// allocates nothing at all above the cap, and swallows any failure, so the
// earlier attempt is unobservable apart from possibly wasted allocation.
//
// `for-of` loops (`for (const x of src) { out.push(f(x)); }`) reserve the
// same way, with the source length as the trip count: the body analysis is
// the exact-push analysis above with its counter-step requirement dropped
// (every iteration advances the iterator, so progress needs no proof), and
// the count is that length times the per-iteration push count -- exact when
// every path pushes the same number, otherwise the structural maximum
// pushes on any path (an upper bound; the runtime cap absorbs the
// over-reserve). Admitted sources, all evaluated once by the hint text
// before the loop, are a plain array identifier or member chain (no calls,
// indexes, or optionals anywhere in the chain; the pushed array may not be
// the source root, and the root is tracked exactly like a `.length` bound,
// so the body may not write it or member-call it), a non-spread array
// literal (the element count; its elements are never evaluated by the
// hint), and -- for the string-append shape below -- a plain string
// identifier or member chain (its byte length bounds the code-point trip
// count from above, which suffices for a capped capacity hint). The loop
// variable is tracked in the counter slot of the body scanners, so a body
// write to it (beyond a positive-constant step, which is simply ignored)
// rejects the shape, exactly as a counter write does in a counted loop.
// =============================================================================
#include "detail/generator/generator.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "detail/generator/cpp_writer.h"
#include "detail/generator/type_map.h"
#include "detail/class/class_model.h"
#include "detail/int/builtin_tables.h"
#include "cp3/host/native_types.hpp"

namespace cp3 {

using namespace detail;

namespace {

const Identifier* asIdentifier(const Expr* e) {
    if (!e || e->kind != NodeKind::Identifier) return nullptr;
    return static_cast<const Identifier*>(e);
}

// `i++` or `i = i + 1`, with the same identifier on both sides.
bool isUnitIncrement(const Expr& e, const std::string& counter) {
    if (e.kind == NodeKind::UpdateExpr) {
        const auto& u = static_cast<const UpdateExpr&>(e);
        const Identifier* target = asIdentifier(u.operand.get());
        return u.op == UpdateOp::Increment && target && target->name == counter;
    }
    if (e.kind != NodeKind::AssignmentExpr) return false;
    const auto& a = static_cast<const AssignmentExpr&>(e);
    if (a.op != AssignOp::Assign) return false;
    const Identifier* target = asIdentifier(a.target.get());
    if (!target || target->name != counter) return false;
    if (!a.value || a.value->kind != NodeKind::BinaryExpr) return false;
    const auto& sum = static_cast<const BinaryExpr&>(*a.value);
    if (sum.op != BinaryOp::Add) return false;
    const Identifier* lhs = asIdentifier(sum.left.get());
    if (!lhs || lhs->name != counter || !sum.right) return false;
    if (sum.right->kind != NodeKind::NumberLiteral) return false;
    return static_cast<const NumberLiteral&>(*sum.right).value == 1.0;
}

// One `a.push(value)` expression statement. `array` receives a's identifier.
bool isPushStatement(const Stmt& s, const Identifier*& array) {
    if (s.kind != NodeKind::expressionstatement) return false;
    const auto& es = static_cast<const expressionstatement&>(s);
    if (!es.expression || es.expression->kind != NodeKind::CallExpr) return false;
    const auto& call = static_cast<const CallExpr&>(*es.expression);
    if (!call.callee || call.callee->kind != NodeKind::MemberExpr) return false;
    const auto& member = static_cast<const MemberExpr&>(*call.callee);
    if (member.property != "push" || call.arguments.size() != 1) return false;
    const Identifier* recv = asIdentifier(member.object.get());
    if (!recv || !call.arguments.front()) return false;
    if (call.arguments.front()->kind == NodeKind::SpreadElement) return false;
    array = recv;
    return true;
}

bool isIncrementStatement(const Stmt& s, const std::string& counter) {
    if (s.kind != NodeKind::expressionstatement) return false;
    const auto& es = static_cast<const expressionstatement&>(s);
    return es.expression && isUnitIncrement(*es.expression, counter);
}

// A positive integral numeric literal step (`2`, `2.0`): finite, integral
// and at least one, so a step statement provably advances the counter.
bool isPositiveStepLiteral(const Expr* e) {
    if (!e || e->kind != NodeKind::NumberLiteral) return false;
    const double value = static_cast<const NumberLiteral&>(*e).value;
    return std::isfinite(value) && value > 0.0 && std::trunc(value) == value &&
           value <= 9007199254740991.0;
}

// A counter step of a positive constant, in any of the spellings the unit
// matcher and the for-loop matcher already accept for `1`, generalized to
// any positive integral literal: `i++`, `i = i + k`, `i = k + i`, `i += k`.
// No other counter write is a step: decreasing, zero, fractional, variable
// or compound steps all fail closed here.
bool isPositiveConstIncrement(const Expr& e, const std::string& counter) {
    if (isUnitIncrement(e, counter)) return true;
    if (e.kind != NodeKind::AssignmentExpr) return false;
    const auto& a = static_cast<const AssignmentExpr&>(e);
    const Identifier* target = asIdentifier(a.target.get());
    if (!target || target->name != counter || !a.value) return false;
    if (a.op == AssignOp::Add) {
        return isPositiveStepLiteral(a.value.get());
    }
    if (a.op != AssignOp::Assign || a.value->kind != NodeKind::BinaryExpr) {
        return false;
    }
    const auto& sum = static_cast<const BinaryExpr&>(*a.value);
    if (sum.op != BinaryOp::Add || !sum.left || !sum.right) return false;
    const Identifier* lhs = asIdentifier(sum.left.get());
    const Identifier* rhs = asIdentifier(sum.right.get());
    return (lhs && lhs->name == counter && isPositiveStepLiteral(sum.right.get())) ||
           (rhs && rhs->name == counter && isPositiveStepLiteral(sum.left.get()));
}

// A value expression with no calls, allocations or nested assignment (the
// intrinsic parseTo conversion is the one call admitted below); member/index
// accesses are reads. These are the only extra statements allowed in a counted
// push body: they cannot change the counter, the bound, or the array binding.
// `parseToIsBuiltin` is computed from the Generator (no user function or
// value binding named `parseTo`) by the caller, mirroring the dispatch in
// emit/call/call_args.cpp and the safety check in emit/control/assignment.cpp.
bool isSimpleValue(const Expr& e, bool allowStorageReads = true,
                   bool parseToIsBuiltin = true) {
    switch (e.kind) {
        case NodeKind::NumberLiteral:
        case NodeKind::StringLiteral:
        case NodeKind::BoolLiteral:
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
        case NodeKind::Identifier:
        case NodeKind::ThisExpr:
            return true;
        case NodeKind::MemberExpr: {
            const auto& m = static_cast<const MemberExpr&>(e);
            return allowStorageReads && !m.optional && m.object &&
                   isSimpleValue(*m.object, allowStorageReads, parseToIsBuiltin);
        }
        case NodeKind::IndexExpr: {
            const auto& ix = static_cast<const IndexExpr&>(e);
            return allowStorageReads && ix.object && ix.index &&
                   isSimpleValue(*ix.object, allowStorageReads, parseToIsBuiltin) &&
                   isSimpleValue(*ix.index, allowStorageReads, parseToIsBuiltin);
        }
        case NodeKind::BinaryExpr: {
            const auto& b = static_cast<const BinaryExpr&>(e);
            return b.left && b.right &&
                   isSimpleValue(*b.left, allowStorageReads, parseToIsBuiltin) &&
                   isSimpleValue(*b.right, allowStorageReads, parseToIsBuiltin);
        }
        case NodeKind::LogicalExpr: {
            const auto& l = static_cast<const LogicalExpr&>(e);
            return l.left && l.right &&
                   isSimpleValue(*l.left, allowStorageReads, parseToIsBuiltin) &&
                   isSimpleValue(*l.right, allowStorageReads, parseToIsBuiltin);
        }
        case NodeKind::UnaryExpr: {
            const auto& u = static_cast<const UnaryExpr&>(e);
            return (allowStorageReads || u.op != UnaryOp::Delete) && u.operand &&
                   isSimpleValue(*u.operand, allowStorageReads, parseToIsBuiltin);
        }
        case NodeKind::ConditionalExpr: {
            const auto& c = static_cast<const ConditionalExpr&>(e);
            return c.condition && c.whenTrue && c.whenFalse &&
                   isSimpleValue(*c.condition, allowStorageReads, parseToIsBuiltin) &&
                   isSimpleValue(*c.whenTrue, allowStorageReads, parseToIsBuiltin) &&
                   isSimpleValue(*c.whenFalse, allowStorageReads, parseToIsBuiltin);
        }
        case NodeKind::CallExpr: {
            // `parseTo<T>(value)` / `parseTo(value, T)`: the intrinsic checked
            // scalar conversion, recognized exactly as the call dispatch
            // recognizes it (identifier callee `parseTo`, not optional, no
            // user binding shadowing it). It may throw, but a reserve hint is
            // emitted before the loop and never evaluates this argument, so
            // its evaluation (and any throw) is unchanged.
            const auto& call = static_cast<const CallExpr&>(e);
            const Identifier* callee =
                call.callee ? asIdentifier(call.callee.get()) : nullptr;
            if (!parseToIsBuiltin || !callee || callee->name != "parseTo" ||
                call.optional) {
                return false;
            }
            const bool typeArgForm = call.typeArgs.size() == 1 && call.typeArgs.front() &&
                                     call.arguments.size() == 1;
            const bool keywordForm =
                call.typeArgs.empty() && call.arguments.size() == 2 &&
                call.arguments[1] && call.arguments[1]->kind == NodeKind::Identifier;
            if ((!typeArgForm && !keywordForm) || !call.arguments.front()) return false;
            const Expr& value = *call.arguments.front();
            return value.kind != NodeKind::SpreadElement &&
                   isSimpleValue(value, allowStorageReads, parseToIsBuiltin);
        }
        default:
            return false;
    }
}

// The value argument of a builtin `parseTo<T>(value)` / `parseTo(value, T)`
// call, recognized exactly as `isSimpleValue` and the call dispatch
// recognize it (identifier callee `parseTo`, not optional, no user binding
// shadowing it -- `parseToIsBuiltin` is computed by the caller from the
// Generator), or nullptr for any other expression. Exactly one level is
// unwrapped: the caller re-checks the returned expression against its own
// accepted forms, so a nested `parseTo`, a call, or any other compound
// value still fails closed there.
const Expr* parseToInnerValue(const Expr& e, bool parseToIsBuiltin) {
    if (!parseToIsBuiltin || e.kind != NodeKind::CallExpr) return nullptr;
    const auto& call = static_cast<const CallExpr&>(e);
    const Identifier* callee =
        call.callee ? asIdentifier(call.callee.get()) : nullptr;
    if (!callee || callee->name != "parseTo" || call.optional) return nullptr;
    const bool typeArgForm = call.typeArgs.size() == 1 && call.typeArgs.front() &&
                             call.arguments.size() == 1;
    const bool keywordForm =
        call.typeArgs.empty() && call.arguments.size() == 2 &&
        call.arguments[1] && call.arguments[1]->kind == NodeKind::Identifier;
    if (!typeArgForm && !keywordForm) return nullptr;
    const Expr* value = call.arguments.front().get();
    return value && value->kind != NodeKind::SpreadElement ? value : nullptr;
}

// Constructors accepted for moving a reserve hint ahead of the loop: a
// default or explicit constructor that only writes its own fields from simple
// values. Such construction cannot mutate the induction variable, bound, or
// array being reserved through a call or capture. The shape check is split
// from the argument check so the fallback purity scanner below can reuse it
// with its own (recursive) argument rule: `isSafeNew` additionally requires
// every argument to be a simple value, while `isSafeNewShape` leaves the
// arguments to the caller.
bool isSafeNewShape(const Expr& e, bool parseToIsBuiltin = true) {
    if (e.kind != NodeKind::NewExpr) return false;
    const auto& n = static_cast<const NewExpr&>(e);
    const Identifier* callee = asIdentifier(n.callee.get());
    if (!callee) return false;
    const ClassModel* model = ModelRegistry::get().classByName(callee->name);
    if (!model || !model->decl || !model->baseName.empty()) return false;
    const ConstructorDeclaration* constructor = nullptr;
    for (const ClassMemberModel& member : model->members) {
        if (member.hasInitializer || member.isWeak) return false;
        if (member.ctor) {
            if (constructor) return false;
            constructor = member.ctor;
        }
    }
    if (!constructor || !constructor->body) return true;
    if (constructor->body->kind != NodeKind::BlockStatement) return false;
    const auto& body = static_cast<const BlockStatement&>(*constructor->body);
    for (const StmtPtr& statement : body.body) {
        if (!statement || statement->kind != NodeKind::expressionstatement) return false;
        const auto& expression = static_cast<const expressionstatement&>(*statement);
        if (!expression.expression ||
            expression.expression->kind != NodeKind::AssignmentExpr) return false;
        const auto& assignment = static_cast<const AssignmentExpr&>(*expression.expression);
        if (assignment.op != AssignOp::Assign || !assignment.target ||
            assignment.target->kind != NodeKind::MemberExpr || !assignment.value ||
            !isSimpleValue(*assignment.value, true, parseToIsBuiltin)) return false;
        const auto& target = static_cast<const MemberExpr&>(*assignment.target);
        if (!target.object || target.object->kind != NodeKind::ThisExpr) return false;
        bool field = false;
        for (const ClassMemberModel& member : model->members) {
            if (member.name == target.property && member.field && !member.isWeak) {
                field = true;
                break;
            }
        }
        if (!field) return false;
    }
    return true;
}

// `isSafeNewShape` plus simple-value arguments (the primary push path).
bool isSafeNew(const Expr& e, bool parseToIsBuiltin = true) {
    if (e.kind != NodeKind::NewExpr) return false;
    const auto& n = static_cast<const NewExpr&>(e);
    for (const ExprPtr& argument : n.arguments) {
        if (!argument || !isSimpleValue(*argument, true, parseToIsBuiltin)) return false;
    }
    return isSafeNewShape(e, parseToIsBuiltin);
}

// Root identifier of a member/index chain (`a.b[0].c` -> `a`), or nullptr
// for `this`, a call result, or any other non-identifier root.
const Identifier* targetRoot(const Expr* e) {
    while (e) {
        if (e->kind == NodeKind::Identifier) {
            return static_cast<const Identifier*>(e);
        }
        if (e->kind == NodeKind::MemberExpr) {
            e = static_cast<const MemberExpr&>(*e).object.get();
            continue;
        }
        if (e->kind == NodeKind::IndexExpr) {
            e = static_cast<const IndexExpr&>(*e).object.get();
            continue;
        }
        return nullptr;
    }
    return nullptr;
}

bool isTrackedRoot(const Identifier* root, const std::string& counter,
                   const std::string& array, const std::string& bound) {
    return root && (root->name == counter || root->name == array ||
                    (!bound.empty() && root->name == bound));
}

// Root identifier of a plain identifier/member chain (`a`, `a.b.c`), or
// nullptr for anything else: an optional link, an index read, a call, a
// `this` root, or a literal all fail closed. A for-of source admitted
// through this shape carries no evaluation beyond plain member loads, so
// its `.length` text (built by the caller exactly as the member emitter
// spells that read) is a pure read the hint may evaluate before the loop.
const Identifier* plainMemberChainRoot(const Expr* e) {
    while (e) {
        if (e->kind == NodeKind::Identifier) {
            return static_cast<const Identifier*>(e);
        }
        if (e->kind == NodeKind::MemberExpr) {
            const auto& m = static_cast<const MemberExpr&>(*e);
            if (m.optional || !m.object) return nullptr;
            e = m.object.get();
            continue;
        }
        return nullptr;
    }
    return nullptr;
}

// A non-simple push argument (typically a call, `arr.push(f(i))`) may still
// qualify when it contains no write to the counter, bound, or array and no
// member call on the array: the reserve is computed once before the loop and
// capacity is unobservable, so a call in the argument can only over- or
// under-reserve. Everything unmodelled fails closed: `new` whose constructor
// is outside the isSafeNew shape above (base class, field initializers, weak
// members, or a body beyond `this.field = simpleValue` assignments), arrow
// bodies (which may hold nested loops or captures), `await`, spreads,
// destructuring assignment targets, and member/index calls on receivers that
// are not a plain identifier-rooted chain (`f().m()`, `this.m()`) are all
// rejected. A `new` inside the shape is admitted here, in the fallback only,
// with every argument passing this same scanner recursively: the constructor
// body then writes only its own freshly constructed object's fields from
// simple values, and the arguments provably contain no direct write to the
// counter, bound, or array (calls in them are admitted exactly as in the
// CallExpr case below). The raise to the primary `isSafeNew` path is purely
// about argument simplicity, which the reserve never evaluates.
bool pushValueHasNoTrackedWrite(const Expr& e, const std::string& counter,
                                const std::string& array, const std::string& bound) {
    switch (e.kind) {
        case NodeKind::NumberLiteral:
        case NodeKind::StringLiteral:
        case NodeKind::BoolLiteral:
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
        case NodeKind::RegExpLiteral:
        case NodeKind::Identifier:
        case NodeKind::ThisExpr:
            return true;
        case NodeKind::MemberExpr: {
            const auto& m = static_cast<const MemberExpr&>(e);
            return m.object && pushValueHasNoTrackedWrite(*m.object, counter, array, bound);
        }
        case NodeKind::IndexExpr: {
            const auto& ix = static_cast<const IndexExpr&>(e);
            return ix.object && ix.index &&
                   pushValueHasNoTrackedWrite(*ix.object, counter, array, bound) &&
                   pushValueHasNoTrackedWrite(*ix.index, counter, array, bound);
        }
        case NodeKind::BinaryExpr: {
            const auto& b = static_cast<const BinaryExpr&>(e);
            return b.left && b.right &&
                   pushValueHasNoTrackedWrite(*b.left, counter, array, bound) &&
                   pushValueHasNoTrackedWrite(*b.right, counter, array, bound);
        }
        case NodeKind::LogicalExpr: {
            const auto& l = static_cast<const LogicalExpr&>(e);
            return l.left && l.right &&
                   pushValueHasNoTrackedWrite(*l.left, counter, array, bound) &&
                   pushValueHasNoTrackedWrite(*l.right, counter, array, bound);
        }
        case NodeKind::UnaryExpr: {
            const auto& u = static_cast<const UnaryExpr&>(e);
            if (!u.operand) return false;
            if (u.op == UnaryOp::Delete &&
                isTrackedRoot(targetRoot(u.operand.get()), counter, array, bound)) {
                return false;
            }
            return pushValueHasNoTrackedWrite(*u.operand, counter, array, bound);
        }
        case NodeKind::UpdateExpr: {
            const auto& u = static_cast<const UpdateExpr&>(e);
            if (!u.operand ||
                isTrackedRoot(targetRoot(u.operand.get()), counter, array, bound)) {
                return false;
            }
            return pushValueHasNoTrackedWrite(*u.operand, counter, array, bound);
        }
        case NodeKind::AssignmentExpr: {
            const auto& a = static_cast<const AssignmentExpr&>(e);
            // Destructuring targets (`[i] = ...`, `({i} = ...)`) are spelled
            // as array/object literals whose elements are the writes: a
            // shorthand element (`i`) is a plain identifier with no nested
            // assignment node, and targetRoot is nullptr for the literal, so
            // neither check below would catch a tracked element. Reject
            // pattern/literal targets outright (pattern nodes included).
            if (!a.target || !a.value ||
                a.target->kind == NodeKind::ArrayLiteral ||
                a.target->kind == NodeKind::ObjectLiteral ||
                a.target->kind == NodeKind::ArrayPattern ||
                a.target->kind == NodeKind::ObjectPattern ||
                a.target->kind == NodeKind::AssignmentPattern ||
                a.target->kind == NodeKind::RestElement ||
                isTrackedRoot(targetRoot(a.target.get()), counter, array, bound)) {
                return false;
            }
            return pushValueHasNoTrackedWrite(*a.target, counter, array, bound) &&
                   pushValueHasNoTrackedWrite(*a.value, counter, array, bound);
        }
        case NodeKind::ConditionalExpr: {
            const auto& c = static_cast<const ConditionalExpr&>(e);
            return c.condition && c.whenTrue && c.whenFalse &&
                   pushValueHasNoTrackedWrite(*c.condition, counter, array, bound) &&
                   pushValueHasNoTrackedWrite(*c.whenTrue, counter, array, bound) &&
                   pushValueHasNoTrackedWrite(*c.whenFalse, counter, array, bound);
        }
        case NodeKind::CallExpr: {
            const auto& call = static_cast<const CallExpr&>(e);
            if (!call.callee) return false;
            if (call.callee->kind == NodeKind::MemberExpr ||
                call.callee->kind == NodeKind::IndexExpr) {
                const Expr* receiver =
                    call.callee->kind == NodeKind::MemberExpr
                        ? static_cast<const MemberExpr&>(*call.callee).object.get()
                        : static_cast<const IndexExpr&>(*call.callee).object.get();
                const Identifier* receiverRoot =
                    receiver ? targetRoot(receiver) : nullptr;
                // Fail closed when the receiver is not a plain
                // identifier-rooted chain (`f().m()`, `this.m()`, a literal):
                // its root is unmodelled, so a tracked alias cannot be ruled
                // out. Tracked-array receivers are rejected as before, as is
                // a tracked-bound receiver (`src.pop()` when the bound is
                // `src.length`): it could resize the counted source.
                if (!receiverRoot || receiverRoot->name == array ||
                    (!bound.empty() && receiverRoot->name == bound)) {
                    return false;
                }
            }
            if (!pushValueHasNoTrackedWrite(*call.callee, counter, array, bound)) {
                return false;
            }
            for (const ExprPtr& argument : call.arguments) {
                if (!argument || !pushValueHasNoTrackedWrite(*argument, counter, array, bound)) {
                    return false;
                }
            }
            return true;
        }
        case NodeKind::NewExpr: {
            // `new C(...)` in the fallback path: the constructor must have
            // the isSafeNew shape (identifier callee, model with no base,
            // no field initializers or weak members, and a body of only
            // `this.field = simpleValue` assignments), and every argument
            // must pass this scanner recursively - no direct write to the
            // counter, bound, or array (a spread argument fails the
            // recursive check). Construction writes only the new object's
            // own fields, so with clean arguments it cannot disturb the
            // counted trip count or the reserved array. `isSafeNewShape`
            // uses the default parseTo admission for constructor-body
            // values, matching this scanner's existing admission of calls
            // in arguments; the primary path keeps the exact
            // `parseToIsBuiltin` gate via `isSafeNew`.
            const auto& n = static_cast<const NewExpr&>(e);
            if (!isSafeNewShape(e)) return false;
            for (const ExprPtr& argument : n.arguments) {
                if (!argument ||
                    !pushValueHasNoTrackedWrite(*argument, counter, array, bound)) {
                    return false;
                }
            }
            return true;
        }
        case NodeKind::TemplateLiteral: {
            const auto& t = static_cast<const TemplateLiteral&>(e);
            for (const ExprPtr& expression : t.expressions) {
                if (!expression ||
                    !pushValueHasNoTrackedWrite(*expression, counter, array, bound)) {
                    return false;
                }
            }
            return true;
        }
        case NodeKind::ArrayLiteral: {
            const auto& a = static_cast<const ArrayLiteral&>(e);
            for (const ExprPtr& element : a.elements) {
                if (element && !pushValueHasNoTrackedWrite(*element, counter, array, bound)) {
                    return false;
                }
            }
            return true;
        }
        case NodeKind::ObjectLiteral: {
            const auto& o = static_cast<const ObjectLiteral&>(e);
            for (const auto& property : o.properties) {
                if (!property) return false;
                if (property->computed &&
                    (!property->key ||
                     !pushValueHasNoTrackedWrite(*property->key, counter, array, bound))) {
                    return false;
                }
                if (property->value &&
                    !pushValueHasNoTrackedWrite(*property->value, counter, array, bound)) {
                    return false;
                }
            }
            return true;
        }
        case NodeKind::WeakExpr: {
            const auto& w = static_cast<const WeakExpr&>(e);
            return w.value && pushValueHasNoTrackedWrite(*w.value, counter, array, bound);
        }
        case NodeKind::AsExpr: {
            const auto& a = static_cast<const AsExpr&>(e);
            return a.expression &&
                   pushValueHasNoTrackedWrite(*a.expression, counter, array, bound);
        }
        case NodeKind::NonNullExpr: {
            const auto& n = static_cast<const NonNullExpr&>(e);
            return n.expression &&
                   pushValueHasNoTrackedWrite(*n.expression, counter, array, bound);
        }
        case NodeKind::RangeExpr: {
            const auto& r = static_cast<const RangeExpr&>(e);
            return r.start && r.end &&
                   pushValueHasNoTrackedWrite(*r.start, counter, array, bound) &&
                   pushValueHasNoTrackedWrite(*r.end, counter, array, bound);
        }
        default:
            return false;
    }
}

bool isSafePush(const Stmt& statement, const Identifier*& array,
                const std::string& counter, const std::string& bound,
                bool parseToIsBuiltin = true) {
    if (!isPushStatement(statement, array)) return false;
    const auto& call = static_cast<const CallExpr&>(
        *static_cast<const expressionstatement&>(statement).expression);
    const Expr& value = *call.arguments.front();
    if (isSimpleValue(value, true, parseToIsBuiltin) ||
        isSafeNew(value, parseToIsBuiltin)) {
        return true;
    }
    return array && pushValueHasNoTrackedWrite(value, counter, array->name, bound);
}

bool isSinglePushBranch(const Stmt* statement, const Identifier*& array,
                        const std::string& counter, const std::string& bound,
                        bool parseToIsBuiltin = true) {
    if (!statement) return false;
    if (statement->kind == NodeKind::expressionstatement) {
        return isSafePush(*statement, array, counter, bound, parseToIsBuiltin);
    }
    if (statement->kind == NodeKind::IfStatement) {
        const auto& branch = static_cast<const IfStatement&>(*statement);
        if (!branch.condition ||
            !isSinglePushBranch(branch.thenBranch.get(), array, counter, bound,
                                parseToIsBuiltin) ||
            !array) {
            return false;
        }
        if (branch.elseBranch) {
            const Identifier* alternate = nullptr;
            if (!isSinglePushBranch(branch.elseBranch.get(), alternate, counter,
                                    bound, parseToIsBuiltin) ||
                !alternate || alternate->name != array->name) {
                return false;
            }
        }
        // The condition may carry calls under the same relaxation as the push
        // argument (see the header): the reserve count is computed once
        // before the loop, the condition itself is still evaluated per
        // iteration by the loop, and capacity is unobservable, so a call
        // there can only over- or under-reserve. It is validated only now,
        // with the pushed array known, against the tracked-write scanner:
        // no direct write to the counter, bound, or array, and no member
        // call on the array or the bound source.
        return isSimpleValue(*branch.condition, true, parseToIsBuiltin) ||
               pushValueHasNoTrackedWrite(*branch.condition, counter, array->name,
                                          bound);
    }
    if (statement->kind != NodeKind::BlockStatement) return false;
    const auto& block = static_cast<const BlockStatement&>(*statement);
    return block.body.size() == 1 && block.body.front() &&
           isSinglePushBranch(block.body.front().get(), array, counter, bound,
                              parseToIsBuiltin);
}

std::optional<unsigned __int128> unsignedIntegerLiteral(const Expr* expression) {
    if (!expression || expression->kind != NodeKind::NumberLiteral) return std::nullopt;
    const auto& literal = static_cast<const NumberLiteral&>(*expression);
    bool negative = false;
    unsigned __int128 magnitude = 0;
    if (!parseExactIntegerLiteral(literal.raw, negative, magnitude) || negative) {
        return std::nullopt;
    }
    return magnitude;
}

// Match the remainder expression so the caller can check its native type
// and the exact spelling of its divisor.
const BinaryExpr* multipleTest(const IfStatement& branch, const std::string& counter) {
    if (branch.elseBranch || !branch.condition ||
        branch.condition->kind != NodeKind::BinaryExpr) return nullptr;
    const auto& comparison = static_cast<const BinaryExpr&>(*branch.condition);
    if (comparison.op != BinaryOp::StrictEqual || !comparison.left || !comparison.right ||
        comparison.left->kind != NodeKind::BinaryExpr ||
        comparison.right->kind != NodeKind::NumberLiteral ||
        static_cast<const NumberLiteral&>(*comparison.right).value != 0) {
        return nullptr;
    }
    const auto& remainder = static_cast<const BinaryExpr&>(*comparison.left);
    const auto* input = asIdentifier(remainder.left.get());
    return remainder.op == BinaryOp::Modulo && input && input->name == counter
        ? &remainder : nullptr;
}

// An extra statement may update an unrelated accumulator (`total = total + i`)
// but never the loop counter, the bound, or the array being pushed. The
// assigned value need not be simple: the reserve amount is computed once
// before the loop and capacity is unobservable, so a call in an extra
// statement can only over- or under-reserve. The value must still contain
// no write to a tracked root (a nested `(i = 5)` would escape the direct
// target check above), checked with the push-argument scanner.
bool isAllowedExtraStatement(const Expr& e, const std::string& counter,
                             const std::string& array,
                             const std::string& bound,
                             bool parseToIsBuiltin = true) {
    if (e.kind == NodeKind::AssignmentExpr) {
        const auto& a = static_cast<const AssignmentExpr&>(e);
        const Identifier* target = asIdentifier(a.target.get());
        if (!target) return false;
        if (target->name == counter || target->name == array ||
            (!bound.empty() && target->name == bound)) {
            return false;
        }
        return a.value != nullptr &&
               pushValueHasNoTrackedWrite(*a.value, counter, array, bound);
    }
    if (e.kind == NodeKind::UpdateExpr) {
        const auto& u = static_cast<const UpdateExpr&>(e);
        const Identifier* target = asIdentifier(u.operand.get());
        if (!target) return false;
        return target->name != counter && target->name != array &&
               (bound.empty() || target->name != bound);
    }
    return isSimpleValue(e, true, parseToIsBuiltin);
}

// The counted push body: exactly one top-level push of the array and one unit
// increment of the counter, plus statements that cannot affect either. The
// extra statements are what the original two-statement matcher missed (for
// example array-growth's running `total` update).
bool matchBody(const WhileStatement& ws, const std::string& counter,
               const std::string& bound, const Identifier*& array,
               const BinaryExpr*& sparseTest, bool parseToIsBuiltin) {
    if (!ws.body || ws.body->kind != NodeKind::BlockStatement) return false;
    const auto& block = static_cast<const BlockStatement&>(*ws.body);
    const Identifier* pushed = nullptr;
    unsigned pushSites = 0;
    bool sawIncrement = false;
    std::vector<const Expr*> extras;
    std::vector<std::string> declaredNames;
    for (const auto& stmt : block.body) {
        if (!stmt) return false;
        if (stmt->kind == NodeKind::EmptyStatement) continue;
        if (stmt->kind == NodeKind::IfStatement) {
            const Identifier* receiver = nullptr;
            if (!isSinglePushBranch(stmt.get(), receiver, counter, bound,
                                    parseToIsBuiltin) ||
                !receiver || (pushed && pushed->name != receiver->name)) {
                return false;
            }
            pushed = receiver;
            const auto& branch = static_cast<const IfStatement&>(*stmt);
            if (!sawIncrement) sparseTest = multipleTest(branch, counter);
            ++pushSites;
            continue;
        }
        if (stmt->kind == NodeKind::expressionstatement) {
            const auto& es = static_cast<const expressionstatement&>(*stmt);
            if (!es.expression) return false;
            const Identifier* receiver = nullptr;
            if (isSafePush(*stmt, receiver, counter, bound, parseToIsBuiltin)) {
                if ((pushed && pushed->name != receiver->name) || ++pushSites > 1) {
                    return false;
                }
                pushed = receiver;
                continue;
            }
            if (isIncrementStatement(*stmt, counter)) {
                if (sawIncrement) return false;
                sawIncrement = true;
                continue;
            }
            extras.push_back(es.expression.get());
            continue;
        }
        if (stmt->kind == NodeKind::VariableDeclaration) {
            const auto& declaration = static_cast<const VariableDeclaration&>(*stmt);
            if (declaration.declarations.empty()) return false;
            for (const VariableDeclaratorPtr& item : declaration.declarations) {
                if (!item || !item->id || item->id->kind != NodeKind::Identifier ||
                    !item->init) return false;
                const std::string& name =
                    static_cast<const Identifier&>(*item->id).name;
                if (name == counter || name == bound ||
                    (!isSimpleValue(*item->init, true, parseToIsBuiltin) &&
                     !isSafeNew(*item->init, parseToIsBuiltin))) {
                    return false;
                }
                declaredNames.push_back(name);
            }
            continue;
        }
        return false;
    }
    if (pushSites != 1 || !sawIncrement || !pushed) return false;
    if (pushed->name == counter || pushed->name == bound) return false;
    for (const Expr* extra : extras) {
        if (!extra ||
            !isAllowedExtraStatement(*extra, counter, pushed->name, bound,
                                     parseToIsBuiltin)) {
            return false;
        }
    }
    for (const std::string& name : declaredNames) {
        if (name == pushed->name) return false;
    }
    array = pushed;
    return true;
}

// Fallback to matchBody for the multi-statement branch shape: the loop body
// is an if/else (or else-if chain) whose arms are blocks of several
// statements -- a push to one array, counter step(s), accumulator writes,
// local declarations -- instead of a single push statement plus a common
// top-level increment. The proof obligation is per path, not per statement
// list:
//
//   * pushes are exact: every path through the body executes the same
//     number of pushes, and that number is one. An if/else is exact only
//     when both arms are exact with equal counts; a sequence is exact only
//     when every statement is. A no-else if is exact only when its taken
//     arm pushes nothing, because the implicit fallthrough path executes
//     none of the arm -- so a fallthrough is admitted only when the push
//     sits outside the if (the fallthrough then pushes exactly once, like
//     the taken path), and an else-less arm that pushes is rejected: the
//     paths would disagree. Nested ifs compose the same way, so an
//     else-if chain is admitted only with a final else (or a provably
//     push-free arm).
//   * progress is guaranteed: every path executes at least one
//     positive-constant counter step (its own arm's step, of any positive
//     integral size, or a common top-level step). minIncrements is the
//     per-path minimum over the arms (sum over a sequence, minimum at an
//     if, zero on a fallthrough); the matcher requires it to be at least
//     one. Steps of different sizes in different arms are fine -- the
//     reserve `bound - counter` stays an upper bound on pushes because
//     every iteration advances the counter by at least one, and in any
//     case the hint is capacity-only and capped at runtime.
//
// Everything else is validated exactly as in matchBody, once the pushed
// array is known from the pushes themselves: extra statements go through
// isAllowedExtraStatement, branch conditions through the same
// isSimpleValue / tracked-write-scanner pair isSinglePushBranch uses, and
// declarations through the same simple-value / isSafeNew rule, with a
// declared name colliding with the pushed array rejected. In particular
// no statement may write the counter (beyond a step), the bound, or the
// array, and no other statement kind (loop, break, continue, return,
// throw, ...) may appear anywhere, so no path can skip a push or a step.
// A statement that is not a safe push, a step, an allowed extra, or a
// declaration therefore rejects the whole shape.
struct ExactPushContext {
    const Identifier* pushed = nullptr;
    std::vector<const Expr*> extras;
    std::vector<const Expr*> conditions;
    std::vector<std::string> declaredNames;
};

struct ExactPushStats {
    int pushes = 0;          // exact per path, when exactPushes holds
    int maxPushes = 0;       // structural maximum pushes on any one path
    int minIncrements = 0;   // guaranteed positive steps per path
    bool exactPushes = true; // push count identical on every path
};

bool analyzeExactPushStatement(const Stmt* statement, const std::string& counter,
                               const std::string& bound, bool parseToIsBuiltin,
                               ExactPushContext& context, ExactPushStats& stats) {
    stats = ExactPushStats{};
    if (!statement) return false;
    if (statement->kind == NodeKind::EmptyStatement) return true;
    if (statement->kind == NodeKind::BlockStatement) {
        const auto& block = static_cast<const BlockStatement&>(*statement);
        for (const auto& stmt : block.body) {
            ExactPushStats child;
            if (!analyzeExactPushStatement(stmt.get(), counter, bound,
                                           parseToIsBuiltin, context, child)) {
                return false;
            }
            stats.exactPushes = stats.exactPushes && child.exactPushes;
            if (stats.exactPushes) stats.pushes += child.pushes;
            stats.maxPushes += child.maxPushes;
            stats.minIncrements += child.minIncrements;
        }
        return true;
    }
    if (statement->kind == NodeKind::IfStatement) {
        const auto& branch = static_cast<const IfStatement&>(*statement);
        if (!branch.condition || !branch.thenBranch) return false;
        context.conditions.push_back(branch.condition.get());
        ExactPushStats thenStats;
        if (!analyzeExactPushStatement(branch.thenBranch.get(), counter, bound,
                                       parseToIsBuiltin, context, thenStats)) {
            return false;
        }
        if (!branch.elseBranch) {
            // The fallthrough path executes none of the taken arm: the push
            // count is exact only when the arm pushes nothing, and the
            // fallthrough guarantees no step from here.
            stats.exactPushes = thenStats.exactPushes && thenStats.pushes == 0;
            stats.pushes = 0;
            stats.maxPushes = thenStats.maxPushes;
            stats.minIncrements = 0;
            return true;
        }
        ExactPushStats elseStats;
        if (!analyzeExactPushStatement(branch.elseBranch.get(), counter, bound,
                                       parseToIsBuiltin, context, elseStats)) {
            return false;
        }
        stats.exactPushes = thenStats.exactPushes && elseStats.exactPushes &&
                            thenStats.pushes == elseStats.pushes;
        stats.pushes = thenStats.pushes;
        stats.maxPushes = thenStats.maxPushes > elseStats.maxPushes
                              ? thenStats.maxPushes
                              : elseStats.maxPushes;
        stats.minIncrements =
            thenStats.minIncrements < elseStats.minIncrements
                ? thenStats.minIncrements
                : elseStats.minIncrements;
        return true;
    }
    if (statement->kind == NodeKind::expressionstatement) {
        const auto& es = static_cast<const expressionstatement&>(*statement);
        if (!es.expression) return false;
        const Identifier* receiver = nullptr;
        if (isSafePush(*statement, receiver, counter, bound, parseToIsBuiltin)) {
            if (!receiver || (context.pushed &&
                              context.pushed->name != receiver->name)) {
                return false;
            }
            context.pushed = receiver;
            stats.pushes = 1;
            stats.maxPushes = 1;
            return true;
        }
        if (isPositiveConstIncrement(*es.expression, counter)) {
            stats.minIncrements = 1;
            return true;
        }
        // Deferred: validated against the known pushed array below, by the
        // same scanner a top-level extra statement faces. A non-step write
        // to the counter (or to the bound or the array) is rejected there.
        context.extras.push_back(es.expression.get());
        return true;
    }
    if (statement->kind == NodeKind::VariableDeclaration) {
        const auto& declaration = static_cast<const VariableDeclaration&>(*statement);
        if (declaration.declarations.empty()) return false;
        for (const VariableDeclaratorPtr& item : declaration.declarations) {
            if (!item || !item->id || item->id->kind != NodeKind::Identifier ||
                !item->init) {
                return false;
            }
            const std::string& name =
                static_cast<const Identifier&>(*item->id).name;
            if (name == counter || name == bound ||
                (!isSimpleValue(*item->init, true, parseToIsBuiltin) &&
                 !isSafeNew(*item->init, parseToIsBuiltin))) {
                return false;
            }
            context.declaredNames.push_back(name);
        }
        return true;
    }
    return false;
}

bool matchExactOnePushBranchBody(const WhileStatement& ws,
                                 const std::string& counter,
                                 const std::string& bound, const Identifier*& array,
                                 bool parseToIsBuiltin) {
    if (!ws.body || ws.body->kind != NodeKind::BlockStatement) return false;
    ExactPushContext context;
    ExactPushStats stats;
    if (!analyzeExactPushStatement(ws.body.get(), counter, bound, parseToIsBuiltin,
                                   context, stats)) {
        return false;
    }
    if (!stats.exactPushes || stats.pushes != 1 || stats.minIncrements < 1 ||
        !context.pushed) {
        return false;
    }
    if (context.pushed->name == counter || context.pushed->name == bound) {
        return false;
    }
    for (const Expr* extra : context.extras) {
        if (!extra ||
            !isAllowedExtraStatement(*extra, counter, context.pushed->name, bound,
                                     parseToIsBuiltin)) {
            return false;
        }
    }
    for (const Expr* condition : context.conditions) {
        if (!condition ||
            !(isSimpleValue(*condition, true, parseToIsBuiltin) ||
              pushValueHasNoTrackedWrite(*condition, counter,
                                         context.pushed->name, bound))) {
            return false;
        }
    }
    for (const std::string& name : context.declaredNames) {
        if (name == context.pushed->name) return false;
    }
    array = context.pushed;
    return true;
}

// For-of body analysis: the exact-push analysis with its counter-step
// requirement dropped. Every iteration advances the iterator, so progress
// needs no proof and `minIncrements` is ignored (a positive-constant step
// of the loop variable is accepted by the analysis and simply disregarded).
// The loop variable occupies the counter slot of every scanner, so a body
// write to it -- or to the source root tracked in the bound slot, or to the
// pushed array -- rejects the shape exactly as in a counted loop: writing
// the source in the body is rejected here for the same reason a counted
// loop's bound source is, even though the pre-loop length read would keep
// the hint capacity-only either way. The per-iteration push count is exact
// when every path pushes the same number (`pushes`); otherwise the
// structural maximum on any path (`maxPushes`) bounds the count from
// above, which a capped capacity hint tolerates. The analyzer admits no
// loop, break, continue, return, or throw statement anywhere, so no path
// can push a data-dependent number of times: the count is always a
// constant multiple of the source length. The body need not be a block.
bool matchForOfPushBody(const Stmt* body, const std::string& loopVar,
                        const std::string& bound, const Identifier*& array,
                        int& perIteration, bool parseToIsBuiltin) {
    if (!body) return false;
    ExactPushContext context;
    ExactPushStats stats;
    if (!analyzeExactPushStatement(body, loopVar, bound, parseToIsBuiltin,
                                   context, stats)) {
        return false;
    }
    if (!context.pushed) return false;
    const int pushesPerIteration =
        stats.exactPushes ? stats.pushes : stats.maxPushes;
    if (pushesPerIteration < 1) return false;
    if (context.pushed->name == loopVar || context.pushed->name == bound) {
        return false;
    }
    for (const Expr* extra : context.extras) {
        if (!extra ||
            !isAllowedExtraStatement(*extra, loopVar, context.pushed->name,
                                     bound, parseToIsBuiltin)) {
            return false;
        }
    }
    for (const Expr* condition : context.conditions) {
        if (!condition ||
            !(isSimpleValue(*condition, true, parseToIsBuiltin) ||
              pushValueHasNoTrackedWrite(*condition, loopVar,
                                         context.pushed->name, bound))) {
            return false;
        }
    }
    for (const std::string& name : context.declaredNames) {
        if (name == context.pushed->name) return false;
    }
    array = context.pushed;
    perIteration = pushesPerIteration;
    return true;
}

// Multi-push variant of matchBody: several distinct arrays each pushed
// exactly once per iteration (the parallel-array init shape), one unit
// increment, no branches. Every receiver is pushed the same trip count,
// so one reserve hint per receiver applies. Reserve is capacity-only
// (unobservable), so push arguments may freely read other receivers;
// the counter/bound write exclusions of isSafePush still apply per push.
bool matchMultiPushBody(const WhileStatement& ws, const std::string& counter,
                        const std::string& bound,
                        std::vector<const Identifier*>& arrays,
                        bool parseToIsBuiltin) {
    if (!ws.body || ws.body->kind != NodeKind::BlockStatement) return false;
    const auto& block = static_cast<const BlockStatement&>(*ws.body);
    bool sawIncrement = false;
    std::vector<const Expr*> extras;
    std::vector<std::string> declaredNames;
    for (const auto& stmt : block.body) {
        if (!stmt) return false;
        if (stmt->kind == NodeKind::EmptyStatement) continue;
        if (stmt->kind == NodeKind::expressionstatement) {
            const auto& es = static_cast<const expressionstatement&>(*stmt);
            if (!es.expression) return false;
            const Identifier* receiver = nullptr;
            if (isSafePush(*stmt, receiver, counter, bound,
                           parseToIsBuiltin)) {
                for (const Identifier* seen : arrays) {
                    if (seen->name == receiver->name) return false;
                }
                arrays.push_back(receiver);
                continue;
            }
            if (isIncrementStatement(*stmt, counter)) {
                if (sawIncrement) return false;
                sawIncrement = true;
                continue;
            }
            extras.push_back(es.expression.get());
            continue;
        }
        if (stmt->kind == NodeKind::VariableDeclaration) {
            const auto& declaration =
                static_cast<const VariableDeclaration&>(*stmt);
            if (declaration.declarations.empty()) return false;
            for (const VariableDeclaratorPtr& item : declaration.declarations) {
                if (!item || !item->id || item->id->kind != NodeKind::Identifier ||
                    !item->init) {
                    return false;
                }
                const std::string& name =
                    static_cast<const Identifier&>(*item->id).name;
                if (name == counter || name == bound ||
                    (!isSimpleValue(*item->init, true, parseToIsBuiltin) &&
                     !isSafeNew(*item->init, parseToIsBuiltin))) {
                    return false;
                }
                declaredNames.push_back(name);
            }
            continue;
        }
        return false;
    }
    if (arrays.size() < 2 || !sawIncrement) return false;
    for (const Identifier* pushed : arrays) {
        if (pushed->name == counter || pushed->name == bound) return false;
    }
    for (const Expr* extra : extras) {
        if (!extra) return false;
        for (const Identifier* pushed : arrays) {
            if (!isAllowedExtraStatement(*extra, counter, pushed->name, bound,
                                         parseToIsBuiltin)) {
                return false;
            }
        }
    }
    for (const std::string& name : declaredNames) {
        for (const Identifier* pushed : arrays) {
            if (name == pushed->name) return false;
        }
    }
    return true;
}

}  // namespace

namespace detail {

struct CountedPush {
    std::string receiver;
    std::string count;
    bool collection = false;
    bool stringAppend = false;
    // Multi-push shape: one reserve hint per receiver, all with `count`.
    std::vector<std::string> receivers;
};

struct PushReserveEmitter {
    explicit PushReserveEmitter(Generator& generator) : g(generator) {}

    Generator& g;

    bool run(const WhileStatement& ws, CountedPush& found);
    bool condition(const WhileStatement& ws, const std::string& counter,
                   std::string& count, std::string& bound);
    bool matchCollectionFill(const WhileStatement& ws, const BinaryExpr& condition,
                             const Identifier& counter, CountedPush& found,
                             bool parseToIsBuiltin);
    // String-append reserve (worker-transfer fix 3): exactly one
    // `s += String.fromCharCode(...)` (or its `s = s + ...` twin) per
    // iteration to a plain string identifier, tracked by the same
    // no-write-to-counter/bound/target scanners as the push body.
    bool isStringAppendStatement(const Stmt& s, const Identifier*& target,
                                 const std::string& counter,
                                 const std::string& bound);
    bool matchStringBody(const Stmt& body, const std::string& counter,
                         const std::string& bound, const Identifier*& target,
                         bool allowIncrement, bool parseToIsBuiltin);
    bool runFor(const ForStatement& f, CountedPush& found, bool parseToIsBuiltin);
    // For-of reserve: the source length (array identifier/member chain,
    // array literal, or string for the append shape) times the body's
    // constant per-iteration push/append count, evaluated once before the
    // loop. See the header comment and matchForOfPushBody.
    bool runForOf(const ForOfStatement& f, CountedPush& found);
    bool parseToBuiltin();
    void emitForReserveHint(const ForStatement& f, std::string& out, int indent);
    void emitForOfReserveHint(const ForOfStatement& f, std::string& out,
                              int indent);
};

bool PushReserveEmitter::parseToBuiltin() {
    return !g.hasValueBinding("parseTo") &&
           g.functions_.find("parseTo") == g.functions_.end() &&
           g.importBindings_.find("parseTo") == g.importBindings_.end();
}

// The condition `counter < bound` (or `<=`) with an identifier or numeric
// literal bound, a plain `<array>.length` bound, or the builtin `parseTo`
// of one of those forms; other conditions have no
// simple remaining count. For a `.length` bound the array root is reported
// as `bound`, so the body scanners reject every write or member call on it
// and `matchBody` rejects the pushed array itself (the self-growing loop,
// whose trip count is not the pre-loop length). The length text is the same
// `g.expr` spelling the condition emitter uses, evaluated once here for the
// hint and again per iteration by the loop; it is a pure size read.
bool PushReserveEmitter::condition(const WhileStatement& ws,
                                   const std::string& counter,
                                   std::string& count, std::string& bound) {
    if (!ws.condition || ws.condition->kind != NodeKind::BinaryExpr) return false;
    const auto& b = static_cast<const BinaryExpr&>(*ws.condition);
    if (b.op != BinaryOp::LessThan && b.op != BinaryOp::LessThanEqual) {
        return false;
    }
    const Identifier* lhs = asIdentifier(b.left.get());
    if (!lhs || lhs->name != counter || !b.right) return false;
    // One level of builtin `parseTo` around an accepted bound form:
    // `counter < parseTo<T>(x)` reserves the identical bound text the loop
    // condition evaluates (`g.expr(*b.right)` below keeps the wrapper), and
    // the tracked bound root is x's, exactly as without the wrapper. Only
    // the unshadowed intrinsic is unwrapped, and only onto a form checked
    // below (identifier, `<array>.length`, numeric literal), so the reserve
    // evaluates nothing before the loop that the condition's first
    // evaluation would not evaluate at the same point: the intrinsic
    // conversion is pure, and its argument is a plain read.
    const Expr* boundExpr = b.right.get();
    if (const Expr* inner = parseToInnerValue(*boundExpr, parseToBuiltin())) {
        boundExpr = inner;
    }
    bound.clear();
    if (boundExpr->kind == NodeKind::Identifier) {
        bound = static_cast<const Identifier&>(*boundExpr).name;
    } else if (boundExpr->kind == NodeKind::MemberExpr) {
        const auto& length = static_cast<const MemberExpr&>(*boundExpr);
        const Identifier* source =
            !length.optional && length.property == "length" && length.object
                ? asIdentifier(length.object.get())
                : nullptr;
        if (!source || source->name == counter) return false;
        const auto sourceBinding = g.lookup(source->name);
        if (!sourceBinding || sourceBinding->cell ||
            classify(sourceBinding->type).shape != Shape::Array) {
            return false;
        }
        bound = source->name;
    } else if (boundExpr->kind != NodeKind::NumberLiteral) {
        return false;
    }
    const std::string boundText = g.expr(*b.right);
    if (boundText.empty()) return false;
    const std::string current = g.expr(*b.left);
    // Reserve is a capped hint in double. Widen the operands before
    // subtracting so an inactive native loop cannot overflow here.
    count = "(static_cast<double>(" + boundText + ") - static_cast<double>(" + current + ")" +
            (b.op == BinaryOp::LessThanEqual ? " + 1.0" : "") + ")";
    return true;
}

bool PushReserveEmitter::matchCollectionFill(const WhileStatement& ws,
                                             const BinaryExpr& condition,
                                             const Identifier& counter,
                                             CountedPush& found,
                                             bool parseToIsBuiltin) {
    const auto counterBinding = g.lookup(counter.name);
    if (!counterBinding || counterBinding->cell || !isNativeInteger(counterBinding->type) ||
        !ws.body || ws.body->kind != NodeKind::BlockStatement) return false;
    const auto* counterType = nativeById(counterBinding->type.name);
    if (!counterType || counterType->bits > 64) return false;

    // Dynamic bounds often belong to tiny collections in hot loops. Require
    // a known large bound and let the runtime check the remaining count.
    constexpr unsigned minCount = 128;
    const Expr& bound = *condition.right;
    if (bound.kind == NodeKind::NumberLiteral) {
        const auto literal = unsignedIntegerLiteral(&bound);
        if (!literal || *literal < minCount || *literal > (1ULL << 53)) return false;
    } else {
        const auto binding = g.sema_.resolvedBindings.find(bound.nodeId);
        if (binding == g.sema_.resolvedBindings.end() ||
            g.effectiveType(bound) != counterBinding->type) return false;
        const auto constant = g.numericConstBindings_.find(binding->second);
        if (constant == g.numericConstBindings_.end() || !(constant->second >= minCount)) {
            return false;
        }
    }

    const auto& block = static_cast<const BlockStatement&>(*ws.body);
    const CallExpr* insert = nullptr;
    bool stepped = false;
    for (const auto& statement : block.body) {
        if (!statement || statement->kind == NodeKind::EmptyStatement) continue;
        if (stepped || statement->kind != NodeKind::expressionstatement) return false;
        const auto& expression = static_cast<const expressionstatement&>(*statement);
        if (!expression.expression) return false;
        if (insert) {
            if (!isIncrementStatement(*statement, counter.name)) return false;
            stepped = true;
        } else {
            if (expression.expression->kind != NodeKind::CallExpr) return false;
            insert = &static_cast<const CallExpr&>(*expression.expression);
        }
    }
    if (!stepped || !insert || insert->optional || !insert->callee ||
        insert->callee->kind != NodeKind::MemberExpr || insert->arguments.empty()) return false;
    const auto& method = static_cast<const MemberExpr&>(*insert->callee);
    const auto* receiver = asIdentifier(method.object.get());
    const auto* key = asIdentifier(insert->arguments.front().get());
    if (method.optional || !receiver || !key || key->name != counter.name) return false;
    const auto binding = g.lookup(receiver->name);
    if (!binding || binding->cell) return false;
    const Type& type = binding->type;
    if (classify(type).shape != Shape::Collections || type.parts.empty() ||
        type.parts.front() != counterBinding->type) return false;
    const bool map = type.name == "Map" && method.property == "set" &&
        insert->arguments.size() == 2 && insert->arguments[1] &&
        isSimpleValue(*insert->arguments[1], false, parseToIsBuiltin);
    const bool set = type.name == "Set" && method.property == "add" &&
        insert->arguments.size() == 1;
    if (!map && !set) return false;

    found.receiver = g.expr(*receiver);
    found.count = "(static_cast<__int128>(" + g.expr(bound) +
        ") - static_cast<__int128>(" + g.expr(counter) + ")" +
        (condition.op == BinaryOp::LessThanEqual ? " + 1)" : ")");
    found.collection = true;
    return true;
}

bool PushReserveEmitter::isStringAppendStatement(const Stmt& s,
                                                 const Identifier*& target,
                                                 const std::string& counter,
                                                 const std::string& bound) {
    target = nullptr;
    if (s.kind != NodeKind::expressionstatement) return false;
    const auto& es = static_cast<const expressionstatement&>(s);
    if (!es.expression || es.expression->kind != NodeKind::AssignmentExpr) {
        return false;
    }
    const auto& a = static_cast<const AssignmentExpr&>(*es.expression);
    const Expr* callExpr = nullptr;
    const Identifier* id = asIdentifier(a.target.get());
    if (!id) return false;
    if (a.op == AssignOp::Add) {
        callExpr = a.value.get();
    } else if (a.op == AssignOp::Assign && a.value &&
               a.value->kind == NodeKind::BinaryExpr) {
        const auto& add = static_cast<const BinaryExpr&>(*a.value);
        if (add.op != BinaryOp::Add || !add.left || !add.right) return false;
        const auto isId = [&](const Expr* e) {
            const Identifier* other = asIdentifier(e);
            return other && other->name == id->name;
        };
        if (isId(add.left.get())) callExpr = add.right.get();
        else if (isId(add.right.get())) callExpr = add.left.get();
        else return false;
    } else {
        return false;
    }
    if (!callExpr || callExpr->kind != NodeKind::CallExpr) return false;
    const auto& call = static_cast<const CallExpr&>(*callExpr);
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
    for (const ExprPtr& arg : call.arguments) {
        if (!arg || arg->kind == NodeKind::SpreadElement ||
            !pushValueHasNoTrackedWrite(*arg, counter, id->name, bound)) {
            return false;
        }
    }
    target = id;
    return true;
}

bool PushReserveEmitter::matchStringBody(const Stmt& body,
                                         const std::string& counter,
                                         const std::string& bound,
                                         const Identifier*& target,
                                         bool allowIncrement,
                                         bool parseToIsBuiltin) {
    target = nullptr;
    if (body.kind != NodeKind::BlockStatement) return false;
    const auto& block = static_cast<const BlockStatement&>(body);
    const Identifier* appended = nullptr;
    unsigned appendSites = 0;
    bool sawIncrement = false;
    std::vector<const Expr*> extras;
    std::vector<std::string> declaredNames;
    for (const auto& stmt : block.body) {
        if (!stmt) return false;
        if (stmt->kind == NodeKind::EmptyStatement) continue;
        if (stmt->kind == NodeKind::expressionstatement) {
            const Identifier* receiver = nullptr;
            if (isStringAppendStatement(*stmt, receiver, counter, bound)) {
                if ((appended && appended->name != receiver->name) ||
                    ++appendSites > 1) {
                    return false;
                }
                appended = receiver;
                continue;
            }
            if (allowIncrement && isIncrementStatement(*stmt, counter)) {
                if (sawIncrement) return false;
                sawIncrement = true;
                continue;
            }
            const auto& es = static_cast<const expressionstatement&>(*stmt);
            if (!es.expression) return false;
            extras.push_back(es.expression.get());
            continue;
        }
        if (stmt->kind == NodeKind::VariableDeclaration) {
            const auto& declaration =
                static_cast<const VariableDeclaration&>(*stmt);
            if (declaration.declarations.empty()) return false;
            for (const VariableDeclaratorPtr& item : declaration.declarations) {
                if (!item || !item->id || item->id->kind != NodeKind::Identifier ||
                    !item->init) {
                    return false;
                }
                const std::string& name =
                    static_cast<const Identifier&>(*item->id).name;
                if (name == counter || name == bound ||
                    (!isSimpleValue(*item->init, true, parseToIsBuiltin) &&
                     !isSafeNew(*item->init, parseToIsBuiltin))) {
                    return false;
                }
                declaredNames.push_back(name);
            }
            continue;
        }
        return false;
    }
    if (appendSites != 1 || !appended ||
        (allowIncrement && !sawIncrement)) {
        return false;
    }
    if (appended->name == counter || appended->name == bound) return false;
    for (const Expr* extra : extras) {
        if (!extra ||
            !isAllowedExtraStatement(*extra, counter, appended->name, bound,
                                     parseToIsBuiltin)) {
            return false;
        }
    }
    for (const std::string& name : declaredNames) {
        if (name == appended->name) return false;
    }
    target = appended;
    return true;
}

namespace {

std::optional<std::int64_t> countedLiteralInt(const Expr* e) {
    if (!e) return std::nullopt;
    double value = 0.0;
    if (e->kind == NodeKind::NumberLiteral) {
        value = static_cast<const NumberLiteral&>(*e).value;
    } else if (e->kind == NodeKind::UnaryExpr) {
        const auto& unary = static_cast<const UnaryExpr&>(*e);
        if (unary.op != UnaryOp::Negate || !unary.operand ||
            unary.operand->kind != NodeKind::NumberLiteral) {
            return std::nullopt;
        }
        value = -static_cast<const NumberLiteral&>(*unary.operand).value;
    } else {
        return std::nullopt;
    }
    if (!std::isfinite(value) || std::trunc(value) != value ||
        value < -9007199254740991.0 || value > 9007199254740991.0) {
        return std::nullopt;
    }
    return static_cast<std::int64_t>(value);
}

bool isUnitUpdate(const Expr& e, const std::string& counter) {
    if (isUnitIncrement(e, counter)) return true;
    if (e.kind != NodeKind::AssignmentExpr) return false;
    const auto& a = static_cast<const AssignmentExpr&>(e);
    const Identifier* target = asIdentifier(a.target.get());
    return a.op == AssignOp::Add && target && target->name == counter &&
           a.value && a.value->kind == NodeKind::NumberLiteral &&
           static_cast<const NumberLiteral&>(*a.value).value == 1.0;
}

}  // namespace

bool PushReserveEmitter::runFor(const ForStatement& f, CountedPush& found,
                                bool parseToIsBuiltin) {
    if (!f.condition || f.condition->kind != NodeKind::BinaryExpr || !f.body ||
        !f.update || !f.init ||
        f.init->kind != NodeKind::VariableDeclaration) {
        return false;
    }
    const auto& vd = static_cast<const VariableDeclaration&>(*f.init);
    if (vd.declarations.size() != 1) return false;
    const auto& decl = vd.declarations.front();
    if (!decl || !decl->id || decl->id->kind != NodeKind::Identifier) {
        return false;
    }
    const std::string counter =
        static_cast<const Identifier&>(*decl->id).name;
    const auto start = countedLiteralInt(decl->init.get());
    if (!start) return false;
    const auto& b = static_cast<const BinaryExpr&>(*f.condition);
    if (b.op != BinaryOp::LessThan && b.op != BinaryOp::LessThanEqual) {
        return false;
    }
    const Identifier* lhs = asIdentifier(b.left.get());
    if (!lhs || lhs->name != counter || !b.right) return false;
    if (!isUnitUpdate(*f.update, counter)) return false;

    // Map-style loop: for (let i = 0; i < (src.length as i32); ++i).
    // Read only the plain array length for the hint. Keep the checked cast
    // in the condition and leave all user code in its original position.
    const Expr* limit = b.right.get();
    if (limit->kind == NodeKind::AsExpr) {
        const Type type = g.effectiveType(*limit);
        const auto* native = isNativeInteger(type) ? nativeById(type.name) : nullptr;
        // A narrow length cast can fail well below the runtime reservation cap.
        if (!native || native->bits < 32) return false;
        limit = static_cast<const AsExpr&>(*limit).expression.get();
    }
    if (limit && limit->kind == NodeKind::MemberExpr) {
        if (*start != 0 || b.op != BinaryOp::LessThan) return false;
        const auto indexType = g.effectiveType(*lhs);
        if (isNativeInteger(indexType)) {
            const auto* native = nativeById(indexType.name);
            if (!native || native->bits < 32) return false;
        }
        const auto& member = static_cast<const MemberExpr&>(*limit);
        const auto* source = asIdentifier(member.object.get());
        if (member.optional || member.property != "length" || !source ||
            source->name == counter) return false;
        const auto src = g.lookup(source->name);
        if (!src || src->cell || classify(src->type).shape != Shape::Array) return false;

        // Only an unconditional push, optionally preceded by simple locals.
        // Filtered loops and early exits must not reserve the entire input.
        const Stmt* push = f.body.get();
        if (push->kind == NodeKind::BlockStatement) {
            const auto& body = static_cast<const BlockStatement&>(*push).body;
            if (body.empty()) return false;
            for (std::size_t i = 0; i + 1 < body.size(); ++i) {
                if (!body[i] || body[i]->kind != NodeKind::VariableDeclaration) return false;
            }
            push = body.back().get();
        }
        if (!push || push->kind != NodeKind::expressionstatement) return false;
        const Identifier* target = nullptr;
        int pushes = 0;
        if (!matchForOfPushBody(f.body.get(), counter, source->name, target,
                                pushes, parseToIsBuiltin) || pushes != 1) return false;
        const auto dst = g.lookup(target->name);
        if (!dst || dst->cell || classify(dst->type).shape != Shape::Array) return false;
        found.receiver = g.expr(*target);
        found.count = g.expr(*limit);
        g.needsTypedArray_ = true;
        return true;
    }
    std::string bound;
    if (b.right->kind == NodeKind::Identifier) {
        bound = static_cast<const Identifier&>(*b.right).name;
        if (bound == counter) return false;
        const auto boundBinding = g.lookup(bound);
        if (!boundBinding || boundBinding->cell) return false;
    } else if (b.right->kind != NodeKind::NumberLiteral) {
        return false;
    }
    const Identifier* target = nullptr;
    if (!matchStringBody(*f.body, counter, bound, target, false,
                         parseToIsBuiltin) ||
        !target) {
        return false;
    }
    const auto recv = g.lookup(target->name);
    if (!recv || recv->cell || classify(recv->type).shape != Shape::String) {
        return false;
    }
    const std::string boundText = g.expr(*b.right);
    if (boundText.empty()) return false;
    found.receiver = g.expr(*target);
    found.count = "(static_cast<double>(" + boundText +
                  ") - static_cast<double>(" + std::to_string(*start) + ")" +
                  (b.op == BinaryOp::LessThanEqual ? " + 1.0" : "") + ")";
    found.stringAppend = true;
    return true;
}

bool PushReserveEmitter::runForOf(const ForOfStatement& f, CountedPush& found) {
    if (f.isAwait || !f.right || !f.body) return false;
    // Only a plain single-identifier binding (`for (const x of src)`): the
    // loop variable name is the tracked counter-slot root for the body
    // scanners. A destructuring pattern or an assignment target has no
    // single name to track and fails closed.
    if (!f.left || f.left->kind != NodeKind::VariableDeclaration) return false;
    const auto& vd = static_cast<const VariableDeclaration&>(*f.left);
    if (vd.declarations.size() != 1) return false;
    const auto& decl = vd.declarations.front();
    if (!decl || !decl->id || decl->id->kind != NodeKind::Identifier ||
        decl->init) {
        return false;
    }
    const std::string loopVar =
        static_cast<const Identifier&>(*decl->id).name;
    if (loopVar.empty()) return false;
    const bool parseToIsBuiltin = parseToBuiltin();

    // The tracked source root (bound slot; empty for a literal source, which
    // has no name a body could write) and the length text the hint evaluates
    // once, before the loop. For an identifier/member chain the length
    // spelling replicates the member emitter exactly: `(recv)->size()` for
    // an array handle (emitFamilyMember, non-nullable storage only -- a
    // nullable or union source type is not kind Array/String and fails the
    // checks below) and `(recv).size()` for a string (the `.length` read).
    // Anything with a call, index, optional link, `this` root, or literal
    // head in the chain has no plain root and is rejected, so the length
    // text is a pure member-load read evaluated at loop entry.
    std::string bound;
    std::string lengthText;
    bool stringSource = false;
    const Expr& source = *f.right;
    if (source.kind == NodeKind::ArrayLiteral) {
        // The trip count is the element count; the hint text is that
        // constant and never evaluates an element (calls and throws in the
        // literal keep their per-iteration positions in the loop itself).
        // A spread makes the count data-dependent and a hole has no
        // admitted iteration semantics here, so both fail closed.
        const auto& literal = static_cast<const ArrayLiteral&>(source);
        if (literal.elements.empty() ||
            g.effectiveType(source).kind != TypeKind::Array) {
            return false;
        }
        for (const ExprPtr& element : literal.elements) {
            if (!element || element->kind == NodeKind::SpreadElement) {
                return false;
            }
        }
        lengthText = std::to_string(literal.elements.size());
    } else {
        const Identifier* root = plainMemberChainRoot(&source);
        if (!root || root->name == loopVar) return false;
        const auto rootBinding = g.lookup(root->name);
        if (!rootBinding || rootBinding->cell) return false;
        const Type sourceType = g.effectiveType(source);
        const CppInfo sourceInfo = classify(sourceType);
        const std::string recvText = g.expr(source);
        if (recvText.empty()) return false;
        if (sourceType.kind == TypeKind::Array && sourceInfo.representable &&
            sourceInfo.shape == Shape::Array) {
            // A plain identifier source is held to the counted-loop lane's
            // binding check (known, non-cell, Array-shaped storage); a
            // member chain's root check above plus the Array effective type
            // (which excludes a nullable/union field read) is its analogue.
            if (source.kind == NodeKind::Identifier &&
                classify(rootBinding->type).shape != Shape::Array) {
                return false;
            }
            lengthText = "(" + recvText + ")->size()";
        } else if (sourceType.kind == TypeKind::String &&
                   sourceInfo.shape == Shape::String) {
            if (source.kind == NodeKind::Identifier &&
                classify(rootBinding->type).shape != Shape::String) {
                return false;
            }
            // `.length` is the UTF-8 byte count while the loop walks code
            // points, so the byte length bounds the trip count from above:
            // enough for a capped capacity hint (over-reserve only).
            lengthText = "(" + recvText + ").size()";
            stringSource = true;
        } else {
            return false;
        }
        bound = root->name;
    }

    if (stringSource) {
        // Trivially same-shaped as the counted for string-append lane: the
        // block body appends via String.fromCharCode exactly once at top
        // level (matchStringBody with allowIncrement=false), tracked
        // against the loop variable and the source root. Branchy or
        // multi-append string bodies fail closed here.
        const Identifier* target = nullptr;
        if (!matchStringBody(*f.body, loopVar, bound, target, false,
                             parseToIsBuiltin) ||
            !target) {
            return false;
        }
        const auto recv = g.lookup(target->name);
        if (!recv || recv->cell || classify(recv->type).shape != Shape::String) {
            return false;
        }
        found.receiver = g.expr(*target);
        found.count = "(static_cast<double>(" + lengthText + "))";
        found.stringAppend = true;
        return true;
    }

    const Identifier* array = nullptr;
    int perIteration = 0;
    if (!matchForOfPushBody(f.body.get(), loopVar, bound, array, perIteration,
                            parseToIsBuiltin) ||
        !array) {
        return false;
    }
    const auto recv = g.lookup(array->name);
    if (!recv || recv->cell || classify(recv->type).shape != Shape::Array) {
        return false;
    }
    found.receiver = g.expr(*array);
    found.count = "(static_cast<double>(" + lengthText + ")" +
                  (perIteration > 1 ? " * " + std::to_string(perIteration)
                                    : "") +
                  ")";
    g.needsTypedArray_ = true;
    return true;
}

bool PushReserveEmitter::run(const WhileStatement& ws, CountedPush& found) {
    if (!ws.condition || ws.condition->kind != NodeKind::BinaryExpr) return false;
    const auto& b = static_cast<const BinaryExpr&>(*ws.condition);
    if (b.op != BinaryOp::LessThan && b.op != BinaryOp::LessThanEqual) {
        return false;
    }
    const Identifier* counter = asIdentifier(b.left.get());
    if (!counter) return false;
    std::string count;
    std::string bound;
    if (!condition(ws, counter->name, count, bound)) return false;
    // The intrinsic `parseTo` (emit/call/call_args.cpp dispatch): admitted as
    // a simple value only when no user function or value binding shadows it.
    const bool parseToIsBuiltin =
        !g.hasValueBinding("parseTo") &&
        g.functions_.find("parseTo") == g.functions_.end() &&
        g.importBindings_.find("parseTo") == g.importBindings_.end();
    const Identifier* array = nullptr;
    const BinaryExpr* sparseTest = nullptr;
    bool matched =
        matchBody(ws, counter->name, bound, array, sparseTest, parseToIsBuiltin);
    if (!matched) {
        // Multi-statement if/else branches (one push and a positive step
        // per arm): reserves the same `bound - counter` count, with no
        // sparse remainder test. Reset both outputs, which a failed
        // matchBody may have partially set, before trying the wider shape.
        array = nullptr;
        sparseTest = nullptr;
        matched = matchExactOnePushBranchBody(ws, counter->name, bound, array,
                                              parseToIsBuiltin);
    }
    if (!matched || !array) {
        // Multi-push init shape: several arrays pushed once per
        // iteration; reserve the trip count on every receiver.
        std::vector<const Identifier*> multiArrays;
        if (matchMultiPushBody(ws, counter->name, bound, multiArrays,
                               parseToIsBuiltin)) {
            bool ok = g.lookup(counter->name).has_value();
            for (const Identifier* pushed : multiArrays) {
                const auto recv = g.lookup(pushed->name);
                if (!ok || !recv || recv->cell ||
                    classify(recv->type).shape != Shape::Array) {
                    ok = false;
                    break;
                }
                found.receivers.push_back(g.expr(*pushed));
            }
            if (ok) {
                found.count = count;
                return true;
            }
            found.receivers.clear();
        }
        // Worker-transfer fix 3: a counted string-append loop reserves its
        // remaining appends once, exactly like a counted push loop.
        const Identifier* stringTarget = nullptr;
        if (ws.body &&
            matchStringBody(*ws.body, counter->name, bound, stringTarget,
                            true, parseToIsBuiltin) &&
            stringTarget) {
            const auto recv = g.lookup(stringTarget->name);
            if (recv && !recv->cell &&
                classify(recv->type).shape == Shape::String &&
                g.lookup(counter->name)) {
                found.receiver = g.expr(*stringTarget);
                found.count = count;
                found.stringAppend = true;
                return true;
            }
        }
        return matchCollectionFill(ws, b, *counter, found, parseToIsBuiltin);
    }
    if (array->name == counter->name) return false;
    const auto recv = g.lookup(array->name);
    if (!recv || recv->cell || classify(recv->type).shape != Shape::Array) {
        return false;
    }
    if (!g.lookup(counter->name)) return false;
    const auto nativeAtMost64 = [&](const Expr& expression) {
        const Type type = g.effectiveType(expression);
        const auto* native = isNativeInteger(type) ? nativeById(type.name) : nullptr;
        return native && native->bits <= 64;
    };
    if (sparseTest && nativeAtMost64(*b.left) && nativeAtMost64(*sparseTest)) {
        const auto divisor = unsignedIntegerLiteral(sparseTest->right.get());
        const auto literalBound = unsignedIntegerLiteral(b.right.get());
        const bool exactBound = nativeAtMost64(*b.right) ||
            (literalBound && *literalBound <= (1ULL << 53));
        if (divisor && *divisor > 1 &&
            *divisor <= std::numeric_limits<std::uint32_t>::max() && exactBound) {
            count = "::cp3::runtime::countedPushMultiples(static_cast<__int128>(" +
                g.expr(*b.left) + "), static_cast<__int128>(" + g.expr(*b.right) +
                "), " + std::to_string(static_cast<std::uint32_t>(*divisor)) +
                (b.op == BinaryOp::LessThanEqual ? ", true)" : ", false)");
        }
    }
    // Capacity is not observable from cp3, so the hint is safe in the int64
    // fast body too: it only reserves, and a failed reservation is ignored.
    found.count = count;
    found.receiver = g.expr(*array);
    return true;
}

}  // namespace detail

void Generator::emitPushReserveHint(const WhileStatement& ws, std::string& out,
                                    int indent) {
    detail::CountedPush found;
    if (!detail::PushReserveEmitter(*this).run(ws, found)) return;
    if (found.collection) {
        line(out, indent, found.receiver + "->reserveForCountedFill(" + found.count + ");");
        return;
    }
    if (found.stringAppend) {
        needsString_ = true;
        line(out, indent,
             "::cp3::runtime::strings::reserveAppendHint(" + found.receiver +
                 ", ((" + found.count +
                 ") > 0.0 && (" + found.count +
                 ") < 9007199254740992.0) ? static_cast<std::size_t>(" +
                 found.count + ") : std::size_t(0));");
        return;
    }
    if (!found.receivers.empty()) {
        for (const std::string& receiver : found.receivers) {
            line(out, indent, "::cp3::runtime::arrayReservePush(" + receiver +
                                  ", " + found.count + ");");
        }
        return;
    }
    line(out, indent, "::cp3::runtime::arrayReservePush(" + found.receiver + ", " +
                          found.count + ");");
}

void detail::PushReserveEmitter::emitForReserveHint(
    const ForStatement& f, std::string& out, int indent) {
    CountedPush found;
    if (!runFor(f, found, parseToBuiltin())) return;
    if (!found.stringAppend) {
        line(out, indent, "::cp3::runtime::arrayReservePush(" + found.receiver +
                              ", " + found.count + ");");
        return;
    }
    g.needsString_ = true;
    line(out, indent,
         "::cp3::runtime::strings::reserveAppendHint(" + found.receiver +
               ", ((" + found.count +
               ") > 0.0 && (" + found.count +
               ") < 9007199254740992.0) ? static_cast<std::size_t>(" + found.count +
               ") : std::size_t(0));");
}

void emitCountedForReserveHint(Generator& g, const ForStatement& f,
                               std::string& out, int indent) {
    detail::PushReserveEmitter(g).emitForReserveHint(f, out, indent);
}

void detail::PushReserveEmitter::emitForOfReserveHint(const ForOfStatement& f,
                                                      std::string& out,
                                                      int indent) {
    CountedPush found;
    if (!runForOf(f, found)) return;
    if (found.stringAppend) {
        g.needsString_ = true;
        line(out, indent,
             "::cp3::runtime::strings::reserveAppendHint(" + found.receiver +
                 ", ((" + found.count +
                 ") > 0.0 && (" + found.count +
                 ") < 9007199254740992.0) ? static_cast<std::size_t>(" +
                 found.count + ") : std::size_t(0));");
        return;
    }
    line(out, indent, "::cp3::runtime::arrayReservePush(" + found.receiver +
                          ", " + found.count + ");");
}

// For-of reserve hint (this file): emits the reserve before the loop when
// the body pushes (or string-appends) a constant number of times per
// iteration over a plain array/string source. The for-of dispatch invokes
// it (declared alongside emitCountedForReserveHint) immediately before
// emitting the loop itself.
void emitForOfPushReserveHint(Generator& g, const ForOfStatement& f,
                              std::string& out, int indent) {
    detail::PushReserveEmitter(g).emitForOfReserveHint(f, out, indent);
}

}  // namespace cp3
