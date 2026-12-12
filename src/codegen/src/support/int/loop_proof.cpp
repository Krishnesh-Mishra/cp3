// =============================================================================
// src/codegen/src/support/int/loop_proof.cpp - the counted-loop condition
// proof (see loop_proof.h for the contract).
//
// Proof argument. Let `x` be a plain local native-integer counter (not a
// global, not a shared cell, not a `ref` parameter), `B` invariant across the
// loop (a literal, or a same-type identifier with no write in the body), and
// the condition at the loop head exactly `x < B` (mirrors analogous). `x`'s
// only write in the body is the unit step `x = x + 1` (or the `-1` mirror):
//
//   * between the head test that admitted an iteration and the step, neither
//     `x` nor `B` can change: the body contains no other write to either (the
//     walk counts every write, at any nesting that executes per outer
//     iteration), no nested frame references `x` (a capture could write it at
//     a later call), a global/cell/parameter/ref-param `x` is excluded
//     outright (a call in the body could reach any of them; parameters are
//     excluded wholesale in v1 because they are not cellified, so a
//     pre-loop closure could capture and write a parameter counter while
//     `cell == false`), and neither name reaches a callee through a `ref`
//     parameter (the counter alone is admitted as a bare by-value argument
//     to a qualifying direct `function` call - see `checkCallArgs`);
//   * so when the step executes, `x < B` still holds and `x + 1 <= B <= MAX`
//     for every `B` of the type - the checked add cannot trap, at any width
//     (i8..i128/u8..u128/usize/isize alike). The inclusive form `x <= B`
//     needs `B + 1 <= MAX`, admitted only for a literal `B` that passes the
//     exact representability check; the `-1` forms mirror with `MIN`.
//   * `break`/`continue` are irrelevant to the proof: a step skipped by
//     either never executes, and a `continue` that reaches the step (a `for`
//     header update) runs it with `x` unchanged since the admitting head
//     test. The step must not sit inside a nested loop, though: there it
//     could execute repeatedly per outer iteration without a re-test.
//   * `do { ... } while` is excluded by signature: the body (and its step)
//     runs before the first test, so the argument has no head test to lean on.
//
// Removing the check is observationally invisible: the proof shows the
// checked helper would not have trapped, so the plain operator computes the
// same value (including the store conversion back to `x`'s type, which the
// `B + 1 <= MAX` margin keeps exact). Every doubt rejects (`nullopt`) and
// the caller keeps `checked::add`/`checked::sub`.
//
// The body walk is hand-rolled (like support/int/int_reads.cpp) rather than
// `StructuralWalk`: the proof needs write *locations* (inside a nested loop?
// inside a nested frame? matching the step shape?) that the shared walk's
// hooks do not report. Identity is always sema binding ids
// (`resolvedBindings`), never bare names - a shadowed `x` is a different
// binding, and an unresolved tracked name fails closed (the precedent is
// `ArraySnapshotScan` in emit/control/control.cpp).
// =============================================================================
#include "support/int/loop_proof.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "cp3/host/native_types.hpp"
#include "detail/class/structural_walk.h"

namespace cp3 {
namespace detail {

namespace {

// The sema declaration id a use resolves to, or nullopt when sema did not
// resolve it (the scan then fails closed on tracked names).
std::optional<std::uint32_t> bindingOf(const SemaResult& sema,
                                       std::uint32_t nodeId) {
    const auto it = sema.resolvedBindings.find(nodeId);
    if (it == sema.resolvedBindings.end()) return std::nullopt;
    return it->second;
}

// The declared type of a binding use: sema's per-node type first, then the
// symbol table entry for the declaration. Literal types unwrap to their base.
std::optional<Type> bindingTypeOf(const SemaResult& sema, const Identifier& use,
                                  std::uint32_t decl) {
    std::optional<Type> out;
    if (const Type* t = sema.typeOf(use.nodeId)) out = *t;
    if (!out) {
        const auto it = sema.symbols.find(decl);
        if (it != sema.symbols.end()) out = it->second.type;
    }
    if (!out || out->isUnknown() || out->isError()) return std::nullopt;
    if (out->isLiteral()) out = out->literalBaseType();
    return out;
}

// True when `e` is an integer literal spelling of exactly 1 (no sign, no
// fraction/exponent - `parseExactIntegerLiteral` rejects those spellings).
bool exactOne(const Expr* e) {
    if (!e || e->kind != NodeKind::NumberLiteral) return false;
    bool negative = false;
    unsigned __int128 magnitude = 0;
    return parseExactIntegerLiteral(
               static_cast<const NumberLiteral&>(*e).raw, negative, magnitude) &&
           !negative && magnitude == 1;
}

// A (possibly negated/plus-signed) integer literal: exact sign + magnitude.
bool parseBoundLiteral(const Expr* e, bool& negative,
                       unsigned __int128& magnitude) {
    if (!e) return false;
    bool negate = false;
    const Expr* inner = e;
    if (e->kind == NodeKind::UnaryExpr) {
        const auto& u = static_cast<const UnaryExpr&>(*e);
        if (u.op == UnaryOp::Negate) {
            negate = true;
        } else if (u.op != UnaryOp::Plus) {
            return false;
        }
        inner = u.operand.get();
    }
    if (!inner || inner->kind != NodeKind::NumberLiteral) return false;
    bool literalNegative = false;
    if (!parseExactIntegerLiteral(
            static_cast<const NumberLiteral&>(*inner).raw, literalNegative,
            magnitude)) {
        return false;
    }
    negative = literalNegative != negate;
    return true;
}

// `B + 1` representable in `type` (the `<=` margin), computed exactly.
bool plusOneRepresentable(const Type& type, bool negative,
                          unsigned __int128 magnitude) {
    constexpr unsigned __int128 kMax = ~static_cast<unsigned __int128>(0);
    if (!negative) {
        if (magnitude == kMax) return false;
        return nativeCanRepresentExact(type, /*negative=*/false, magnitude + 1);
    }
    if (magnitude == 0) return nativeCanRepresentExact(type, false, 0);
    return nativeCanRepresentExact(type, /*negative=*/true, magnitude - 1);
}

// `B - 1` representable in `type` (the `>=` margin), computed exactly.
bool minusOneRepresentable(const Type& type, bool negative,
                          unsigned __int128 magnitude) {
    constexpr unsigned __int128 kMax = ~static_cast<unsigned __int128>(0);
    if (negative) {
        if (magnitude == kMax) return false;
        return nativeCanRepresentExact(type, /*negative=*/true, magnitude + 1);
    }
    if (magnitude == 0) return nativeCanRepresentExact(type, true, 1);
    return nativeCanRepresentExact(type, /*negative=*/false, magnitude - 1);
}

bool resolvesTo(const SemaResult& sema, const Expr* e, std::uint32_t binding) {
    if (!e || e->kind != NodeKind::Identifier) return false;
    const auto it = bindingOf(sema, e->nodeId);
    return it && *it == binding;
}

// The unit-step shape (`x = x + 1` / `x = 1 + x` / `x += 1` / `x++` for
// `dir > 0`, the `-1` mirrors for `dir < 0`). Returns the node id whose
// `checked::add`/`checked::sub` is dead: the `BinaryExpr` for a plain
// assignment, the `AssignmentExpr` for a compound, the `UpdateExpr` for
// `++`/`--`.
std::optional<std::uint32_t> matchStep(const Expr& e, const SemaResult& sema,
                                       std::uint32_t counterBinding, int dir) {
    if (e.kind == NodeKind::UpdateExpr) {
        const auto& u = static_cast<const UpdateExpr&>(e);
        if (!resolvesTo(sema, u.operand.get(), counterBinding)) {
            return std::nullopt;
        }
        const bool inc = u.op == UpdateOp::Increment;
        if ((dir > 0 && inc) || (dir < 0 && !inc)) return u.nodeId;
        return std::nullopt;
    }
    if (e.kind != NodeKind::AssignmentExpr) return std::nullopt;
    const auto& a = static_cast<const AssignmentExpr&>(e);
    if (!resolvesTo(sema, a.target.get(), counterBinding) || !a.value) {
        return std::nullopt;
    }
    if (a.op == AssignOp::Add && dir > 0 && exactOne(a.value.get())) {
        return a.nodeId;
    }
    if (a.op == AssignOp::Subtract && dir < 0 && exactOne(a.value.get())) {
        return a.nodeId;
    }
    if (a.op != AssignOp::Assign ||
        a.value->kind != NodeKind::BinaryExpr) {
        return std::nullopt;
    }
    const auto& b = static_cast<const BinaryExpr&>(*a.value);
    if (!b.left || !b.right) return std::nullopt;
    const bool leftCounter = resolvesTo(sema, b.left.get(), counterBinding);
    const bool rightCounter = resolvesTo(sema, b.right.get(), counterBinding);
    if (dir > 0 && b.op == BinaryOp::Add) {
        if ((leftCounter && exactOne(b.right.get())) ||
            (rightCounter && exactOne(b.left.get()))) {
            return b.nodeId;
        }
    }
    if (dir < 0 && b.op == BinaryOp::Subtract && leftCounter &&
        exactOne(b.right.get())) {
        return b.nodeId;
    }
    return std::nullopt;
}

// The root identifier of a member/index chain, or nullptr.
const Identifier* rootIdentifier(const Expr* e) {
    const Expr* cur = e;
    while (cur && (cur->kind == NodeKind::MemberExpr ||
                   cur->kind == NodeKind::IndexExpr)) {
        cur = cur->kind == NodeKind::MemberExpr
                  ? static_cast<const MemberExpr&>(*cur).object.get()
                  : static_cast<const IndexExpr&>(*cur).object.get();
    }
    if (!cur || cur->kind != NodeKind::Identifier) return nullptr;
    return &static_cast<const Identifier&>(*cur);
}

// The body walk: counts writes to the counter/bound bindings and rejects on
// every shape the proof does not admit (see the file header). Hand-rolled
// and fail-closed: an unmodelled node kind rejects the whole proof.
class BodyWalk {
public:
    BodyWalk(const SemaResult& sema, std::uint32_t counterBinding,
             std::string counterName, std::uint32_t boundBinding,
             std::string boundName, Type counterType, int dir,
             bool expectIncrement)
        : sema_(sema),
          counterBinding_(counterBinding),
          counterName_(std::move(counterName)),
          boundBinding_(boundBinding),
          boundName_(std::move(boundName)),
          counterType_(std::move(counterType)),
          dir_(dir),
          expectIncrement_(expectIncrement) {}

    bool reject() const { return reject_; }
    int counterWrites() const { return counterWrites_; }
    std::uint32_t incrementCheckedNode() const { return incrementCheckedNode_; }

    void walkStmt(const Stmt* s) {
        if (reject_ || !s) return;
        switch (s->kind) {
            case NodeKind::EmptyStatement:
            case NodeKind::BreakStatement:
            case NodeKind::ContinueStatement:
                // Skipping the step is safe: on those paths it never runs
                // (and a `for` header step reached by `continue` still sees
                // the admitting head test - `x` is unchanged in between).
                return;
            case NodeKind::expressionstatement: {
                const auto& es = static_cast<const expressionstatement&>(*s);
                walkExpr(es.expression.get());
                return;
            }
            case NodeKind::BlockStatement: {
                for (const auto& stmt :
                     static_cast<const BlockStatement&>(*s).body) {
                    walkStmt(stmt.get());
                    if (reject_) return;
                }
                return;
            }
            case NodeKind::VariableDeclaration:
                walkVarDecl(static_cast<const VariableDeclaration&>(*s));
                return;
            case NodeKind::IfStatement: {
                const auto& is = static_cast<const IfStatement&>(*s);
                walkExpr(is.condition.get());
                walkStmt(is.thenBranch.get());
                walkStmt(is.elseBranch.get());
                return;
            }
            case NodeKind::WhileStatement: {
                const auto& w = static_cast<const WhileStatement&>(*s);
                ++loopDepth_;
                walkExpr(w.condition.get());
                walkStmt(w.body.get());
                --loopDepth_;
                return;
            }
            case NodeKind::DoWhileStatement: {
                const auto& d = static_cast<const DoWhileStatement&>(*s);
                ++loopDepth_;
                walkStmt(d.body.get());
                walkExpr(d.condition.get());
                --loopDepth_;
                return;
            }
            case NodeKind::ForStatement: {
                const auto& f = static_cast<const ForStatement&>(*s);
                ++loopDepth_;
                walkForInit(f.init.get());
                walkExpr(f.condition.get());
                walkExpr(f.update.get());
                walkStmt(f.body.get());
                --loopDepth_;
                return;
            }
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement: {
                const Node* left =
                    s->kind == NodeKind::ForOfStatement
                        ? static_cast<const ForOfStatement&>(*s).left.get()
                        : static_cast<const ForInStatement&>(*s).left.get();
                const Expr* right =
                    s->kind == NodeKind::ForOfStatement
                        ? static_cast<const ForOfStatement&>(*s).right.get()
                        : static_cast<const ForInStatement&>(*s).right.get();
                const Stmt* body =
                    s->kind == NodeKind::ForOfStatement
                        ? static_cast<const ForOfStatement&>(*s).body.get()
                        : static_cast<const ForInStatement&>(*s).body.get();
                ++loopDepth_;
                walkForInit(left);
                walkExpr(right);
                walkStmt(body);
                --loopDepth_;
                return;
            }
            case NodeKind::SwitchStatement: {
                const auto& sw = static_cast<const SwitchStatement&>(*s);
                walkExpr(sw.discriminant.get());
                for (const auto& c : sw.cases) {
                    if (!c) continue;
                    walkExpr(c->test.get());
                    for (const auto& stmt : c->statements) {
                        walkStmt(stmt.get());
                        if (reject_) return;
                    }
                }
                return;
            }
            case NodeKind::ReturnStatement:
                walkExpr(static_cast<const ReturnStatement&>(*s)
                             .argument.get());
                return;
            case NodeKind::ThrowStatement:
                walkExpr(static_cast<const ThrowStatement&>(*s)
                             .argument.get());
                return;
            case NodeKind::TryStatement: {
                const auto& t = static_cast<const TryStatement&>(*s);
                walkStmt(t.tryBlock.get());
                if (t.handler) {
                    if (t.handler->param) {
                        rejectTrackedNames(*t.handler->param);
                        walkPattern(*t.handler->param, /*writeTarget=*/false);
                    }
                    walkStmt(t.handler->body.get());
                }
                walkStmt(t.finallyBlock.get());
                return;
            }
            case NodeKind::LabeledStatement:
                walkStmt(static_cast<const LabeledStatement&>(*s)
                             .body.get());
                return;
            case NodeKind::FunctionDeclaration: {
                const auto& fd = static_cast<const FunctionDeclaration&>(*s);
                walkParams(fd.params);
                if (reject_) return;
                ++frameDepth_;
                walkStmt(fd.body.get());
                --frameDepth_;
                return;
            }
            default:
                // Class declarations and every unmodelled statement kind:
                // fail closed (a class body could hold a frame that names
                // the counter; the walk does not descend it).
                reject_ = true;
                return;
        }
    }

    void walkExpr(const Expr* e) {
        if (reject_ || !e) return;
        switch (e->kind) {
            case NodeKind::NumberLiteral:
            case NodeKind::StringLiteral:
            case NodeKind::BoolLiteral:
            case NodeKind::NullLiteral:
            case NodeKind::UndefinedLiteral:
            case NodeKind::RegExpLiteral:
            case NodeKind::ThisExpr:
                return;
            case NodeKind::Identifier:
                recordRead(static_cast<const Identifier&>(*e));
                return;
            case NodeKind::TemplateLiteral: {
                for (const auto& part :
                     static_cast<const TemplateLiteral&>(*e).expressions) {
                    walkExpr(part.get());
                    if (reject_) return;
                }
                return;
            }
            case NodeKind::ArrayLiteral: {
                for (const auto& el :
                     static_cast<const ArrayLiteral&>(*e).elements) {
                    walkExpr(el.get());
                    if (reject_) return;
                }
                return;
            }
            case NodeKind::ObjectLiteral: {
                for (const auto& prop :
                     static_cast<const ObjectLiteral&>(*e).properties) {
                    if (!prop) continue;
                    // A non-computed key is a field name, not a read.
                    if (prop->computed) walkExpr(prop->key.get());
                    walkExpr(prop->value.get());
                    if (reject_) return;
                }
                return;
            }
            case NodeKind::SpreadElement:
                walkExpr(static_cast<const SpreadElement&>(*e)
                             .argument.get());
                return;
            case NodeKind::WeakExpr:
                walkExpr(static_cast<const WeakExpr&>(*e).value.get());
                return;
            case NodeKind::AsExpr:
                walkExpr(static_cast<const AsExpr&>(*e).expression.get());
                return;
            case NodeKind::NonNullExpr:
                walkExpr(static_cast<const NonNullExpr&>(*e)
                             .expression.get());
                return;
            case NodeKind::RangeExpr: {
                const auto& r = static_cast<const RangeExpr&>(*e);
                walkExpr(r.start.get());
                walkExpr(r.end.get());
                return;
            }
            case NodeKind::MemberExpr:
                walkExpr(static_cast<const MemberExpr&>(*e).object.get());
                return;
            case NodeKind::IndexExpr: {
                const auto& ix = static_cast<const IndexExpr&>(*e);
                walkExpr(ix.object.get());
                walkExpr(ix.index.get());
                return;
            }
            case NodeKind::CallExpr: {
                const auto& c = static_cast<const CallExpr&>(*e);
                checkCallArgs(c.arguments, c.callee.get());
                walkExpr(c.callee.get());
                for (const auto& arg : c.arguments) {
                    walkExpr(arg.get());
                    if (reject_) return;
                }
                return;
            }
            case NodeKind::NewExpr: {
                const auto& n = static_cast<const NewExpr&>(*e);
                // A `new` target never qualifies for the by-value
                // refinement (nullptr callee): constructors/setters are
                // exactly the aliasing surface it excludes.
                checkCallArgs(n.arguments, nullptr);
                walkExpr(n.callee.get());
                for (const auto& arg : n.arguments) {
                    walkExpr(arg.get());
                    if (reject_) return;
                }
                return;
            }
            case NodeKind::UnaryExpr:
                walkExpr(static_cast<const UnaryExpr&>(*e).operand.get());
                return;
            case NodeKind::UpdateExpr:
                walkUpdate(static_cast<const UpdateExpr&>(*e));
                return;
            case NodeKind::BinaryExpr: {
                const auto& b = static_cast<const BinaryExpr&>(*e);
                walkExpr(b.left.get());
                walkExpr(b.right.get());
                return;
            }
            case NodeKind::LogicalExpr: {
                const auto& l = static_cast<const LogicalExpr&>(*e);
                walkExpr(l.left.get());
                walkExpr(l.right.get());
                return;
            }
            case NodeKind::ConditionalExpr: {
                const auto& c = static_cast<const ConditionalExpr&>(*e);
                walkExpr(c.condition.get());
                walkExpr(c.whenTrue.get());
                walkExpr(c.whenFalse.get());
                return;
            }
            case NodeKind::AssignmentExpr:
                walkAssignment(static_cast<const AssignmentExpr&>(*e));
                return;
            case NodeKind::ArrowFunction: {
                const auto& a = static_cast<const ArrowFunction&>(*e);
                // Parameter defaults belong to the enclosing frame (the
                // `StructuralWalk` rule); the body is the nested frame.
                walkParams(a.params);
                if (reject_) return;
                ++frameDepth_;
                if (a.body) {
                    if (a.body->kind == NodeKind::BlockStatement) {
                        walkStmt(static_cast<const Stmt*>(a.body.get()));
                    } else {
                        walkExpr(static_cast<const Expr*>(a.body.get()));
                    }
                }
                --frameDepth_;
                return;
            }
            case NodeKind::AwaitExpr:
                walkExpr(static_cast<const AwaitExpr&>(*e).argument.get());
                return;
            default:
                reject_ = true;
                return;
        }
    }

private:
    bool trackedName(const std::string& name) const {
        return name == counterName_ ||
               (!boundName_.empty() && name == boundName_);
    }

    void rejectTrackedNames(const Node& pattern) {
        std::vector<std::string> names;
        collectPatternNames(pattern, names);
        for (const std::string& name : names) {
            if (trackedName(name)) {
                reject_ = true;
                return;
            }
        }
    }

    // A read of the counter inside a nested frame is a capture (the closure
    // could observe - and, when reassigned there, write - the binding at a
    // later call); an unresolved tracked name may be the same binding under
    // a shadow the walk cannot resolve. Either rejects.
    void recordRead(const Identifier& id) {
        const auto binding = bindingOf(sema_, id.nodeId);
        if (binding) {
            if (*binding == counterBinding_ && frameDepth_ > 0) {
                reject_ = true;
            }
            return;
        }
        if (trackedName(id.name)) reject_ = true;
    }

    // A write that is not the step shape (pattern targets, loop variables):
    // any write to the counter or the bound rejects outright.
    void recordWriteGeneric(const Identifier& id) {
        const auto binding = bindingOf(sema_, id.nodeId);
        if (binding) {
            if (*binding == counterBinding_ ||
                (boundBinding_ != 0 && *binding == boundBinding_)) {
                reject_ = true;
            }
            return;
        }
        if (trackedName(id.name)) reject_ = true;
    }

    // The one admitted counter write (per outer iteration): at body depth,
    // outside nested loops/frames, with the exact unit-step shape.
    void recordStepWrite(const Expr& whole) {
        if (!expectIncrement_) {
            reject_ = true;
            return;
        }
        if (frameDepth_ > 0 || loopDepth_ > 0) {
            reject_ = true;
            return;
        }
        ++counterWrites_;
        const auto matched =
            matchStep(whole, sema_, counterBinding_, dir_);
        if (!matched || incrementCheckedNode_ != 0) {
            reject_ = true;
            return;
        }
        incrementCheckedNode_ = *matched;
    }

    void walkAssignment(const AssignmentExpr& a) {
        const Expr* target = a.target.get();
        if (!target) {
            reject_ = true;
            return;
        }
        if (target->kind == NodeKind::Identifier) {
            const auto& id = static_cast<const Identifier&>(*target);
            const auto binding = bindingOf(sema_, id.nodeId);
            if (binding && *binding == counterBinding_) {
                recordStepWrite(a);
                walkExpr(a.value.get());
                return;
            }
            if ((boundBinding_ != 0 && binding &&
                 *binding == boundBinding_) ||
                (!binding && trackedName(id.name))) {
                reject_ = true;
                return;
            }
            walkExpr(a.value.get());
            return;
        }
        if (target->kind == NodeKind::MemberExpr ||
            target->kind == NodeKind::IndexExpr) {
            if (const Identifier* root = rootIdentifier(target)) {
                const auto binding = bindingOf(sema_, root->nodeId);
                if ((binding && (*binding == counterBinding_ ||
                                  (boundBinding_ != 0 &&
                                   *binding == boundBinding_))) ||
                    (!binding && trackedName(root->name))) {
                    reject_ = true;
                    return;
                }
            }
            walkExpr(target);
            walkExpr(a.value.get());
            return;
        }
        if (target->kind == NodeKind::ArrayPattern ||
            target->kind == NodeKind::ObjectPattern ||
            target->kind == NodeKind::AssignmentPattern ||
            target->kind == NodeKind::RestElement) {
            walkPattern(*target, /*writeTarget=*/true);
            walkExpr(a.value.get());
            return;
        }
        reject_ = true;
    }

    void walkUpdate(const UpdateExpr& u) {
        const Expr* operand = u.operand.get();
        if (!operand) {
            reject_ = true;
            return;
        }
        if (operand->kind == NodeKind::Identifier) {
            const auto& id = static_cast<const Identifier&>(*operand);
            const auto binding = bindingOf(sema_, id.nodeId);
            if (binding && *binding == counterBinding_) {
                recordStepWrite(u);
                return;
            }
            if ((boundBinding_ != 0 && binding &&
                 *binding == boundBinding_) ||
                (!binding && trackedName(id.name))) {
                reject_ = true;
            }
            return;
        }
        if (operand->kind == NodeKind::MemberExpr ||
            operand->kind == NodeKind::IndexExpr) {
            if (const Identifier* root = rootIdentifier(operand)) {
                const auto binding = bindingOf(sema_, root->nodeId);
                if ((binding && (*binding == counterBinding_ ||
                                  (boundBinding_ != 0 &&
                                   *binding == boundBinding_))) ||
                    (!binding && trackedName(root->name))) {
                    reject_ = true;
                    return;
                }
            }
            walkExpr(operand);
            return;
        }
        reject_ = true;
    }

    // The one admitted hand-off of the counter: a bare argument at
    // `argIndex` to a direct call of a single same-unit `function`
    // declaration whose corresponding parameter is by-value and plain.
    // All facts come from the sema side tables (this scan's signature
    // carries no `Program`, and the hookup is unchanged):
    //   * the callee is an identifier whose `resolvedBindings` entry names
    //     the declaration, whose `symbols` entry is that function
    //     (`isFunction`, name and decl id agreeing) and whose callee type
    //     is a function type. An arrow variable, a function-typed
    //     parameter/local (shadowed name) or a class binding fails here:
    //     its decl is a declarator/parameter id with `isFunction == false`
    //     and no `functions` entry under that id (arrows publish theirs
    //     under the arrow node's id). An imported function fails here
    //     too: `declareImported` never publishes a `FunctionInfo`.
    //   * exactly one `functions` entry carries the callee name. Same-name
    //     declarations are overload sets, and `resolvedBindings` names the
    //     binding, not the chosen overload (the exclusion sema's own
    //     effects pass applies), so an overload set - or any same-name
    //     collision - rejects the whole name.
    //   * the entry is non-generic and rest-free, and `argIndex` lands on
    //     a declared parameter (no rest-element mapping to guess at).
    //   * `FunctionEffects` for the declaration exists, is not async, and
    //     reports no `ref` parameter. Sema derives `hasRefParam` from
    //     `Parameter::isRef` over the whole parameter list and publishes
    //     no per-parameter ref bit (`FunctionInfo` carries none), so any
    //     `ref` parameter anywhere rejects every position - a fail-closed
    //     subset of the corresponding-parameter rule. A `kMayMutate`
    //     effect at this position likewise rejects.
    //   * the parameter type is a plain copy shape (native numeric, bool
    //     or enum - never a class/object/array/function/union type whose
    //     setters or destructor could observe the hand-off) and equals
    //     the counter's own type. Equality is the well-typed native shape
    //     (native mode has no implicit conversions), and `proveCore` has
    //     already established the counter type is a native integer, so
    //     the admitted parameter is exactly that native integer.
    // Soundness: cp3 has no address-of for locals; a `ref` parameter is
    // the only channel aliasing a caller's binding, and it is rejected
    // above. A by-value native integer is a copy the callee may local-
    // assign without touching the caller's binding, whatever else the
    // callee does (throw, write globals, recurse). A named declaration
    // captures nothing itself; a nested declaration that captured and
    // reassigned the counter would cellify it, which the candidate facts
    // already reject, and references from frames nested in the body
    // reject in `recordRead` regardless of this admission.
    bool calleeAdmitsCounterByValue(const Expr* callee,
                                     std::size_t argIndex) const {
        if (!callee || callee->kind != NodeKind::Identifier) return false;
        const auto& calleeId = static_cast<const Identifier&>(*callee);
        const auto decl = bindingOf(sema_, calleeId.nodeId);
        if (!decl || *decl == 0) return false;
        int sameName = 0;
        for (const auto& entry : sema_.functions) {
            if (entry.second.name == calleeId.name) ++sameName;
        }
        if (sameName != 1) return false;
        const auto symIt = sema_.symbols.find(*decl);
        if (symIt == sema_.symbols.end() || !symIt->second.isFunction ||
            symIt->second.name != calleeId.name ||
            symIt->second.declNodeId != *decl) {
            return false;
        }
        const Type* calleeType = sema_.typeOf(calleeId.nodeId);
        if (!calleeType || calleeType->kind != TypeKind::Function) {
            return false;
        }
        const auto fnIt = sema_.functions.find(*decl);
        if (fnIt == sema_.functions.end()) return false;
        const FunctionInfo& fn = fnIt->second;
        if (fn.name != calleeId.name || fn.declNodeId != *decl ||
            fn.hasRest || !fn.typeParams.empty()) {
            return false;
        }
        if (argIndex >= fn.paramTypes.size()) return false;
        const FunctionEffects* effects = sema_.effectsOf(*decl);
        if (!effects || effects->hasRefParam || effects->isAsync) {
            return false;
        }
        if (!effects->paramEffects.empty()) {
            if (effects->paramEffects.size() != fn.paramTypes.size()) {
                return false;
            }
            if (effects->paramEffects[argIndex] &
                ParamEffect::kMayMutate) {
                return false;
            }
        }
        Type paramType = fn.paramTypes[argIndex];
        if (paramType.isLiteral()) paramType = paramType.literalBaseType();
        if (paramType.isUnknown() || paramType.isError()) return false;
        const bool plainShape = isNativeInteger(paramType) ||
                                isNativeFloat(paramType) ||
                                paramType.kind == TypeKind::Boolean ||
                                paramType.kind == TypeKind::Enum;
        if (!plainShape || paramType != counterType_) return false;
        return nativeById(paramType.name) != nullptr &&
               isNativeInteger(paramType);
    }

    // Neither tracked binding may be handed to a callee through a `ref`
    // parameter: it would write the binding between the head test and the
    // step. The bound binding rejects as a bare argument unconditionally
    // (the refinement here is the counter's alone, so the existing
    // disjointness behaviour for every non-counter binding is unchanged);
    // the counter rejects unless `calleeAdmitsCounterByValue` admits this
    // exact position. Spread arguments never admit (their parameter
    // position is not the written one), a `new` target arrives with a
    // null callee and never admits, and a tracked binding as the root of
    // a member/index callee chain (method call on the counter) rejects.
    void checkCallArgs(const ExprList& args, const Expr* callee) {
        if (callee) {
            if (const Identifier* root = rootIdentifier(callee)) {
                const auto rootBinding = bindingOf(sema_, root->nodeId);
                if ((rootBinding &&
                     (*rootBinding == counterBinding_ ||
                      (boundBinding_ != 0 &&
                       *rootBinding == boundBinding_))) ||
                    (!rootBinding && trackedName(root->name))) {
                    reject_ = true;
                    return;
                }
            }
        }
        for (std::size_t i = 0; i < args.size(); ++i) {
            const Expr* a = args[i].get();
            if (!a) continue;
            if (a->kind == NodeKind::SpreadElement) {
                const Expr* inner =
                    static_cast<const SpreadElement&>(*a).argument.get();
                if (!inner || inner->kind != NodeKind::Identifier) continue;
                const auto& id = static_cast<const Identifier&>(*inner);
                const auto binding = bindingOf(sema_, id.nodeId);
                if ((binding && (*binding == counterBinding_ ||
                                 (boundBinding_ != 0 &&
                                  *binding == boundBinding_))) ||
                    (!binding && trackedName(id.name))) {
                    reject_ = true;
                    return;
                }
                continue;
            }
            if (a->kind != NodeKind::Identifier) continue;
            const auto& id = static_cast<const Identifier&>(*a);
            const auto binding = bindingOf(sema_, id.nodeId);
            if (binding && boundBinding_ != 0 &&
                *binding == boundBinding_) {
                reject_ = true;
                return;
            }
            if (binding && *binding == counterBinding_) {
                if (!calleeAdmitsCounterByValue(callee, i)) {
                    reject_ = true;
                    return;
                }
                continue;
            }
            if (!binding && trackedName(id.name)) {
                reject_ = true;
                return;
            }
        }
    }

    void walkPattern(const Node& n, bool writeTarget) {
        if (reject_) return;
        switch (n.kind) {
            case NodeKind::Identifier: {
                const auto& id = static_cast<const Identifier&>(n);
                if (writeTarget) recordWriteGeneric(id);
                return;
            }
            case NodeKind::AssignmentPattern: {
                const auto& ap = static_cast<const AssignmentPattern&>(n);
                walkExpr(ap.right.get());
                if (ap.left) walkPattern(*ap.left, writeTarget);
                return;
            }
            case NodeKind::RestElement: {
                const auto& re = static_cast<const RestElement&>(n);
                if (re.argument) walkPattern(*re.argument, writeTarget);
                return;
            }
            case NodeKind::ArrayPattern: {
                const auto& ap = static_cast<const ArrayPattern&>(n);
                for (const auto& el : ap.elements) {
                    if (el) walkPattern(*el, writeTarget);
                    if (reject_) return;
                }
                if (ap.rest) walkPattern(*ap.rest, writeTarget);
                return;
            }
            case NodeKind::ObjectPattern: {
                const auto& op = static_cast<const ObjectPattern&>(n);
                for (const auto& prop : op.properties) {
                    if (!prop) continue;
                    if (prop->computed && prop->key) {
                        walkExpr(prop->key.get());
                    }
                    if (prop->value) walkPattern(*prop->value, writeTarget);
                    if (reject_) return;
                }
                return;
            }
            default:
                reject_ = true;
                return;
        }
    }

    void walkVarDecl(const VariableDeclaration& vd) {
        for (const auto& d : vd.declarations) {
            if (!d) continue;
            if (d->id) {
                rejectTrackedNames(*d->id);
                if (reject_) return;
                walkPattern(*d->id, /*writeTarget=*/false);
            }
            walkExpr(d->init.get());
            if (reject_) return;
        }
    }

    // A `for` header (init / for-of left) at whatever depth the caller set:
    // declarations shadow-check, an existing-variable target is a write.
    void walkForInit(const Node* init) {
        if (!init || reject_) return;
        if (init->kind == NodeKind::VariableDeclaration) {
            walkVarDecl(static_cast<const VariableDeclaration&>(*init));
            return;
        }
        if (init->kind == NodeKind::ArrayPattern ||
            init->kind == NodeKind::ObjectPattern ||
            init->kind == NodeKind::AssignmentPattern ||
            init->kind == NodeKind::RestElement) {
            walkPattern(*init, /*writeTarget=*/true);
            return;
        }
        const Expr* expr = dynamic_cast<const Expr*>(init);
        if (!expr) {
            reject_ = true;
            return;
        }
        if (expr->kind == NodeKind::Identifier) {
            recordWriteGeneric(static_cast<const Identifier&>(*expr));
            return;
        }
        walkExpr(expr);
    }

    void walkParams(const ParamList& params) {
        for (const auto& p : params) {
            if (!p) continue;
            if (p->name) {
                rejectTrackedNames(*p->name);
                if (reject_) return;
                walkPattern(*p->name, /*writeTarget=*/false);
                if (reject_) return;
            }
            walkExpr(p->defaultValue.get());
            if (reject_) return;
        }
    }

    const SemaResult& sema_;
    std::uint32_t counterBinding_ = 0;
    std::string counterName_;
    std::uint32_t boundBinding_ = 0;  // 0: literal bound (nothing to write)
    std::string boundName_;
    Type counterType_;  // proven native-integer counter type (proveCore)
    int dir_ = 1;
    bool expectIncrement_ = true;
    bool reject_ = false;
    int counterWrites_ = 0;
    std::uint32_t incrementCheckedNode_ = 0;
    int loopDepth_ = 0;
    int frameDepth_ = 0;
};

// One condition orientation: which side is the counter, the step direction,
// and strict (`<`/`>`) vs inclusive (`<=`/`>=`).
struct Orientation {
    const Expr* counterSide = nullptr;
    const Expr* boundSide = nullptr;
    int dir = 1;
    bool inclusive = false;
};

std::optional<LoopOverflowProof> proveCore(const Expr* condition,
                                           const Stmt* body,
                                           const Expr* update, bool isFor,
                                           const SemaResult& sema,
                                           const CounterFactsFn& facts) {
    if (!condition || !body) return std::nullopt;
    if (isFor && !update) return std::nullopt;
    if (condition->kind != NodeKind::BinaryExpr) return std::nullopt;
    const auto& cond = static_cast<const BinaryExpr&>(*condition);
    if (!cond.left || !cond.right) return std::nullopt;

    // Candidate orientations. When both sides are identifiers both readings
    // are tried (the mirrored form names the counter on either side); the
    // body walk settles which one the increment actually writes.
    std::vector<Orientation> candidates;
    const bool leftId = cond.left->kind == NodeKind::Identifier;
    const bool rightId = cond.right->kind == NodeKind::Identifier;
    switch (cond.op) {
        case BinaryOp::LessThan:
            if (leftId) candidates.push_back({cond.left.get(), cond.right.get(), 1, false});
            if (rightId) candidates.push_back({cond.right.get(), cond.left.get(), -1, false});
            break;
        case BinaryOp::LessThanEqual:
            if (leftId) candidates.push_back({cond.left.get(), cond.right.get(), 1, true});
            if (rightId) candidates.push_back({cond.right.get(), cond.left.get(), -1, true});
            break;
        case BinaryOp::GreaterThan:
            if (leftId) candidates.push_back({cond.left.get(), cond.right.get(), -1, false});
            if (rightId) candidates.push_back({cond.right.get(), cond.left.get(), 1, false});
            break;
        case BinaryOp::GreaterThanEqual:
            if (leftId) candidates.push_back({cond.left.get(), cond.right.get(), -1, true});
            if (rightId) candidates.push_back({cond.right.get(), cond.left.get(), 1, true});
            break;
        default:
            return std::nullopt;
    }

    for (const Orientation& orient : candidates) {
        const auto& counterId =
            static_cast<const Identifier&>(*orient.counterSide);
        const auto counterBinding = bindingOf(sema, counterId.nodeId);
        if (!counterBinding) continue;
        const std::optional<Type> counterType =
            bindingTypeOf(sema, counterId, *counterBinding);
        if (!counterType || !isNativeInteger(*counterType) ||
            !nativeById(counterType->name)) {
            continue;
        }
        const CounterBindingFacts bindingFacts =
            facts(counterId.name, *counterBinding);
        if (!bindingFacts.found || bindingFacts.global || bindingFacts.cell ||
            bindingFacts.isParam || bindingFacts.refParam ||
            bindingFacts.captured) {
            continue;
        }

        // The bound: a same-type identifier (strict forms only - an
        // inclusive variable bound could be MAX) or an exactly
        // representable integer literal (inclusive forms additionally need
        // the `+-1` margin inside the type).
        std::uint32_t boundBinding = 0;
        std::string boundName;
        if (orient.boundSide->kind == NodeKind::Identifier) {
            if (orient.inclusive) continue;
            const auto& boundId =
                static_cast<const Identifier&>(*orient.boundSide);
            const auto bb = bindingOf(sema, boundId.nodeId);
            if (!bb || *bb == *counterBinding) continue;
            const std::optional<Type> boundType =
                bindingTypeOf(sema, boundId, *bb);
            if (!boundType || *boundType != *counterType) continue;
            boundBinding = *bb;
            boundName = boundId.name;
        } else {
            bool negative = false;
            unsigned __int128 magnitude = 0;
            if (!parseBoundLiteral(orient.boundSide, negative, magnitude)) {
                continue;
            }
            if (!nativeCanRepresentExact(*counterType, negative, magnitude)) {
                continue;
            }
            if (orient.inclusive) {
                const bool margin =
                    orient.dir > 0
                        ? plusOneRepresentable(*counterType, negative, magnitude)
                        : minusOneRepresentable(*counterType, negative, magnitude);
                if (!margin) continue;
            }
            // A literal bound has no declaration to keep invariant.
            boundBinding = 0;
        }

        std::uint32_t stepNode = 0;
        if (isFor) {
            const auto matched =
                matchStep(*update, sema, *counterBinding, orient.dir);
            if (!matched) continue;
            stepNode = *matched;
        }

        BodyWalk walk(sema, *counterBinding, counterId.name, boundBinding,
                      boundName, *counterType, orient.dir,
                      /*expectIncrement=*/!isFor);
        walk.walkStmt(body);
        if (walk.reject()) continue;
        if (isFor) {
            if (walk.counterWrites() != 0) continue;
        } else {
            if (walk.counterWrites() != 1 ||
                walk.incrementCheckedNode() == 0) {
                continue;
            }
            stepNode = walk.incrementCheckedNode();
        }
        LoopOverflowProof proof;
        proof.checkedNode = stepNode;
        proof.counterBinding = *counterBinding;
        proof.step = orient.dir;
        return proof;
    }
    return std::nullopt;
}

// The frame walk behind `collectRefParamBindings` / `collectParamBindings`:
// `enterFrame` covers function/arrow parameters; class member parameters
// are noted from `onNode` because the structural walk does not descend
// class bodies. With `refOnly` only `ref` parameters are noted.
class ParamBindingScan final : public StructuralWalk {
public:
    explicit ParamBindingScan(bool refOnly) : refOnly_(refOnly) {}

    std::unordered_set<std::uint32_t> ids() const { return ids_; }

protected:
    void enterFrame(const Node&, const ParamList* params) override {
        noteParams(params);
    }

    bool onNode(const Node& n) override {
        if (n.kind != NodeKind::ClassDeclaration) return false;
        for (const auto& member :
             static_cast<const ClassDeclaration&>(n).members) {
            if (!member) continue;
            switch (member->kind) {
                case NodeKind::MethodDeclaration: {
                    const auto& m =
                        static_cast<const MethodDeclaration&>(*member);
                    noteParams(&m.params);
                    // Arrows nested in method bodies carry parameters the
                    // outer walk never reaches (it does not descend class
                    // bodies); walk the body so their params are noted too.
                    if (m.body) walk(*m.body);
                    break;
                }
                case NodeKind::ConstructorDeclaration: {
                    const auto& m =
                        static_cast<const ConstructorDeclaration&>(*member);
                    noteParams(&m.params);
                    if (m.body) walk(*m.body);
                    break;
                }
                case NodeKind::AccessorDeclaration: {
                    const auto& m =
                        static_cast<const AccessorDeclaration&>(*member);
                    noteParams(&m.params);
                    if (m.body) walk(*m.body);
                    break;
                }
                case NodeKind::PropertyDeclaration: {
                    const auto& m =
                        static_cast<const PropertyDeclaration&>(*member);
                    if (m.initializer) walk(*m.initializer);
                    break;
                }
                case NodeKind::StaticBlock: {
                    const auto& m =
                        static_cast<const StaticBlock&>(*member);
                    if (m.body) walk(*m.body);
                    break;
                }
                default:
                    break;
            }
        }
        return false;
    }

private:
    void noteParams(const ParamList* params) {
        if (!params) return;
        for (const auto& p : *params) {
            if (!p || (refOnly_ && !p->isRef)) continue;
            ids_.insert(p->nodeId);
            if (p->name && p->name->kind == NodeKind::Identifier) {
                ids_.insert(p->name->nodeId);
            }
        }
    }

    bool refOnly_ = true;
    std::unordered_set<std::uint32_t> ids_;
};

}  // namespace

std::optional<LoopOverflowProof> loopProvenNoOverflowIncrement(
    const WhileStatement& loop, const SemaResult& sema,
    const CounterFactsFn& facts) {
    return proveCore(loop.condition.get(), loop.body.get(), nullptr,
                     /*isFor=*/false, sema, facts);
}

std::optional<LoopOverflowProof> loopProvenNoOverflowIncrement(
    const ForStatement& loop, const SemaResult& sema,
    const CounterFactsFn& facts) {
    return proveCore(loop.condition.get(), loop.body.get(), loop.update.get(),
                     /*isFor=*/true, sema, facts);
}

std::optional<LoopOverflowProof> loopProvenNoOverflowIncrement(
    const Node& loop, const SemaResult& sema, const CounterFactsFn& facts) {
    switch (loop.kind) {
        case NodeKind::WhileStatement:
            return loopProvenNoOverflowIncrement(
                static_cast<const WhileStatement&>(loop), sema, facts);
        case NodeKind::ForStatement:
            return loopProvenNoOverflowIncrement(
                static_cast<const ForStatement&>(loop), sema, facts);
        default:
            // `DoWhileStatement` included: the body runs before the first
            // test, so no iteration proves its step.
            return std::nullopt;
    }
}

std::unordered_set<std::uint32_t> collectRefParamBindings(
    const Program& program) {
    ParamBindingScan scan(/*refOnly=*/true);
    for (const auto& stmt : program.body) {
        if (stmt) scan.walk(*stmt);
    }
    return scan.ids();
}

std::unordered_set<std::uint32_t> collectParamBindings(
    const Program& program) {
    ParamBindingScan scan(/*refOnly=*/false);
    for (const auto& stmt : program.body) {
        if (stmt) scan.walk(*stmt);
    }
    return scan.ids();
}

}  // namespace detail
}  // namespace cp3
