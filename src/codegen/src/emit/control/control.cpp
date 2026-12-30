// =============================================================================
// src/codegen/src/emit/control.cpp - codegen control-flow lowering (STYLE.md 8).
//
// Lowering for while/do-while, classic for, for-of, switch, labeled statements
// and the break/continue statements. Every loop and switch carries generated
// end / continue labels, so a `break`/`continue` lowers to a `goto` that can
// reach the frame a JS label selects (a C++ `break` cannot). A plain switch
// uses labels so fall-through and a `default` in any position keep JS semantics.
// Dispatch is an ordered test chain or a byte-length switch on string literals.
// A same-enum switch keeps its native lowering behind the same frame.
// =============================================================================
#include "detail/generator/generator.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cp3/host/native_types.hpp"
#include "support/int/loop_proof.h"
#include "detail/class/structural_walk.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/family.h"
#include "detail/generator/mangle.h"
#include "detail/expr/pattern_emitter.h"
#include "detail/generator/type_map.h"
#include "cp3/diag/diagnostic_codes.hpp"

namespace cp3 {

using namespace detail;

std::string Generator::freshLabel(const char* tag) {
    return "cp3_" + std::string(tag) + std::to_string(uniqueCounter_++);
}

void Generator::pushFlowFrame(bool isLoop, const std::string& breakLabel,
                              const std::string& continueLabel,
                              const std::string& jsLabel) {
    flowStack_.push_back(FlowFrame{isLoop, breakLabel, continueLabel});
    if (!jsLabel.empty()) {
        labelStack_.push_back(
            LabelFrame{jsLabel, isLoop, breakLabel, continueLabel});
    }
}

void Generator::popFlowFrame() {
    if (!flowStack_.empty()) flowStack_.pop_back();
}

// -----------------------------------------------------------------------------
// Regular-array loop snapshots: the raw element pointer taken before a
// counted loop whose bound is the receiver's own `.length` (v1) or an exact
// integer literal/const (v2, behind the entry gate below) - the proof the
// DataView fast loop in emitWhile gestures at, narrowed to plain arrays.
// Every index site the proof cannot put in range keeps the checked
// accessors, so bounds panics (message, index, length) and D99 negative
// handling are unchanged outside the proven-matching sites. The proof is
// fail-closed; see the two emit functions for the shapes they admit.
// Inclusive literal/const bounds (`counter <= B`, mirrored `B >= counter`):
// admitted only for an exact literal / top-level const bound, normalized at
// parse time to the strict bound `B + 1` (stored in `boundValue`), so gates,
// trip counts and every other strict-bound consumer are unchanged except
// spelling a const-ident gate's `+ 1.0`. An inclusive `.length`/member bound
// or v4 identifier bound rejects at parse time (fail-closed). The +/-1e9
// admission cap on literal/const values keeps `B + 1` exact in int64 and
// double; do not widen that cap without re-proving the normalization (see
// parseSnapshotCondition).
// Invariant-base indices (v3): a matching site may be
// `base + counter + const` with `base` loop-invariant (admitted forms and
// the write scan in snapshotBaseAdmitted / the plan lambdas); the pointer
// then folds the base in (`receiver.data() + base`, guarded by an entry
// gate that also proves the base range), and the site's counter part keeps
// the v1/v2 offset range. One loop may snapshot several receivers (the
// embedding inner loop's corpus + queries), each with its own base; a
// receiver whose eligible sites disagree on the base rejects its plan.
// Invariant identifier bounds and two-counter conjunctions (v4, `while`
// only for the conjunction): the bound may be a plain numeric identifier
// proven unwritten in the body, behind the entry gate
// `0 <= bound <= receiver size` (the `0 <=` half only for a signed bound;
// see parseSnapshotCondition), and a `while` condition may conjoin two
// strict counter tests for distinct counters, each with its sole
// statement-level increment in the body (snapshotFindSoleIncrement) and
// no matching access after that increment in walk order (the scan
// rejects those). Dispatch registers one snapshot per receiver binding,
// so a receiver indexed by both counters keeps the first counter's plan
// and its other-counter sites keep the checked accessors.
// Volatile refresh (fallback tier): when the snapshot-once scan above
// rejects a loop SOLELY because a body call is not a proven-pure `Math.*`
// / pure-leaf call, a second scan admits arbitrary calls under the
// stricter site rules in ArraySnapshotScan (no matching site after a
// call in walk order - the callee-position site itself counts as before
// its call - none inside a nested loop, and none sharing a top-level
// statement with a non-callee call, whose generated-C++ operand order
// relative to the site is unspecified). The plan's gate and raw pointer
// are then mutable variables refreshed at the top of every iteration
// from the current counter/base/size, so a callee that resizes, rebinds
// or corrupts the counter between iterations can only turn the gate
// false (the identical checked/panic path); the stale pointer is
// overwritten unread before the first site of the next iteration. All
// other snapshot-once disqualifiers (including caller-side receiver
// exclusions) apply unchanged, gate versioning and the gate assume are
// dropped for such plans, and exact-reduction stays off.
// Reverse dual-counter loops (while only): a strict `up < down` (or the
// mirrored `down > up`) condition over two plain identifiers with a sole
// `+1` step for `up` and a sole `-1` step for `down` snapshots one plain
// receiver indexed plainly by BOTH counters. One plan (appended second-
// counter fields) carries both ranges; the single entry gate proves the
// up sites (`up + upMax <= down - 1 + upMax`) and the down sites
// (`down + downMax`) against the receiver size, and the up threshold
// also lower-bounds `down` through the condition. Reverse plans are
// snapshot-once only: the volatile tier never retries them. The reverse
// parse is tried first in emitWhile; once the condition shape and both
// sole steps match, the loop is committed to the reverse path and never
// falls through to the v4 identifier-bound path (which its bound-write
// tracking would reject anyway, the descending step being a bound
// write). A condition whose putative bound has no descending step is
// not the admitted shape and keeps the existing paths unchanged.
// -----------------------------------------------------------------------------

namespace {

std::optional<std::uint32_t> snapshotBindingOf(const SemaResult& sema,
                                               std::uint32_t nodeId) {
    const auto binding = sema.resolvedBindings.find(nodeId);
    if (binding == sema.resolvedBindings.end()) return std::nullopt;
    return binding->second;
}

// Leaf identifier bindings/names of a declarator-id or assignment-target
// pattern (ArrayPattern/ObjectPattern/AssignmentPattern/RestElement,
// recursed leaf by leaf like targetOk in support/core/array_refs.cpp):
// a pattern-declared or pattern-assigned for-init variable is written by
// the header exactly like a plain one, so the for-init exclusions must
// collect its leaves or a bound/base/receiver root declared or assigned
// through a pattern escapes them. Non-leaf targets (member/index) are
// not bindings and contribute nothing. Names are collected alongside
// bindings (the name fallback is fail-closed: over-exclusion only loses
// a snapshot).
void snapshotCollectPatternLeaves(
    const SemaResult& sema, const Node& target,
    std::unordered_set<std::uint32_t>& bindings,
    std::unordered_set<std::string>* names) {
    switch (target.kind) {
        case NodeKind::Identifier: {
            const auto& id = static_cast<const Identifier&>(target);
            if (const auto binding = snapshotBindingOf(sema, id.nodeId)) {
                bindings.insert(*binding);
            }
            if (names != nullptr) names->insert(id.name);
            return;
        }
        case NodeKind::ArrayPattern: {
            const auto& ap = static_cast<const ArrayPattern&>(target);
            for (const auto& el : ap.elements) {
                if (el) snapshotCollectPatternLeaves(sema, *el, bindings, names);
            }
            if (ap.rest) {
                snapshotCollectPatternLeaves(sema, *ap.rest, bindings, names);
            }
            return;
        }
        case NodeKind::ObjectPattern: {
            const auto& op = static_cast<const ObjectPattern&>(target);
            for (const auto& prop : op.properties) {
                if (prop && prop->value) {
                    snapshotCollectPatternLeaves(sema, *prop->value, bindings,
                                                 names);
                }
            }
            if (op.rest) {
                snapshotCollectPatternLeaves(sema, *op.rest, bindings, names);
            }
            return;
        }
        case NodeKind::AssignmentPattern: {
            const auto& ap = static_cast<const AssignmentPattern&>(target);
            if (ap.left) {
                snapshotCollectPatternLeaves(sema, *ap.left, bindings, names);
            }
            return;
        }
        case NodeKind::RestElement: {
            const auto& re = static_cast<const RestElement&>(target);
            if (re.argument) {
                snapshotCollectPatternLeaves(sema, *re.argument, bindings,
                                             names);
            }
            return;
        }
        default:
            return;
    }
}

// An integral literal (optionally negated), or nullopt.
std::optional<std::int64_t> snapshotConstInt(const Expr* e) {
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
        value < -1000000000.0 || value > 1000000000.0) {
        return std::nullopt;
    }
    return static_cast<std::int64_t>(value);
}

// The decomposition of an index expression into an invariant base subtree
// plus an affine counter part (`counter + offset`), or nullopt when the
// shape is not of that form. The plain counter forms (`counter`,
// `counter + const`, `const + counter`, `counter - const`) decompose with
// `hasBase == false`, exactly the shapes the v1/v2 proof admitted. The
// invariant-base forms (`base + counter`, `counter + base`, with additive
// integral constants on the counter side in either association) decompose
// with the base subtree the pointer folds in: the emitted snapshot pointer
// is `receiver.data() + base`, so a site's effective index is
// `counter + offset` into that pointer - the same offset machinery, the
// same min/max range, no plan-state change. Shapes that cannot fold
// (`counter * K + base` with K != 1, `base - counter`, `counter - base`,
// the counter under any other operator, the counter twice) decompose to
// nullopt and keep the checked accessors. The dispatch twin in
// typed-arrays/codegen_methods.cpp (`snapshotAffineOffset` there) does NOT
// yet reproduce this decomposition - see the plan-lambda comments; until
// it learns the base form, base-form sites fail the dispatch shape test
// and keep the checked accessors (fail-closed), and the mirror below must
// also spell the counter part, not the full index text, as the subscript
// into a base-folded pointer.
struct SnapshotIndexForm {
    std::int64_t offset = 0;    // counter side == counter + offset
    const Expr* base = nullptr; // invariant subtree, when hasBase
    bool hasBase = false;
};

namespace {

struct SnapshotDecomp {
    bool hasCounter = false;
    std::int64_t offset = 0;
    const Expr* base = nullptr;
    bool hasBase = false;
};

std::optional<SnapshotDecomp> snapshotDecompose(
    const Expr* e, const SemaResult& sema, std::uint32_t counterBinding) {
    if (!e) return std::nullopt;
    switch (e->kind) {
        case NodeKind::Identifier: {
            const auto binding = snapshotBindingOf(sema, e->nodeId);
            if (binding && *binding == counterBinding) {
                return SnapshotDecomp{true, 0, nullptr, false};
            }
            return SnapshotDecomp{false, 0, e, true};
        }
        case NodeKind::NumberLiteral:
            return SnapshotDecomp{false, 0, e, true};
        case NodeKind::UnaryExpr: {
            const auto& unary = static_cast<const UnaryExpr&>(*e);
            const auto inner = snapshotDecompose(unary.operand.get(), sema,
                                                  counterBinding);
            if (!inner || inner->hasCounter) return std::nullopt;
            return SnapshotDecomp{false, 0, e, true};
        }
        case NodeKind::MemberExpr: {
            const auto& member = static_cast<const MemberExpr&>(*e);
            const auto inner = snapshotDecompose(member.object.get(), sema,
                                                  counterBinding);
            if (!inner || inner->hasCounter) return std::nullopt;
            return SnapshotDecomp{false, 0, e, true};
        }
        case NodeKind::IndexExpr: {
            const auto& index = static_cast<const IndexExpr&>(*e);
            const auto object = snapshotDecompose(index.object.get(), sema,
                                                  counterBinding);
            const auto indexer = snapshotDecompose(index.index.get(), sema,
                                                   counterBinding);
            if (!object || !indexer || object->hasCounter ||
                indexer->hasCounter) {
                return std::nullopt;
            }
            return SnapshotDecomp{false, 0, e, true};
        }
        case NodeKind::CallExpr: {
            const auto& call = static_cast<const CallExpr&>(*e);
            const auto callee = snapshotDecompose(call.callee.get(), sema,
                                                  counterBinding);
            if (!callee || callee->hasCounter) return std::nullopt;
            for (const auto& arg : call.arguments) {
                const auto decomposed =
                    snapshotDecompose(arg.get(), sema, counterBinding);
                if (!decomposed || decomposed->hasCounter) {
                    return std::nullopt;
                }
            }
            return SnapshotDecomp{false, 0, e, true};
        }
        case NodeKind::BinaryExpr:
            break;
        default:
            return std::nullopt;
    }
    const auto& binary = static_cast<const BinaryExpr&>(*e);
    const auto left = snapshotDecompose(binary.left.get(), sema,
                                        counterBinding);
    const auto right = snapshotDecompose(binary.right.get(), sema,
                                         counterBinding);
    if (!left || !right) return std::nullopt;
    if (binary.op != BinaryOp::Add && binary.op != BinaryOp::Subtract) {
        // `counter * K` (a stride the pointer fold cannot spell) and every
        // other operator over the counter reject.
        if (left->hasCounter || right->hasCounter) return std::nullopt;
        return SnapshotDecomp{false, 0, e, true};
    }
    if (left->hasCounter && right->hasCounter) return std::nullopt;
    if (binary.op == BinaryOp::Add) {
        if (left->hasCounter && !right->hasCounter) {
            if (const auto c = snapshotConstInt(binary.right.get())) {
                return SnapshotDecomp{true, left->offset + *c, left->base,
                                      left->hasBase};
            }
            if (!left->hasBase) {
                return SnapshotDecomp{true, left->offset,
                                      binary.right.get(), true};
            }
            return std::nullopt;  // a second base chunk after the counter
        }
        if (right->hasCounter && !left->hasCounter) {
            if (const auto c = snapshotConstInt(binary.left.get())) {
                return SnapshotDecomp{true, right->offset + *c, right->base,
                                      right->hasBase};
            }
            if (!right->hasBase) {
                return SnapshotDecomp{true, right->offset,
                                      binary.left.get(), true};
            }
            return std::nullopt;
        }
        return SnapshotDecomp{false, 0, e, true};
    }
    // Subtract: `counter - const` keeps the plain offset; `counter - base`
    // and the descending `base - counter` reject in v1.
    if (left->hasCounter && !right->hasCounter) {
        if (const auto c = snapshotConstInt(binary.right.get())) {
            return SnapshotDecomp{true, left->offset - *c, left->base,
                                  left->hasBase};
        }
        return std::nullopt;
    }
    if (!left->hasCounter && right->hasCounter) return std::nullopt;
    return SnapshotDecomp{false, 0, e, true};
}

}  // namespace

std::optional<SnapshotIndexForm> snapshotIndexForm(
    const Expr* e, const SemaResult& sema, std::uint32_t counterBinding) {
    const auto decomposed = snapshotDecompose(e, sema, counterBinding);
    if (!decomposed || !decomposed->hasCounter) return std::nullopt;
    return SnapshotIndexForm{decomposed->offset, decomposed->base,
                             decomposed->hasBase};
}

// Structural equality of two base subtrees (kinds, operators, literal
// values, identifier bindings). Unknown node kinds never compare equal, so
// a site whose base this cannot model rejects the plan (fail-closed).
bool snapshotExprEqual(const Expr* a, const Expr* b, const SemaResult& sema) {
    if (a == nullptr || b == nullptr) return a == b;
    if (a->kind != b->kind) return false;
    switch (a->kind) {
        case NodeKind::Identifier: {
            const auto left = snapshotBindingOf(sema, a->nodeId);
            const auto right = snapshotBindingOf(sema, b->nodeId);
            return left && right && *left == *right;
        }
        case NodeKind::NumberLiteral:
            return static_cast<const NumberLiteral&>(*a).value ==
                   static_cast<const NumberLiteral&>(*b).value;
        case NodeKind::UnaryExpr: {
            const auto& left = static_cast<const UnaryExpr&>(*a);
            const auto& right = static_cast<const UnaryExpr&>(*b);
            return left.op == right.op &&
                   snapshotExprEqual(left.operand.get(),
                                     right.operand.get(), sema);
        }
        case NodeKind::BinaryExpr: {
            const auto& left = static_cast<const BinaryExpr&>(*a);
            const auto& right = static_cast<const BinaryExpr&>(*b);
            return left.op == right.op &&
                   snapshotExprEqual(left.left.get(), right.left.get(),
                                     sema) &&
                   snapshotExprEqual(left.right.get(), right.right.get(),
                                     sema);
        }
        case NodeKind::MemberExpr: {
            const auto& left = static_cast<const MemberExpr&>(*a);
            const auto& right = static_cast<const MemberExpr&>(*b);
            return left.optional == right.optional &&
                   left.property == right.property &&
                   snapshotExprEqual(left.object.get(), right.object.get(),
                                     sema);
        }
        case NodeKind::IndexExpr: {
            const auto& left = static_cast<const IndexExpr&>(*a);
            const auto& right = static_cast<const IndexExpr&>(*b);
            return left.optional == right.optional &&
                   snapshotExprEqual(left.object.get(), right.object.get(),
                                     sema) &&
                   snapshotExprEqual(left.index.get(), right.index.get(),
                                     sema);
        }
        case NodeKind::CallExpr: {
            const auto& left = static_cast<const CallExpr&>(*a);
            const auto& right = static_cast<const CallExpr&>(*b);
            if (left.optional != right.optional ||
                left.arguments.size() != right.arguments.size() ||
                !snapshotExprEqual(left.callee.get(), right.callee.get(),
                                   sema)) {
                return false;
            }
            for (std::size_t i = 0; i < left.arguments.size(); ++i) {
                if (!snapshotExprEqual(left.arguments[i].get(),
                                       right.arguments[i].get(), sema)) {
                    return false;
                }
            }
            return true;
        }
        default:
            return false;
    }
}

// Admissibility of an invariant base subtree, evaluated once before the
// loop in place of its per-iteration site evaluations. Fail-closed: only
// finite literals, bound identifiers (never the counter, the receiver as a
// plain value, or a `for`-init binding whose C++ declaration the snapshot
// block precedes), `+`/`-`/`*` and negation over those, and the receiver's
// own `.length` read. Any call (its side effects / evaluation count would
// change), index read (a receiver element read would snapshot the pre-loop
// value; a non-receiver element could be written in the body), assignment,
// update or other operator rejects. The caller additionally requires the
// collected bindings to be unwritten in the body (the scan's tracked
// writes), the root type numeric, and no checked-int mode (`intOn()`),
// where a pre-loop evaluation could trap outside the iterations the
// original index evaluations occupied.
bool snapshotBaseAdmitted(
    const Expr* e, const SemaResult& sema, std::uint32_t counterBinding,
    std::uint32_t receiverBinding,
    const std::unordered_set<std::uint32_t>& forbiddenBindings,
    std::vector<std::uint32_t>& bindings) {
    if (!e) return false;
    switch (e->kind) {
        case NodeKind::NumberLiteral:
            return std::isfinite(
                static_cast<const NumberLiteral&>(*e).value);
        case NodeKind::Identifier: {
            const auto binding = snapshotBindingOf(sema, e->nodeId);
            if (!binding || *binding == counterBinding ||
                *binding == receiverBinding ||
                forbiddenBindings.count(*binding) != 0) {
                return false;
            }
            bindings.push_back(*binding);
            return true;
        }
        case NodeKind::UnaryExpr: {
            const auto& unary = static_cast<const UnaryExpr&>(*e);
            return (unary.op == UnaryOp::Negate ||
                    unary.op == UnaryOp::Plus) &&
                   snapshotBaseAdmitted(unary.operand.get(), sema,
                                        counterBinding, receiverBinding,
                                        forbiddenBindings, bindings);
        }
        case NodeKind::BinaryExpr: {
            const auto& binary = static_cast<const BinaryExpr&>(*e);
            return (binary.op == BinaryOp::Add ||
                    binary.op == BinaryOp::Subtract ||
                    binary.op == BinaryOp::Multiply) &&
                   snapshotBaseAdmitted(binary.left.get(), sema,
                                        counterBinding, receiverBinding,
                                        forbiddenBindings, bindings) &&
                   snapshotBaseAdmitted(binary.right.get(), sema,
                                        counterBinding, receiverBinding,
                                        forbiddenBindings, bindings);
        }
        case NodeKind::MemberExpr: {
            const auto& member = static_cast<const MemberExpr&>(*e);
            if (member.optional || member.property != "length" ||
                !member.object ||
                member.object->kind != NodeKind::Identifier) {
                return false;
            }
            const auto& id = static_cast<const Identifier&>(*member.object);
            const auto binding = snapshotBindingOf(sema, id.nodeId);
            return binding && *binding == receiverBinding;
        }
        default:
            return false;
    }
}

// Every identifier name in an admitted base subtree. Sema records no
// binding for plain assignment/update targets, so the unwritten-base
// checks also need this name-based fallback (it over-rejects same-name
// shadows - fail-closed, never unsound).
void snapshotBaseNames(const Expr* e,
                       std::unordered_set<std::string>& names) {
    if (!e) return;
    switch (e->kind) {
        case NodeKind::Identifier:
            names.insert(static_cast<const Identifier&>(*e).name);
            break;
        case NodeKind::UnaryExpr:
            snapshotBaseNames(
                static_cast<const UnaryExpr&>(*e).operand.get(), names);
            break;
        case NodeKind::BinaryExpr: {
            const auto& b = static_cast<const BinaryExpr&>(*e);
            snapshotBaseNames(b.left.get(), names);
            snapshotBaseNames(b.right.get(), names);
            break;
        }
        case NodeKind::MemberExpr:
            snapshotBaseNames(
                static_cast<const MemberExpr&>(*e).object.get(), names);
            break;
        default:
            break;
    }
}

// The counter identifier inside an affine counter expression (the condition
// side), with its offset from the plain counter.
const Identifier* snapshotCounterIn(
    const Expr* e, std::int64_t& offset) {
    if (!e) return nullptr;
    if (e->kind == NodeKind::Identifier) {
        offset = 0;
        return &static_cast<const Identifier&>(*e);
    }
    if (e->kind != NodeKind::BinaryExpr) return nullptr;
    const auto& binary = static_cast<const BinaryExpr&>(*e);
    if (binary.op == BinaryOp::Add) {
        std::int64_t left = 0;
        if (const Identifier* id = snapshotCounterIn(binary.left.get(), left)) {
            if (const auto right = snapshotConstInt(binary.right.get())) {
                offset = left + *right;
                return id;
            }
        }
        std::int64_t right = 0;
        if (const Identifier* id =
                snapshotCounterIn(binary.right.get(), right)) {
            if (const auto leftConst = snapshotConstInt(binary.left.get())) {
                offset = right + *leftConst;
                return id;
            }
        }
        return nullptr;
    }
    if (binary.op == BinaryOp::Subtract) {
        std::int64_t left = 0;
        if (const Identifier* id = snapshotCounterIn(binary.left.get(), left)) {
            if (const auto right = snapshotConstInt(binary.right.get())) {
                offset = left - *right;
                return id;
            }
        }
    }
    return nullptr;
}

// The root identifier of a member/index chain (`a.b.c`, `a[i].m`), or
// nullptr when the chain bottoms out at a non-identifier expression.
const Identifier* snapshotRootIdentifier(const Expr* e) {
    const Expr* current = e;
    while (current != nullptr &&
           (current->kind == NodeKind::MemberExpr ||
            current->kind == NodeKind::IndexExpr)) {
        current = current->kind == NodeKind::MemberExpr
                      ? static_cast<const MemberExpr&>(*current).object.get()
                      : static_cast<const IndexExpr&>(*current).object.get();
    }
    if (current == nullptr || current->kind != NodeKind::Identifier) {
        return nullptr;
    }
    return &static_cast<const Identifier&>(*current);
}

struct SnapshotCondition {
    const Identifier* counter = nullptr;
    std::uint32_t counterBinding = 0;
    std::int64_t condOffset = 0;  // counter side == counter + condOffset
    // The `.length` form's receiver; null for the literal-bound (v2) form,
    // whose receiver the body scan discovers instead.
    const Identifier* receiver = nullptr;
    std::uint32_t receiverBinding = 0;
    // v2: the bound is the exact integer `boundValue` - an integral literal
    // (`boundExpr == nullptr`, the gate spells the value) or a top-level
    // const identifier with that known value (`boundExpr` is its node and
    // the gate spells its emitted text). `boundValue` always stores the
    // STRICT bound: an inclusive (`<=`/`>=`) literal/const condition
    // (`inclusive`, literalBound only) normalizes `B` to `B + 1`, so every
    // downstream strict-bound consumer (gates, trip counts) is unchanged
    // and a const-ident gate spells the `+ 1.0` (see the emit twins). The
    // +/-1e9 admission cap (`snapshotConstInt` / the const-resolution check
    // in the parser) keeps `B + 1` exact in both int64 and double - do not
    // widen that cap past 2^53 without re-proving this normalization.
    bool literalBound = false;
    bool inclusive = false;
    std::int64_t boundValue = 0;  // STRICT bound (B + 1 when inclusive)
    const Expr* boundExpr = nullptr;
    // v4: the bound is a plain (non-const-resolution) identifier. The
    // emit functions additionally require it numeric-typed, distinct
    // from every counter and the plan's receiver, unwritten in the body
    // (the scan's bound tracking plus the caller's written-set check),
    // and gate it at loop entry (`bound <= receiver size`, plus
    // `0 <= bound` for a signed bound) exactly like the v2 literal gate.
    bool identifierBound = false;
    std::uint32_t boundBinding = 0;
};

// `counter [+ const] < bound` (or the mirrored `>` form), where the bound is
// either this receiver's own `.length` (v1), an exact integer - an
// integral literal or a top-level const identifier with a known exact
// integer value (v2, gated on `bound <= receiver size` at loop entry), or
// a plain identifier (v4, gated the same way plus `0 <= bound` when the
// bound type is signed; the emit functions require it numeric-typed and
// proven unwritten in the loop body). An inclusive test (`<=` with the
// counter left, `>=` with the bound left) is admitted ONLY for the exact
// literal/const forms, normalized to the strict bound `B + 1` in
// `boundValue` (exact under the +/-1e9 cap - see SnapshotCondition);
// inclusive `.length`/member and v4 identifier bounds reject here. Any
// other bound shape (a member read, a call, an arithmetic expression)
// never proves the index range here, so those loops keep checked reads.
std::optional<SnapshotCondition> parseSnapshotCondition(
    const Expr* condition, const SemaResult& sema,
    const std::unordered_map<std::uint32_t, double>& numericConstBindings) {
    if (!condition || condition->kind != NodeKind::BinaryExpr) {
        return std::nullopt;
    }
    const auto& binary = static_cast<const BinaryExpr&>(*condition);
    const Expr* counterSide = nullptr;
    const Expr* boundSide = nullptr;
    bool inclusive = false;
    if (binary.op == BinaryOp::LessThan) {
        counterSide = binary.left.get();
        boundSide = binary.right.get();
    } else if (binary.op == BinaryOp::LessThanEqual) {
        counterSide = binary.left.get();
        boundSide = binary.right.get();
        inclusive = true;
    } else if (binary.op == BinaryOp::GreaterThan) {
        boundSide = binary.left.get();
        counterSide = binary.right.get();
    } else if (binary.op == BinaryOp::GreaterThanEqual) {
        boundSide = binary.left.get();
        counterSide = binary.right.get();
        inclusive = true;
    } else {
        return std::nullopt;
    }
    if (!boundSide) return std::nullopt;
    SnapshotCondition out;
    out.inclusive = inclusive;
    out.counter = snapshotCounterIn(counterSide, out.condOffset);
    if (!out.counter) return std::nullopt;
    const auto counterBinding = snapshotBindingOf(sema, out.counter->nodeId);
    if (!counterBinding) return std::nullopt;
    out.counterBinding = *counterBinding;
    if (boundSide->kind == NodeKind::MemberExpr) {
        // Inclusive `.length`/member bounds are not normalized (only exact
        // literal/const bounds are) - reject before this branch can succeed.
        if (inclusive) return std::nullopt;
        const auto& length = static_cast<const MemberExpr&>(*boundSide);
        if (length.optional || length.property != "length" || !length.object ||
            length.object->kind != NodeKind::Identifier) {
            return std::nullopt;
        }
        out.receiver = &static_cast<const Identifier&>(*length.object);
        const auto receiverBinding =
            snapshotBindingOf(sema, out.receiver->nodeId);
        if (!receiverBinding) return std::nullopt;
        out.receiverBinding = *receiverBinding;
        return out;
    }
    if (const auto bound = snapshotConstInt(boundSide)) {
        out.literalBound = true;
        out.boundValue = *bound + (inclusive ? 1 : 0);  // STRICT bound
        return out;
    }
    if (boundSide->kind == NodeKind::Identifier) {
        // A top-level const identifier with a known exact integer value
        // (the `numericConstBindings_` resolution modCall uses): the same
        // exactness bar as `snapshotConstInt`.
        const auto& boundId = static_cast<const Identifier&>(*boundSide);
        const auto boundBinding = snapshotBindingOf(sema, boundId.nodeId);
        if (!boundBinding || *boundBinding == out.counterBinding) {
            return std::nullopt;
        }
        const auto value = numericConstBindings.find(*boundBinding);
        if (value != numericConstBindings.end() &&
            std::isfinite(value->second) &&
            std::trunc(value->second) == value->second &&
            value->second >= -1000000000.0 &&
            value->second <= 1000000000.0) {
            out.literalBound = true;
            out.boundValue =
                static_cast<std::int64_t>(value->second) + (inclusive ? 1 : 0);
            out.boundExpr = boundSide;
            return out;
        }
        // Inclusive v4 identifier bounds are not normalized - reject before
        // this branch can succeed (the const-ident branch above passes, as
        // it sets literalBound).
        if (inclusive) return std::nullopt;
        // v4: a non-const-resolution identifier bound. The emit
        // functions gate it (`bound <= receiver size`, `0 <= bound` when
        // signed) and require it unwritten in the body - the parse alone
        // proves nothing, so callers must not skip those checks.
        out.identifierBound = true;
        out.boundExpr = boundSide;
        out.boundBinding = *boundBinding;
        return out;
    }
    return std::nullopt;
}

// One snapshot condition, or a two-counter conjunction
// `counterA < boundA && counterB < boundB` (v4, `while` merge loops):
// exactly one `&&` over two strict tests for DISTINCT counters, each
// parsed by parseSnapshotCondition above (so each bound is a `.length`,
// an exact literal/const, or a v4 identifier bound). A nested or wider
// conjunction, an `||`, the same counter twice, or an identifier bound
// naming either counter rejects - fail-closed. The caller still proves
// each counter's sole statement-level increment and each identifier
// bound's invariance; this helper only splits the condition.
std::optional<std::vector<SnapshotCondition>> parseSnapshotConditions(
    const Expr* condition, const SemaResult& sema,
    const std::unordered_map<std::uint32_t, double>& numericConstBindings) {
    if (!condition) return std::nullopt;
    if (condition->kind == NodeKind::LogicalExpr) {
        const auto& logical = static_cast<const LogicalExpr&>(*condition);
        if (logical.op != LogicalOp::And || !logical.left || !logical.right) {
            return std::nullopt;
        }
        auto first = parseSnapshotCondition(logical.left.get(), sema,
                                            numericConstBindings);
        auto second = parseSnapshotCondition(logical.right.get(), sema,
                                             numericConstBindings);
        if (!first || !second) return std::nullopt;
        if (first->counterBinding == second->counterBinding) {
            return std::nullopt;
        }
        for (const SnapshotCondition* each : {&*first, &*second}) {
            if (each->identifierBound &&
                (each->boundBinding == first->counterBinding ||
                 each->boundBinding == second->counterBinding)) {
                return std::nullopt;
            }
        }
        return std::vector<SnapshotCondition>{*first, *second};
    }
    auto single = parseSnapshotCondition(condition, sema,
                                         numericConstBindings);
    if (!single) return std::nullopt;
    return std::vector<SnapshotCondition>{*single};
}

// The reverse dual-counter condition: `up < down` or the mirrored
// `down > up`, both sides PLAIN identifiers (no offsets - the gate
// arithmetic below assumes the bare counters), strict only, with
// distinct resolved bindings AND distinct names. `.length`/literal
// bounds and `&&`/`||` conjunctions never parse here (the existing
// v1-v4 paths own those shapes). The caller additionally proves each
// counter's sole directional step and numeric type; this helper only
// splits the condition.
struct SnapshotReverseCondition {
    const Identifier* up = nullptr;
    std::uint32_t upBinding = 0;
    const Identifier* down = nullptr;
    std::uint32_t downBinding = 0;
};

std::optional<SnapshotReverseCondition> parseSnapshotReverseCondition(
    const Expr* condition, const SemaResult& sema) {
    if (!condition || condition->kind != NodeKind::BinaryExpr) {
        return std::nullopt;
    }
    const auto& binary = static_cast<const BinaryExpr&>(*condition);
    const Expr* upSide = nullptr;
    const Expr* downSide = nullptr;
    if (binary.op == BinaryOp::LessThan) {
        upSide = binary.left.get();
        downSide = binary.right.get();
    } else if (binary.op == BinaryOp::GreaterThan) {
        downSide = binary.left.get();
        upSide = binary.right.get();
    } else {
        return std::nullopt;
    }
    if (!upSide || !downSide ||
        upSide->kind != NodeKind::Identifier ||
        downSide->kind != NodeKind::Identifier) {
        return std::nullopt;
    }
    const auto& upId = static_cast<const Identifier&>(*upSide);
    const auto& downId = static_cast<const Identifier&>(*downSide);
    if (upId.name == downId.name) return std::nullopt;
    const auto upBinding = snapshotBindingOf(sema, upId.nodeId);
    const auto downBinding = snapshotBindingOf(sema, downId.nodeId);
    if (!upBinding || !downBinding || *upBinding == *downBinding) {
        return std::nullopt;
    }
    return SnapshotReverseCondition{&upId, *upBinding, &downId,
                                     *downBinding};
}

// The receiver identity key shared with the dispatch mirrors
// (src/std/string/codegen.cpp, typed-arrays/codegen_methods.cpp): root sema
// binding + member path. A chain through anything but plain non-optional
// members over an identifier root has no key and never matches.
std::optional<std::string> stringSnapshotKeyOf(const SemaResult& sema,
                                               const Expr& receiver) {
    std::vector<std::string> path;
    const Expr* current = &receiver;
    while (current != nullptr && current->kind == NodeKind::MemberExpr) {
        const auto& member = static_cast<const MemberExpr&>(*current);
        if (member.optional || !member.object) return std::nullopt;
        path.push_back(member.property);
        current = member.object.get();
    }
    if (current == nullptr || current->kind != NodeKind::Identifier) {
        return std::nullopt;
    }
    const auto binding = snapshotBindingOf(sema, current->nodeId);
    if (!binding) return std::nullopt;
    std::string key = std::to_string(*binding);
    for (auto it = path.rbegin(); it != path.rend(); ++it) {
        key += ".";
        key += *it;
    }
    return key;
}

// Every member link of a string receiver chain must be a plain data field
// (the memberAllowed bar): binding the receiver once as a reference must
// not run a getter, and the field must be the storage the data pointer
// will name for the whole loop.
bool stringReceiverChainPlain(const Expr* e, const SemaResult& sema) {
    const Expr* current = e;
    while (current && current->kind == NodeKind::MemberExpr) {
        const auto& member = static_cast<const MemberExpr&>(*current);
        if (member.optional || !member.object) return false;
        const Type* objectType = sema.typeOf(member.object->nodeId);
        if (objectType == nullptr) return false;
        Type base = *objectType;
        if (base.isLiteral()) base = base.literalBaseType();
        if (base.isUnknown() || base.isError() || base.isNullish() ||
            base.isNullable() || base.isUnion()) {
            return false;
        }
        base = detail::stripNullish(base);
        if (base.isNullable() || base.isUnion()) return false;
        bool plain = false;
        if (const detail::ClassModel* cm = detail::classModelOf(base)) {
            if (!detail::findClassAccessor(*cm, member.property, true) &&
                !detail::findClassAccessor(*cm, member.property, false)) {
                const detail::ClassMemberModel* field =
                    detail::findClassMemberChain(*cm, member.property, nullptr);
                plain = field != nullptr && !field->isMethod &&
                        !field->isStatic && !field->isWeak &&
                        !field->isGetter && !field->accessor;
            }
        } else if (const detail::ObjectModel* om =
                       detail::objectModelOf(base)) {
            // No `objectModelUsed` requirement here (unlike the snapshot
            // scan's general member bar): a structural object shape's
            // fields are plain data by construction - no accessor or
            // method can exist on the shape - so reading this link once
            // for the snapshot reference is the same direct field access
            // the per-iteration read spells. The scan below still rejects
            // every write through the root and every non-whitelisted call.
            if (!om->isInterface &&
                detail::ModelRegistry::get().objectUsable(om->label)) {
                const detail::ObjectFieldModel* field =
                    detail::findObjectField(*om, member.property);
                plain = field != nullptr && !field->isMethod &&
                        !field->optional;
            }
        }
        if (!plain) return false;
        current = member.object.get();
    }
    return current && current->kind == NodeKind::Identifier;
}

struct StringSnapshotCondition {
    const Identifier* counter = nullptr;
    std::uint32_t counterBinding = 0;
    std::int64_t condOffset = 0;
    enum class BoundKind { ReceiverLength, IdentifierBound, LiteralBound };
    BoundKind boundKind = BoundKind::ReceiverLength;
    const Expr* receiver = nullptr;    // ReceiverLength: bound receiver expr
    const Expr* boundExpr = nullptr;   // IdentifierBound / const-literal node
    std::uint32_t boundBinding = 0;    // IdentifierBound
    // LiteralBound only: an inclusive (`<=`/`>=`) condition, normalized so
    // `boundValue` stores the STRICT bound (`B + 1`); see the array twin.
    // Exact under the +/-1e9 admission cap in int64 and double.
    bool inclusive = false;
    std::int64_t boundValue = 0;       // LiteralBound (STRICT bound)
};

// The string analogue of parseSnapshotCondition: `counter [+ const] < bound`
// (or the mirrored strict form) where the bound is the receiver's own
// `.length` (any plain member path), a plain identifier (admitted behind
// the entry gate `bound <= receiver.size()`, plus `0 <= bound` for a
// signed/number bound; the emit twins additionally require it
// numeric-typed and proven unwritten in the loop body - see the array
// v4 twin), or an exact integer literal / numeric const (admitted
// behind `bound <= size`). An inclusive test (`<=` counter-left, `>=`
// bound-left) is admitted ONLY for the exact literal/const forms,
// normalized to the strict bound `B + 1` in `boundValue` (exact under the
// +/-1e9 cap - see SnapshotCondition); inclusive `.length`/member and
// identifier bounds reject here. Every other bound shape never proves the
// range here.
std::optional<StringSnapshotCondition> parseStringSnapshotCondition(
    const Expr* condition, const SemaResult& sema,
    const std::unordered_map<std::uint32_t, double>& numericConstBindings) {
    if (!condition || condition->kind != NodeKind::BinaryExpr) {
        return std::nullopt;
    }
    const auto& binary = static_cast<const BinaryExpr&>(*condition);
    const Expr* counterSide = nullptr;
    const Expr* boundSide = nullptr;
    bool inclusive = false;
    if (binary.op == BinaryOp::LessThan) {
        counterSide = binary.left.get();
        boundSide = binary.right.get();
    } else if (binary.op == BinaryOp::LessThanEqual) {
        counterSide = binary.left.get();
        boundSide = binary.right.get();
        inclusive = true;
    } else if (binary.op == BinaryOp::GreaterThan) {
        boundSide = binary.left.get();
        counterSide = binary.right.get();
    } else if (binary.op == BinaryOp::GreaterThanEqual) {
        boundSide = binary.left.get();
        counterSide = binary.right.get();
        inclusive = true;
    } else {
        return std::nullopt;
    }
    if (!boundSide) return std::nullopt;
    StringSnapshotCondition out;
    out.inclusive = inclusive;
    out.counter = snapshotCounterIn(counterSide, out.condOffset);
    if (!out.counter) return std::nullopt;
    const auto counterBinding = snapshotBindingOf(sema, out.counter->nodeId);
    if (!counterBinding) return std::nullopt;
    out.counterBinding = *counterBinding;
    if (boundSide->kind == NodeKind::MemberExpr) {
        // Inclusive `.length`/member bounds are not normalized (only exact
        // literal/const bounds are) - reject before this branch can succeed.
        if (inclusive) return std::nullopt;
        const auto& length = static_cast<const MemberExpr&>(*boundSide);
        if (length.optional || length.property != "length" || !length.object) {
            return std::nullopt;
        }
        std::uint32_t rootBinding = 0;
        const Identifier* root = snapshotRootIdentifier(length.object.get());
        if (root == nullptr ||
            !snapshotBindingOf(sema, root->nodeId).has_value() ||
            !stringSnapshotKeyOf(sema, *length.object.get()).has_value()) {
            return std::nullopt;
        }
        (void)rootBinding;
        out.boundKind = StringSnapshotCondition::BoundKind::ReceiverLength;
        out.receiver = length.object.get();
        return out;
    }
    if (const auto bound = snapshotConstInt(boundSide)) {
        out.boundKind = StringSnapshotCondition::BoundKind::LiteralBound;
        out.boundValue = *bound + (inclusive ? 1 : 0);  // STRICT bound
        return out;
    }
    if (boundSide->kind == NodeKind::Identifier) {
        const auto& boundId = static_cast<const Identifier&>(*boundSide);
        const auto boundBinding = snapshotBindingOf(sema, boundId.nodeId);
        if (!boundBinding || *boundBinding == out.counterBinding) {
            return std::nullopt;
        }
        const auto value = numericConstBindings.find(*boundBinding);
        if (value != numericConstBindings.end() &&
            std::isfinite(value->second) &&
            std::trunc(value->second) == value->second &&
            value->second >= -1000000000.0 &&
            value->second <= 1000000000.0) {
            out.boundKind = StringSnapshotCondition::BoundKind::LiteralBound;
            out.boundValue =
                static_cast<std::int64_t>(value->second) + (inclusive ? 1 : 0);
            out.boundExpr = boundSide;
            return out;
        }
        // Inclusive identifier bounds are not normalized - reject before
        // this branch can succeed (the const-ident branch above passes, as
        // it sets LiteralBound).
        if (inclusive) return std::nullopt;
        out.boundKind = StringSnapshotCondition::BoundKind::IdentifierBound;
        out.boundExpr = boundSide;
        out.boundBinding = *boundBinding;
        return out;
    }
    return std::nullopt;
}

// Leaf-purity scan for the identifier-call admission in ArraySnapshotScan
// below (the spectral-norm `A(j, i)` shape): a unit function whose body
// passes this scan cannot resize or rebind the snapshot receiver, write
// the loop counter, or otherwise move the buffer the snapshot pointer
// names, so a call to it inside a snapshot loop keeps the raw-pointer
// proof. The scan is deliberately stricter than the snapshot proof needs
// (fail-closed): the body may only read its own parameters, its own
// locals and numeric module consts (immutable, so their values cannot
// change under the call); write only its parameters (never `ref`, never
// with defaults, never rest or destructured) and its locals; touch no
// member or index expression at all except an unbound `Math.*` call root;
// nest no function, arrow, class or enum; and call nothing except unbound
// `Math.*` members and the unshadowed `parseTo` scalar-conversion builtin
// on a single numeric argument (the conversion the spectral-norm kernel
// applies to its integer denominator - a pure runtime cast that cannot
// observe or mutate the receiver, and whose object-coercion forms stay
// out because the argument must be numeric-typed). Everything else -
// other globals read or written, `this`, member/index reads (getters,
// `.length`, element reads), spreads, weak handles, `throw`,
// `for-of`/`for-in` and `catch` bindings - rejects. Parameter bindings
// are the `Parameter` node ids and local bindings the declarator node
// ids, the declNodeId scheme sema publishes in `resolvedBindings` (the
// same scheme the snapshot scan reads). Sema's own `FunctionEffects`
// purity summary is not reused here: its builtin whitelist omits
// `parseTo`, so it already rejects the motivating kernel.
class PureLeafFunctionScan final : public StructuralWalk {
public:
    PureLeafFunctionScan(
        const FunctionDeclaration& decl, const SemaResult& sema,
        const std::unordered_map<std::uint32_t, double>& numericConsts,
        std::function<bool(const std::string&)> hasValueBinding,
        std::function<bool(const std::string&)> unshadowedName)
        : sema_(sema),
          numericConsts_(numericConsts),
          hasValueBinding_(std::move(hasValueBinding)),
          unshadowedName_(std::move(unshadowedName)) {
        if (decl.isAsync || !decl.body || !decl.typeParams.empty()) {
            reject = true;
            return;
        }
        for (const auto& param : decl.params) {
            if (!param || param->isRef || param->isRest ||
                param->defaultValue || !param->name ||
                param->name->kind != NodeKind::Identifier) {
                reject = true;
                return;
            }
            paramBindings_.insert(param->nodeId);
        }
    }

    bool reject = false;

    void run(const FunctionDeclaration& decl) {
        if (!reject && decl.body) walk(*decl.body);
    }

protected:
    bool onNode(const Node& node) override {
        if (reject) return true;
        switch (node.kind) {
            case NodeKind::ArrowFunction:
            case NodeKind::FunctionDeclaration:
            case NodeKind::ClassDeclaration:
            case NodeKind::EnumDeclaration:
            case NodeKind::AwaitExpr:
            case NodeKind::NewExpr:
            case NodeKind::TemplateLiteral:
            case NodeKind::AsExpr:
            case NodeKind::NonNullExpr:
            case NodeKind::ArrayPattern:
            case NodeKind::ObjectPattern:
            case NodeKind::ThisExpr:
            case NodeKind::IndexExpr:
            case NodeKind::ThrowStatement:
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement:
            case NodeKind::SpreadElement:
            case NodeKind::WeakExpr:
                reject = true;
                return true;
            case NodeKind::UnaryExpr:
                if (static_cast<const UnaryExpr&>(node).op ==
                    UnaryOp::Delete) {
                    reject = true;
                    return true;
                }
                break;
            case NodeKind::MemberExpr: {
                const auto& member = static_cast<const MemberExpr&>(node);
                if (member.optional || !isMathRoot(member.object.get())) {
                    reject = true;
                    return true;
                }
                break;
            }
            case NodeKind::CallExpr: {
                const auto& call = static_cast<const CallExpr&>(node);
                if (!mathCallAllowed(call) && !parseToAllowed(call)) {
                    reject = true;
                    return true;
                }
                break;
            }
            case NodeKind::AssignmentExpr: {
                const auto& assignment =
                    static_cast<const AssignmentExpr&>(node);
                if (!assignment.target ||
                    assignment.target->kind != NodeKind::Identifier) {
                    reject = true;
                    return true;
                }
                break;
            }
            case NodeKind::UpdateExpr: {
                const auto& update = static_cast<const UpdateExpr&>(node);
                if (!update.operand ||
                    update.operand->kind != NodeKind::Identifier) {
                    reject = true;
                    return true;
                }
                break;
            }
            default:
                break;
        }
        return false;
    }

    void readIdentifier(const Identifier& id) override {
        if (reject) return;
        const auto binding = snapshotBindingOf(sema_, id.nodeId);
        if (!binding) {
            // Only the two admitted call roots read unbound: the `Math`
            // namespace and the `parseTo` builtin (admission itself is
            // decided at the CallExpr node).
            if ((id.name == "Math" && isMathRoot(&id)) ||
                (id.name == "parseTo" && unshadowedName_ &&
                 unshadowedName_("parseTo"))) {
                return;
            }
            reject = true;
            return;
        }
        if (paramBindings_.count(*binding) != 0 ||
            localBindings_.count(*binding) != 0 ||
            numericConsts_.count(*binding) != 0) {
            return;
        }
        reject = true;
    }

    void writeIdentifier(const Identifier& id) override {
        if (reject) return;
        const auto binding = snapshotBindingOf(sema_, id.nodeId);
        if (!binding || (paramBindings_.count(*binding) == 0 &&
                         localBindings_.count(*binding) == 0)) {
            reject = true;
        }
    }

    void boundDeclarator(const VariableDeclarator& declaration) override {
        if (reject) return;
        if (!declaration.id ||
            declaration.id->kind != NodeKind::Identifier) {
            reject = true;
            return;
        }
        localBindings_.insert(declaration.nodeId);
        localNames_.insert(
            static_cast<const Identifier&>(*declaration.id).name);
    }

    void bindNames(const std::vector<std::string>& names, bool) override {
        // Declarator and for-header names arrive here after their
        // boundDeclarator recorded them; anything else (a catch binding)
        // is outside the admitted subset. Actual uses are binding-checked
        // in read/writeIdentifier either way.
        for (const std::string& name : names) {
            if (localNames_.count(name) == 0) reject = true;
        }
    }

    void enterFrame(const Node&, const ParamList*) override {
        reject = true;
    }
    void leaveFrame() override {}

private:
    bool isMathRoot(const Expr* e) const {
        if (!e || e->kind != NodeKind::Identifier) return false;
        const auto& id = static_cast<const Identifier&>(*e);
        return id.name == "Math" &&
               !snapshotBindingOf(sema_, id.nodeId) &&
               (!hasValueBinding_ || !hasValueBinding_("Math"));
    }

    bool mathCallAllowed(const CallExpr& call) const {
        if (call.optional || !call.callee ||
            call.callee->kind != NodeKind::MemberExpr) {
            return false;
        }
        const auto& member = static_cast<const MemberExpr&>(*call.callee);
        return !member.optional && isMathRoot(member.object.get());
    }

    // The unshadowed `parseTo` builtin on one numeric argument: the
    // scalar-conversion call the spectral-norm kernel uses
    // (`1.0 / parseTo<f64>(den)`).
    bool parseToAllowed(const CallExpr& call) const {
        if (call.optional || !call.callee ||
            call.callee->kind != NodeKind::Identifier ||
            call.arguments.size() != 1 || !call.arguments.front() ||
            call.arguments.front()->kind == NodeKind::SpreadElement) {
            return false;
        }
        const auto& id = static_cast<const Identifier&>(*call.callee);
        if (id.name != "parseTo" ||
            snapshotBindingOf(sema_, id.nodeId) ||
            (unshadowedName_ && !unshadowedName_("parseTo"))) {
            return false;
        }
        const Type* argType = sema_.typeOf(call.arguments.front()->nodeId);
        if (argType == nullptr) return false;
        Type base = *argType;
        if (base.isLiteral()) base = base.literalBaseType();
        return base.kind == TypeKind::F64 ||
               base.kind == TypeKind::Native;
    }

    const SemaResult& sema_;
    const std::unordered_map<std::uint32_t, double>& numericConsts_;
    std::function<bool(const std::string&)> hasValueBinding_;
    std::function<bool(const std::string&)> unshadowedName_;
    std::unordered_set<std::uint32_t> paramBindings_;
    std::unordered_set<std::uint32_t> localBindings_;
    std::unordered_set<std::string> localNames_;
};

struct ArraySnapshotPlan {
    std::string dataName;
    std::string gateName;   // empty: start proven (for-init literal)
    std::string gateText;   // the entry-flag initializer when gated
    std::string receiverText;
    std::string elemCpp;
    std::uint32_t receiverBinding = 0;
    std::uint32_t counterBinding = 0;
    std::int64_t minOffset = 0;
    std::int64_t maxOffset = 0;
    bool hasWrite = false;
    // Invariant-base form (v3): the pointer folds `baseText` in and the
    // gate (always present for a base plan) guards its formation, so
    // minOffset/maxOffset keep their plain meaning over the counter part.
    bool hasBase = false;
    std::string baseText;
    // Exact-reduction pragma eligibility (#29b): the sum-shape scan below
    // plus the whole-program exact-contents proof (see
    // snapshotExactReductionProven) - only ever set with both in hand.
    bool exactReduction = false;
    // Intrinsics eligibility (#30): a literal/const trip bound and the
    // counter spelling, for the guarded prefetch/unroll spellings at the
    // loop emission sites.
    bool literalBound = false;
    std::int64_t boundValue = 0;
    std::string counterText;
    // Volatile-refresh fallback (see the section header): gateName is
    // always set and gateText is the per-iteration refresh expression
    // (snapshotVolatileGateText), never an entry-only flag. The pointer
    // and gate are mutable and reassigned at the top of every iteration.
    bool volatileRefresh = false;
    // Reverse dual-counter form (while only): when set, sites indexed
    // plainly by `counterBinding2` over [minOffset2, maxOffset2] share
    // this plan's pointer/gate. Defaults keep every other caller off.
    bool hasSecondCounter = false;
    std::uint32_t counterBinding2 = 0;
    std::int64_t minOffset2 = 0;
    std::int64_t maxOffset2 = 0;
};

// The per-iteration gate for a volatile plan, spelled in double (the
// entry gates' convention) so a huge native-int counter/base cannot
// overflow an integer check: the counter must be a non-negative
// integer, every admitted offset `counter + minOffset ..
// counter + maxOffset` must lie inside the CURRENT receiver size, and
// a folded base must itself be in range (so forming
// `data() + base` stays within/at one-past-the-end) with the combined
// `base + counter + offset` range inside the current size. Any callee
// misbehavior between iterations (resize, rebind, counter/bound/base
// corruption) at worst falsifies this gate, keeping the checked forms
// and their panics bit-for-bit.
std::string snapshotVolatileGateText(const std::string& counterText,
                                     bool counterNumber,
                                     const std::string& receiverText,
                                     std::int64_t minOffset,
                                     std::int64_t maxOffset, bool hasBase,
                                     const std::string& baseText,
                                     bool baseNumber) {
    std::string gate = counterNumber
                           ? "(" + counterText + " >= 0.0 && " + counterText +
                                 " == std::trunc(" + counterText + "))"
                           : "(" + counterText + " >= 0)";
    // Null-receiver guard: receiverText names the handle variable (the
    // mapIdent/moduleRef text both twins store in the plan), and a callee
    // may have nulled it through a ref parameter between iterations.
    // The size spelling must not dereference it, and the gate must
    // falsify outright - the size-0 fallback alone could still pass
    // for a negative condition offset (`counter + maxOffset < 0`).
    gate = "(" + receiverText + " != nullptr) && " + gate;
    const std::string sizeText =
        "static_cast<double>((" + receiverText + " ? (*" + receiverText +
        ").size() : 0))";
    gate += " && (static_cast<double>(" + counterText + ") + (" +
            std::to_string(minOffset) + ") >= 0.0";
    gate += " && static_cast<double>(" + counterText + ") + (" +
            std::to_string(maxOffset) + ") < " + sizeText + ")";
    if (hasBase) {
        const std::string baseDouble =
            "static_cast<double>((" + baseText + "))";
        gate += " && (" + baseDouble + " >= 0.0 && " + baseDouble +
                " <= " + sizeText;
        if (baseNumber) {
            gate += " && " + baseDouble +
                    " == std::trunc(" + baseDouble + ")";
        }
        gate += " && " + baseDouble + " + static_cast<double>(" +
                counterText + ") + (" + std::to_string(minOffset) +
                ") >= 0.0";
        gate += " && " + baseDouble + " + static_cast<double>(" +
                counterText + ") + (" + std::to_string(maxOffset) +
                ") < " + sizeText + ")";
    }
    return gate;
}

// Every node id (and every `CallExpr`) in a subtree: the volatile scan
// below has no exit hook in StructuralWalk, so nested-loop membership,
// first-call callee membership and per-statement call sets are all
// derived from whole-subtree collections taken at the loop/call/
// statement node itself.
class SnapshotSubtreeCollector final : public StructuralWalk {
public:
    std::unordered_set<std::uint32_t> ids;
    std::vector<const CallExpr*> calls;

protected:
    bool onNode(const Node& node) override {
        ids.insert(node.nodeId);
        if (node.kind == NodeKind::CallExpr) {
            calls.push_back(static_cast<const CallExpr*>(&node));
        }
        return false;
    }
    void enterFrame(const Node&, const ParamList*) override {}
    void leaveFrame() override {}
};

// One string-receiver loop snapshot plan (worker-transfer fix 1): the
// receiver is evaluated once into `recvName` (a `const std::string&`) and
// `dataName` is its `data()` pointer, taken before the loop. `gateText` is
// empty when the loop header itself proves the range (receiver `.length`
// bound with a proven start); otherwise the entry gate also proves the
// identifier/literal bound against the receiver size.
struct StringSnapshotPlan {
    std::string dataName;
    std::string gateName;
    std::string gateText;
    std::string recvName;
    std::string receiverText;
    std::string key;
    std::uint32_t rootBinding = 0;
    std::uint32_t counterBinding = 0;
    std::int64_t minOffset = 0;
    std::int64_t maxOffset = 0;
};

// The loop-body scan behind the snapshot proof. Rejects (fail-closed) on:
// any call except a `Math.*` member call rooted at the unbound `Math`
// namespace or an identifier call the pure-leaf predicate admits (a unit
// function proven by PureLeafFunctionScan above to write neither the
// receiver nor the counter; receiver-rooted calls and calls on declared
// values could resize or alias the receiver); any `new`, `await`, closure
// or class declaration (a capture could alias the receiver); any `delete`;
// any member read/write that is not `<receiver>.length`, an unbound `Math`
// namespace read, or a plain non-static DATA field resolved through the
// class/object models (getter/setter/method/weak/optional-chain members
// execute user code or need guarded lowering, so they reject); any template
// literal (an interpolation of a class value calls user `toString`); any
// `as`/`!` expression (the structural walk does not descend into them, so
// their operand is unmodelled); any destructuring pattern; a spread of a
// member expression; a write to the receiver binding or a shadow
// declaration of either name; any counter write other than the designated
// increment (a `for-of`/`for-in` identifier or member left is a write);
// and any element write to the receiver whose index is not a
// proven-matching shape (non-matching reads are fine - they keep the
// checked accessors because the buffer cannot move while no resize call
// is admitted).
// A read whose index decomposes to an in-range counter part over a base
// other than the plan's (including a base-form read under a plain plan)
// rejects: the dispatch twin accepts in-range counter parts by shape, so
// a heterogeneous eligible site must not reach a snapshot whose gate
// proves only the plan's base. Every identifier write binding is also
// recorded (`writtenBindings`) for the invariant-base unwritten check.
class ArraySnapshotScan final : public StructuralWalk {
public:
    ArraySnapshotScan(const SemaResult& sema, std::uint32_t receiverBinding,
                      const std::string& receiverName,
                      std::uint32_t counterBinding,
                      const std::string& counterName,
                      std::int64_t minOffset, std::int64_t maxOffset,
                      std::uint32_t designatedNode,
                      std::function<bool(const std::string&)> hasValueBinding,
                      std::function<bool(const Identifier&)> pureIdentifierCall,
                      const Expr* planBase, bool planHasBase,
                      const Expr* stringReceiver = nullptr,
                      std::uint32_t boundBinding = 0,
                      const std::string& boundName = std::string(),
                      bool volatileRefresh = false,
                      std::uint32_t counterBinding2 = 0,
                      const std::string& counterName2 = std::string(),
                      std::int64_t minOffset2 = 0,
                      std::int64_t maxOffset2 = 0,
                      std::uint32_t designatedNode2 = 0,
                      std::uint32_t boundBinding2 = 0,
                      const std::string& boundName2 = std::string())
        : sema_(sema),
          receiverBinding_(receiverBinding),
          receiverName_(receiverName),
          counterBinding_(counterBinding),
          counterName_(counterName),
          minOffset_(minOffset),
          maxOffset_(maxOffset),
          designatedNode_(designatedNode),
          hasValueBinding_(std::move(hasValueBinding)),
          pureIdentifierCall_(std::move(pureIdentifierCall)),
          planBase_(planBase),
          planHasBase_(planHasBase),
          stringReceiver_(stringReceiver),
          boundBinding_(boundBinding),
          boundName_(boundName),
          volatileRefresh_(volatileRefresh),
          counterBinding2_(counterBinding2),
          counterName2_(counterName2),
          minOffset2_(minOffset2),
          maxOffset2_(maxOffset2),
          designatedNode2_(designatedNode2),
          hasSecondCounter_(counterBinding2 != 0) {}

    bool reject = false;
    // Snapshot-once mode only: the (first, walk-stopping) rejection was
    // the CallExpr `callAllowed` branch - the minimal evidence the
    // caller needs before retrying this receiver in volatile mode. The
    // volatile rerun itself re-derives every other disqualifier, so a
    // loop rejected for any additional reason still fails closed there.
    bool rejectedByCall = false;
    int counterWrites = 0;
    bool designatedSeen = false;
    bool hasMatchingRead = false;
    bool hasMatchingWrite = false;
    // Second-counter (reverse dual-counter) block; defaults-off unless
    // the caller passed a counterBinding2. Counted/recorded exactly
    // like the primary counter above.
    int counterWrites2 = 0;
    bool designatedSeen2 = false;
    bool hasMatchingRead2 = false;
    bool hasMatchingWrite2 = false;
    // Every binding written through a plain identifier (assignment/update
    // target, or an existing-variable for-of/for-in left) in the body.
    std::unordered_set<std::uint32_t> writtenBindings;
    // Names of identifier writes whose binding sema did not record (plain
    // assignment/update targets are unrecorded): the name-based fallback
    // for the invariant-base unwritten check.
    std::unordered_set<std::string> writtenNames;

protected:
    bool onNode(const Node& node) override {
        if (reject) return true;
        if (volatileRefresh_) prepareVolatileStatements(node);
        if (designatedNode_ != 0 && node.nodeId == designatedNode_) {
            designatedSeen = true;
        }
        if (hasSecondCounter_ && designatedNode2_ != 0 &&
            node.nodeId == designatedNode2_) {
            designatedSeen2 = true;
        }
        switch (node.kind) {
            case NodeKind::ArrowFunction:
            case NodeKind::FunctionDeclaration:
            case NodeKind::ClassDeclaration:
            case NodeKind::EnumDeclaration:
            case NodeKind::AwaitExpr:
            case NodeKind::NewExpr:
            // `as`/`!`: the walk never descends into these, so the operand
            // is unmodelled - reject rather than skip it. Template literals
            // reject outright (an interpolation can call user `toString`).
            // Destructuring patterns reject everywhere (declaration,
            // assignment and iteration targets alike).
            case NodeKind::TemplateLiteral:
            case NodeKind::AsExpr:
            case NodeKind::NonNullExpr:
            case NodeKind::ArrayPattern:
            case NodeKind::ObjectPattern:
                reject = true;
                return true;
            case NodeKind::UnaryExpr:
                if (static_cast<const UnaryExpr&>(node).op ==
                    UnaryOp::Delete) {
                    reject = true;
                    return true;
                }
                break;
            case NodeKind::CallExpr: {
                if (const auto offset = stringCharCodeOffset(
                        static_cast<const CallExpr&>(node));
                    offset && *offset >= minOffset_ &&
                    *offset <= maxOffset_) {
                    // String snapshots never take the volatile tier
                    // (the retry passes a null string receiver, so this
                    // is unreachable there); fail closed regardless.
                    if (volatileRefresh_) {
                        reject = true;
                        return true;
                    }
                    hasMatchingRead = true;
                }
                if (volatileRefresh_) {
                    // Calls are unrestricted, but the first one poisons
                    // every later matching site in walk order - except
                    // sites inside THIS call's callee subtree, which
                    // the generated call evaluates (its designator)
                    // before the invocation (`listeners[i](payload)`).
                    // A later call clears that exemption: its own
                    // callee sites already execute after a prior call.
                    const auto& call =
                        static_cast<const CallExpr&>(node);
                    if (!call.callee) {
                        reject = true;
                        return true;
                    }
                    if (!volatileSeenCall_) {
                        volatileSeenCall_ = true;
                        SnapshotSubtreeCollector calleeNodes;
                        calleeNodes.walk(*call.callee);
                        volatilePreCallCalleeNodes_ =
                            std::move(calleeNodes.ids);
                    } else {
                        volatilePreCallCalleeNodes_.clear();
                    }
                    break;
                }
                if (!callAllowed(static_cast<const CallExpr&>(node))) {
                    rejectedByCall = true;
                    reject = true;
                    return true;
                }
                break;
            }
            case NodeKind::SpreadElement: {
                const auto& spread =
                    static_cast<const SpreadElement&>(node);
                if (spread.argument &&
                    spread.argument->kind == NodeKind::MemberExpr) {
                    reject = true;
                    return true;
                }
                break;
            }
            case NodeKind::MemberExpr:
                if (!memberAllowed(
                        static_cast<const MemberExpr&>(node))) {
                    reject = true;
                    return true;
                }
                break;
            case NodeKind::AssignmentExpr:
                return assignmentTarget(
                    static_cast<const AssignmentExpr&>(node));
            case NodeKind::WhileStatement:
            case NodeKind::DoWhileStatement:
            case NodeKind::ForStatement:
                // Volatile: no matching site may sit inside a nested
                // loop - the per-iteration refresh runs once per OUTER
                // iteration, but a nested loop re-executes its body
                // (and any call in it) without refreshing. Collected
                // here (preorder) so descendant sites are covered.
                if (volatileRefresh_) collectNestedLoop(node);
                break;
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement: {
                if (volatileRefresh_) collectNestedLoop(node);
                // A loop binding target is a write the walk would otherwise
                // record as a read: a direct `arr[i]` target must match the
                // proven shape (and force a mutable pointer), and a
                // destructuring target may hide index writes - reject it.
                const Node* left =
                    node.kind == NodeKind::ForOfStatement
                        ? static_cast<const ForOfStatement&>(node)
                              .left.get()
                        : static_cast<const ForInStatement&>(node)
                              .left.get();
                if (left != nullptr &&
                    left->kind == NodeKind::IndexExpr) {
                    const auto& index =
                        static_cast<const IndexExpr&>(*left);
                    const Identifier* object =
                        index.object &&
                                index.object->kind == NodeKind::Identifier
                            ? &static_cast<const Identifier&>(
                                  *index.object)
                            : nullptr;
                    if (onReceiverBinding(object)) {
                        const int which =
                            index.optional ? -1 : matchingWhich(index.index.get());
                        if (which < 0) {
                            reject = true;
                            return true;
                        }
                        // A matching write after the designated increment
                        // (walk order) sees the incremented counter, which
                        // the loop condition no longer bounds - reject.
                        // The v1/v2 last-statement increment makes this
                        // unreachable there; it guards the v4 relaxed
                        // increment placement. Per counter: a site for
                        // the OTHER counter after this counter's step is
                        // admitted (its own counter is still the value
                        // the condition tested for it).
                        if ((which == 0 && designatedNode_ != 0 &&
                             designatedSeen) ||
                            (which == 1 && designatedNode2_ != 0 &&
                             designatedSeen2)) {
                            reject = true;
                            return true;
                        }
                        if (volatileRefresh_ &&
                            (volatileSiteBlocked(index.nodeId) ||
                             subtreeHasCall(index.index.get()))) {
                            reject = true;
                            return true;
                        }
                        if (which == 0) {
                            hasMatchingWrite = true;
                        } else {
                            hasMatchingWrite2 = true;
                        }
                        writeTargets_.insert(index.nodeId);
                    }
                } else if (left != nullptr &&
                           (left->kind == NodeKind::ArrayPattern ||
                            left->kind == NodeKind::ObjectPattern)) {
                    reject = true;
                    return true;
                } else if (left != nullptr &&
                           left->kind == NodeKind::Identifier) {
                    // An existing-variable left is a WRITE the walk would
                    // otherwise record as a read: writing the receiver
                    // rebinds the buffer the snapshot points into, and
                    // writing the counter breaks the proven range.
                    const auto& id =
                        static_cast<const Identifier&>(*left);
                    const auto binding =
                        snapshotBindingOf(sema_, id.nodeId);
                    if (binding) {
                        writtenBindings.insert(*binding);
                    } else {
                        writtenNames.insert(id.name);
                    }
                    if ((binding && *binding == receiverBinding_) ||
                        (!binding && id.name == receiverName_)) {
                        reject = true;
                        return true;
                    }
                    if ((binding && *binding == counterBinding_) ||
                        (!binding && id.name == counterName_)) {
                        ++counterWrites;
                    }
                    if (hasSecondCounter_ &&
                        ((binding && *binding == counterBinding2_) ||
                         (!binding && id.name == counterName2_))) {
                        ++counterWrites2;
                    }
                } else if (left != nullptr &&
                           left->kind == NodeKind::MemberExpr) {
                    // `for (obj.field of ...)` writes through the member:
                    // a receiver/counter root is a tracked write (an
                    // element-field left defers to the member check).
                    const Identifier* root =
                        snapshotRootIdentifier(static_cast<const Expr*>(left));
                    const auto binding =
                        root ? snapshotBindingOf(sema_, root->nodeId)
                             : std::nullopt;
                    const bool onReceiver =
                        root && ((binding &&
                                  *binding == receiverBinding_) ||
                                 (!binding &&
                                  root->name == receiverName_));
                    const bool onCounter =
                        root && ((binding &&
                                  *binding == counterBinding_) ||
                                 (!binding &&
                                  root->name == counterName_));
                    const bool onCounter2 =
                        hasSecondCounter_ && root &&
                        ((binding && *binding == counterBinding2_) ||
                         (!binding && root->name == counterName2_));
                    if (!passesReceiverIndex(static_cast<const Expr*>(left))) {
                        // A member-rooted write through the receiver or
                        // the second counter rejects: it is not a plain
                        // counted step. (The primary counter keeps its
                        // counted-write handling below, exactly as
                        // before; either way an extra second-counter
                        // write also fails the writes==1 acceptance.)
                        if (onReceiver || onCounter2) {
                            reject = true;
                            return true;
                        }
                        if (onCounter) ++counterWrites;
                    }
                }
                break;
            }
            case NodeKind::UpdateExpr:
                return updateTarget(static_cast<const UpdateExpr&>(node));
            case NodeKind::IndexExpr:
                return indexRead(static_cast<const IndexExpr&>(node));
            default:
                break;
        }
        return false;
    }

    void readIdentifier(const Identifier& id) override {
        if (!snapshotBindingOf(sema_, id.nodeId) &&
            (id.name == receiverName_ || id.name == counterName_ ||
             (hasSecondCounter_ && id.name == counterName2_))) {
            reject = true;
        }
    }

    void writeIdentifier(const Identifier& id) override {
        rejectBoundWrite(id);
        const auto binding = snapshotBindingOf(sema_, id.nodeId);
        if (binding) {
            writtenBindings.insert(*binding);
            if (*binding == receiverBinding_) reject = true;
            else if (*binding == counterBinding_) ++counterWrites;
            if (hasSecondCounter_ && *binding == counterBinding2_) {
                ++counterWrites2;
            }
        } else {
            // Unrecorded target (sema publishes no binding for plain
            // writes): track by name for the base-unwritten check.
            writtenNames.insert(id.name);
            if (id.name == receiverName_) {
                reject = true;
            } else if (id.name == counterName_) {
                ++counterWrites;
            }
            if (hasSecondCounter_ && id.name == counterName2_) {
                ++counterWrites2;
            }
        }
    }

    void boundDeclarator(const VariableDeclarator& declaration) override {
        if (!declaration.id) return;
        // A destructuring declarator reads through its source (member
        // reads, index reads) in ways the scan does not model - reject
        // outright (the pattern node itself rejects via onNode too).
        if (declaration.id->kind == NodeKind::ArrayPattern ||
            declaration.id->kind == NodeKind::ObjectPattern) {
            reject = true;
            return;
        }
        if (declaration.id->kind != NodeKind::Identifier) {
            return;
        }
        const auto& name =
            static_cast<const Identifier&>(*declaration.id).name;
        if (name == receiverName_ || name == counterName_ ||
            (hasSecondCounter_ && name == counterName2_) ||
            (!boundName_.empty() && name == boundName_)) {
            reject = true;
        }
    }

    void bindNames(const std::vector<std::string>& names, bool) override {
        for (const std::string& name : names) {
            if (name == receiverName_ || name == counterName_ ||
                (hasSecondCounter_ && name == counterName2_) ||
                (!boundName_.empty() && name == boundName_)) {
                reject = true;
            }
        }
    }

    void enterFrame(const Node&, const ParamList*) override {
        reject = true;
    }
    void leaveFrame() override {}

private:
    bool onReceiverBinding(const Identifier* id) const {
        if (id == nullptr) return false;
        const auto binding = snapshotBindingOf(sema_, id->nodeId);
        if (binding) return *binding == receiverBinding_;
        return id->name == receiverName_;  // unresolved same-name: treat as it
    }

    bool samePlanBase(const SnapshotIndexForm& form) const {
        if (form.hasBase != planHasBase_) return false;
        return !form.hasBase ||
               snapshotExprEqual(form.base, planBase_, sema_);
    }

    bool matchingOffset(const Expr* index) const {
        const auto form = snapshotIndexForm(index, sema_, counterBinding_);
        return form && form->offset >= minOffset_ &&
               form->offset <= maxOffset_ && samePlanBase(*form);
    }

    // An in-range counter part over a base other than the plan's: the
    // dispatch shape test would accept this site for the plan's pointer,
    // whose gate proves only the plan's base - so the plan rejects.
    bool heteroOffset(const Expr* index) const {
        const auto form = snapshotIndexForm(index, sema_, counterBinding_);
        return form && form->offset >= minOffset_ &&
               form->offset <= maxOffset_ && !samePlanBase(*form);
    }

    // Second-counter matching (reverse dual-counter plans only): plain
    // forms only (no base - a reverse plan folds no base into its
    // pointer), offset inside the second counter's proven range.
    bool matchingOffset2(const Expr* index) const {
        if (!hasSecondCounter_) return false;
        const auto form = snapshotIndexForm(index, sema_, counterBinding2_);
        return form && !form->hasBase && form->offset >= minOffset2_ &&
               form->offset <= maxOffset2_;
    }

    // In-range base-form for the second counter: hetero for a plain
    // reverse plan exactly like heteroOffset for the primary counter.
    bool heteroOffset2(const Expr* index) const {
        if (!hasSecondCounter_) return false;
        const auto form = snapshotIndexForm(index, sema_, counterBinding2_);
        return form && form->offset >= minOffset2_ &&
               form->offset <= maxOffset2_ && form->hasBase;
    }

    // Which counter a site matches: 0 = primary (existing logic,
    // invariant base included), 1 = second counter (plain only),
    // -1 = neither. Primary is tried first; a plain primary site
    // contains no second counter and vice versa, so the order only
    // matters for mixed forms, which match neither (both decompose
    // with a base) and are rejected by heteroEither below.
    int matchingWhich(const Expr* index) const {
        if (matchingOffset(index)) return 0;
        if (matchingOffset2(index)) return 1;
        return -1;
    }

    bool heteroEither(const Expr* index) const {
        return heteroOffset(index) || heteroOffset2(index);
    }

    // True when the member/index chain rooted at `e` bottoms out at an
    // identifier or `this` without passing through a call (user calls
    // already reject at their CallExpr node, but a chain bottoming out at
    // a call result still cannot be a plain field path) and no link is
    // optional.
    bool chainBottomOk(const Expr* e) const {
        const Expr* current = e;
        while (current != nullptr &&
               (current->kind == NodeKind::MemberExpr ||
                current->kind == NodeKind::IndexExpr)) {
            if (current->kind == NodeKind::MemberExpr) {
                const auto& member =
                    static_cast<const MemberExpr&>(*current);
                if (member.optional || !member.object) return false;
                current = member.object.get();
            } else {
                const auto& index =
                    static_cast<const IndexExpr&>(*current);
                if (index.optional || !index.object) return false;
                current = index.object.get();
            }
        }
        return current != nullptr &&
               (current->kind == NodeKind::Identifier ||
                current->kind == NodeKind::ThisExpr);
    }

    // True when the chain passes through an index rooted at the receiver
    // (`arr[i].v`): a field write/read on an element, which the member
    // check below decides, not a write of the receiver itself.
    bool passesReceiverIndex(const Expr* e) const {
        const Expr* current = e;
        while (current != nullptr &&
               (current->kind == NodeKind::MemberExpr ||
                current->kind == NodeKind::IndexExpr)) {
            if (current->kind == NodeKind::IndexExpr) {
                const Identifier* root =
                    snapshotRootIdentifier(current);
                const auto binding =
                    root ? snapshotBindingOf(sema_, root->nodeId)
                         : std::nullopt;
                if (binding && *binding == receiverBinding_) return true;
            }
            current = current->kind == NodeKind::MemberExpr
                          ? static_cast<const MemberExpr&>(*current)
                                .object.get()
                          : static_cast<const IndexExpr&>(*current)
                                .object.get();
        }
        return false;
    }

    // B1: a member read/write is admitted only as `<receiver>.length`,
    // an unbound `Math` namespace read (the `Math.*` call proof's root),
    // or a plain DATA field access: the object chain bottoms out at an
    // identifier/`this` with no optional link and no user call, and the
    // member resolves through the class/object models (the same lookup
    // emitModelMember/emitModelAssign use) to a non-static, non-method,
    // non-accessor, non-weak data field of a plain (non-interface)
    // object. Everything else - unknown type, getter/setter, method,
    // weak field, optional chain, interface wrapper thunk - rejects:
    // those lowerings can run user code that resizes the receiver.
    bool memberAllowed(const MemberExpr& member) const {
        if (member.optional || !member.object) return false;
        // String-receiver mode: `<receiver>.length` reads and the
        // `charCodeAt` callee member are the only receiver members beyond
        // the plain data-field chain below.
        if (stringReceiver_ != nullptr &&
            (member.property == "length" ||
             member.property == "charCodeAt") &&
            isStringReceiver(member.object.get())) {
            return true;
        }
        if (member.property == "length" &&
            member.object->kind == NodeKind::Identifier) {
            const auto& id =
                static_cast<const Identifier&>(*member.object);
            const auto binding = snapshotBindingOf(sema_, id.nodeId);
            if (binding && *binding == receiverBinding_) return true;
        }
        if (member.object->kind == NodeKind::Identifier) {
            const auto& id =
                static_cast<const Identifier&>(*member.object);
            if (id.name == "Math" &&
                !snapshotBindingOf(sema_, id.nodeId) &&
                (!hasValueBinding_ || !hasValueBinding_("Math"))) {
                return true;
            }
        }
        if (!chainBottomOk(member.object.get())) return false;
        const Type* objectType = sema_.typeOf(member.object->nodeId);
        if (objectType == nullptr) return false;
        Type base = *objectType;
        if (base.isLiteral()) base = base.literalBaseType();
        if (base.isUnknown() || base.isError() || base.isNullish() ||
            base.isNullable() || base.isUnion()) {
            return false;
        }
        base = detail::stripNullish(base);
        if (base.isNullable() || base.isUnion()) return false;
        if (const detail::ClassModel* cm =
                detail::classModelOf(base)) {
            if (detail::findClassAccessor(*cm, member.property, true) ||
                detail::findClassAccessor(*cm, member.property, false)) {
                return false;
            }
            const detail::ClassMemberModel* field =
                detail::findClassMemberChain(*cm, member.property,
                                             nullptr);
            if (field == nullptr || field->isMethod || field->isStatic ||
                field->isWeak || field->isGetter || field->accessor) {
                return false;
            }
            return true;
        }
        if (const detail::ObjectModel* om =
                detail::objectModelOf(base)) {
            if (om->isInterface) return false;
            // String mode only: a link of the snapshot receiver chain
            // itself may be a plain structural-shape field even when the
            // shape materializes as a generated struct
            // (`!objectModelUsed`): structural fields are data by
            // construction, and the entry reference evaluates the chain
            // exactly as a per-iteration read would. Every other member
            // keeps the `objectModelUsed` bar.
            const bool receiverLink =
                isStringReceiverPrefix(&member);
            if (!detail::ModelRegistry::get().objectUsable(om->label) ||
                (!detail::objectModelUsed(*om) && !receiverLink)) {
                return false;
            }
            const detail::ObjectFieldModel* field =
                detail::findObjectField(*om, member.property);
            if (field == nullptr || field->isMethod || field->optional) {
                return false;
            }
            return true;
        }
        return false;
    }

    bool callAllowed(const CallExpr& call) const {
        if (!call.callee || call.optional) return false;
        // String-receiver mode: a plain-form `charCodeAt` on the snapshot
        // receiver is the one whitelisted receiver call (the entry gate /
        // range decides raw vs checked at dispatch).
        if (stringCharCodeOffset(call).has_value()) return true;
        if (call.callee->kind == NodeKind::Identifier) {
            // (a): a plain identifier call is admitted only when the
            // predicate (the Generator-side PureLeafFunctionScan gate)
            // proves the unit function it resolves to cannot write the
            // receiver or the counter - see snapshotPureLeafCallee.
            return pureIdentifierCall_ &&
                   pureIdentifierCall_(
                       static_cast<const Identifier&>(*call.callee));
        }
        if (call.callee->kind != NodeKind::MemberExpr) return false;
        const auto& member = static_cast<const MemberExpr&>(*call.callee);
        if (member.optional) return false;
        const Identifier* root = snapshotRootIdentifier(call.callee.get());
        if (root == nullptr) return false;
        const auto binding = snapshotBindingOf(sema_, root->nodeId);
        if (binding && (*binding == receiverBinding_ ||
                        *binding == counterBinding_ ||
                        (hasSecondCounter_ &&
                         *binding == counterBinding2_))) {
            return false;
        }
        if (!binding &&
            (root->name == receiverName_ || root->name == counterName_ ||
             (hasSecondCounter_ && root->name == counterName2_))) {
            return false;
        }
        // Only the builtin numeric namespace, unshadowed by any value
        // binding: `Math.sqrt` & friends cannot observe or resize the
        // receiver. Every other member call sits on a declared value that
        // could hold an alias to it.
        if (root->name != "Math" || binding) return false;
        return !hasValueBinding_ || !hasValueBinding_("Math");
    }

    // Returns true to stop the walk (a rejecting target).
    bool assignmentTarget(const AssignmentExpr& assignment) {
        const Expr* target = assignment.target.get();
        if (target == nullptr ||
            target->kind == NodeKind::ArrayPattern ||
            target->kind == NodeKind::ObjectPattern) {
            reject = true;
            return true;
        }
        if (target->kind == NodeKind::IndexExpr) {
            const auto& index = static_cast<const IndexExpr&>(*target);
            // String mode: an element write through the snapshot receiver
            // would move the buffer the data pointer names - reject.
            if (isStringReceiver(index.object.get())) {
                reject = true;
                return true;
            }
            const Identifier* object =
                index.object &&
                        index.object->kind == NodeKind::Identifier
                    ? &static_cast<const Identifier&>(*index.object)
                    : nullptr;
            if (onReceiverBinding(object)) {
                const int which =
                    index.optional ? -1 : matchingWhich(index.index.get());
                if (assignment.op != AssignOp::Assign || which < 0) {
                    reject = true;
                    return true;
                }
                // Matching write after the designated increment (walk
                // order): the incremented counter is no longer bounded
                // by the condition that admitted this iteration - reject
                // (v4 relaxed placement; unreachable for a last-statement
                // increment, whose node the walk reaches last). Per
                // counter: a site for the OTHER counter after this
                // counter's step is admitted.
                if ((which == 0 && designatedNode_ != 0 && designatedSeen) ||
                    (which == 1 && designatedNode2_ != 0 &&
                     designatedSeen2)) {
                    reject = true;
                    return true;
                }
                // Volatile: the store executes only after the RHS (and
                // the index) evaluate, so a call in either would run
                // against the buffer the refreshed pointer names
                // before the store lands - reject. (The statement
                // guard in volatileSiteBlocked covers the same RHS
                // call; this states it at the write itself.)
                if (volatileRefresh_ &&
                    (volatileSiteBlocked(index.nodeId) ||
                     subtreeHasCall(index.index.get()) ||
                     subtreeHasCall(assignment.value.get()))) {
                    reject = true;
                    return true;
                }
                if (which == 0) {
                    hasMatchingWrite = true;
                } else {
                    hasMatchingWrite2 = true;
                }
                writeTargets_.insert(index.nodeId);
            }
            return false;
        }
        if (target->kind == NodeKind::MemberExpr) {
            // String mode: ANY member write may alias the receiver object
            // (through another binding) and rebind the field whose buffer
            // the snapshot data pointer names - stale pointer (UB).
            if (stringReceiver_ != nullptr) {
                reject = true;
                return true;
            }
            const Identifier* root = snapshotRootIdentifier(target);
            const auto binding =
                root ? snapshotBindingOf(sema_, root->nodeId) : std::nullopt;
            if (root && ((binding && (*binding == receiverBinding_ ||
                                        *binding == counterBinding_ ||
                                        (hasSecondCounter_ &&
                                         *binding == counterBinding2_))) ||
                         (!binding && (root->name == receiverName_ ||
                                       root->name == counterName_ ||
                                       (hasSecondCounter_ &&
                                        root->name == counterName2_)))) &&
                !passesReceiverIndex(target)) {
                reject = true;
                return true;
            }
            // An element-field write (`arr[i].v = x`) defers to the member
            // check when the walk reaches the target.
        }
        return false;
    }

    bool updateTarget(const UpdateExpr& update) {
        const Expr* operand = update.operand.get();
        if (operand == nullptr) {
            reject = true;
            return true;
        }
        if (operand->kind == NodeKind::IndexExpr) {
            const auto& index = static_cast<const IndexExpr&>(*operand);
            const Identifier* object =
                index.object &&
                        index.object->kind == NodeKind::Identifier
                    ? &static_cast<const Identifier&>(*index.object)
                    : nullptr;
            // `arr[i]++` lowers in expr.cpp, outside the snapshot sites.
            if (onReceiverBinding(object)) {
                reject = true;
                return true;
            }
            return false;
        }
        if (operand->kind == NodeKind::MemberExpr) {
            if (stringReceiver_ != nullptr) {
                reject = true;
                return true;
            }
            const Identifier* root = snapshotRootIdentifier(operand);
            const auto binding =
                root ? snapshotBindingOf(sema_, root->nodeId) : std::nullopt;
            if (root && ((binding && (*binding == receiverBinding_ ||
                                        *binding == counterBinding_ ||
                                        (hasSecondCounter_ &&
                                         *binding == counterBinding2_))) ||
                         (!binding && (root->name == receiverName_ ||
                                       root->name == counterName_ ||
                                       (hasSecondCounter_ &&
                                        root->name == counterName2_)))) &&
                !passesReceiverIndex(operand)) {
                reject = true;
                return true;
            }
            // An element-field update (`arr[i].v++`) defers to the member
            // check when the walk reaches the operand.
        }
        return false;
    }

    bool indexRead(const IndexExpr& index) {
        if (writeTargets_.count(index.nodeId) != 0) return false;
        // String mode: a bracket byte read on the snapshot receiver. A
        // plain in-range form records the matching read; every other form
        // keeps the checked `byteAt` at dispatch (plain-only mirror there).
        if (isStringReceiver(index.object.get())) {
            if (!index.optional && index.index) {
                const auto form = snapshotIndexForm(index.index.get(), sema_,
                                                    counterBinding_);
                if (form && !form->hasBase &&
                    form->offset >= minOffset_ &&
                    form->offset <= maxOffset_) {
                    hasMatchingRead = true;
                }
            }
            return false;
        }
        const Identifier* object =
            index.object && index.object->kind == NodeKind::Identifier
                ? &static_cast<const Identifier&>(*index.object)
                : nullptr;
        if (object == nullptr) return false;
        const auto binding = snapshotBindingOf(sema_, object->nodeId);
        if (binding && *binding == receiverBinding_) {
            const int which =
                index.optional ? -1 : matchingWhich(index.index.get());
            if (which >= 0) {
                // Matching read after the designated increment (walk
                // order): dispatch would raw-fire on the incremented
                // counter, which the entry condition no longer bounds
                // (it may equal the bound). Reject the plan instead;
                // non-matching reads keep the checked accessors and are
                // unaffected. Unreachable for a last-statement increment.
                // Per counter: a read for the OTHER counter after this
                // counter's step is admitted (its own counter still
                // holds the value the condition tested for it).
                if ((which == 0 && designatedNode_ != 0 && designatedSeen) ||
                    (which == 1 && designatedNode2_ != 0 &&
                     designatedSeen2)) {
                    reject = true;
                    return true;
                }
                if (volatileRefresh_ &&
                    (volatileSiteBlocked(index.nodeId) ||
                     subtreeHasCall(index.index.get()))) {
                    reject = true;
                    return true;
                }
                if (which == 0) {
                    hasMatchingRead = true;
                } else {
                    hasMatchingRead2 = true;
                }
            } else if (!index.optional &&
                       heteroEither(index.index.get())) {
                // In-range base-form for EITHER counter (or a mixed
                // both-counter index, which decomposes with a base
                // against each): dispatch must never raw-fire it
                // against this plain pointer - reject the plan.
                reject = true;
                return true;
            }
            return false;
        }
        if (!binding && object->name == receiverName_) {
            reject = true;
            return true;
        }
        return false;
    }

    const SemaResult& sema_;
    std::uint32_t receiverBinding_;
    std::string receiverName_;
    std::uint32_t counterBinding_;
    std::string counterName_;
    std::int64_t minOffset_;
    std::int64_t maxOffset_;
    std::uint32_t designatedNode_;
    std::function<bool(const std::string&)> hasValueBinding_;
    std::function<bool(const Identifier&)> pureIdentifierCall_;
    const Expr* planBase_;
    bool planHasBase_;
    // String-receiver mode (worker-transfer fix 1): non-null only for a
    // std::string snapshot plan. `receiverBinding_`/`receiverName_` then
    // name the receiver's ROOT binding; the receiver expression itself is
    // matched structurally (snapshotExprEqual). `boundBinding_`/`boundName_`
    // name the identifier bound whose entry gate admits the plan (0/""
    // when the bound is the receiver's own `.length` or a literal).
    const Expr* stringReceiver_;
    std::uint32_t boundBinding_;
    std::string boundName_;
    bool volatileRefresh_;
    // Second-counter block (reverse dual-counter plans; off unless
    // counterBinding2_ != 0). boundBinding_ stays 0 for such plans.
    std::uint32_t counterBinding2_;
    std::string counterName2_;
    std::int64_t minOffset2_;
    std::int64_t maxOffset2_;
    std::uint32_t designatedNode2_;
    bool hasSecondCounter_;
    std::unordered_set<std::uint32_t> writeTargets_;
    // Volatile-mode state (unused in snapshot-once mode): every node id
    // inside a nested loop, the callee-subtree exemption of the first
    // call in walk order, and per-top-level-statement call sets (with
    // the calls whose callee subtree contains each node). All are
    // whole-subtree collections - StructuralWalk has no exit hook, so
    // none of this can be maintained as a running stack.
    std::unordered_set<std::uint32_t> volatileNestedLoopNodes_;
    bool volatileSeenCall_ = false;
    std::unordered_set<std::uint32_t> volatilePreCallCalleeNodes_;
    std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>>
        volatileStatementCalls_;
    std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>>
        volatileCalleeCallsOf_;
    bool volatilePrepared_ = false;

    bool isStringReceiver(const Expr* e) const {
        return stringReceiver_ != nullptr && e != nullptr &&
               snapshotExprEqual(e, stringReceiver_, sema_);
    }

    // True when `e` is a prefix link of the string receiver chain itself
    // (root binding + a leading subsequence of its member path).
    bool isStringReceiverPrefix(const Expr* e) const {
        if (stringReceiver_ == nullptr || e == nullptr) return false;
        const auto own = stringSnapshotKeyOf(sema_, *e);
        const auto full = stringSnapshotKeyOf(sema_, *stringReceiver_);
        if (!own || !full) return false;
        return *full == *own ||
               (full->size() > own->size() &&
                full->compare(0, own->size(), *own) == 0 &&
                (*full)[own->size()] == '.');
    }

    // The plain counter offset of a `charCodeAt` call on the string
    // receiver, or nullopt when the call is not that shape (any other
    // offset/base form keeps the checked accessor - or rejects via
    // callAllowed when it is not even plain).
    std::optional<std::int64_t> stringCharCodeOffset(
        const CallExpr& call) const {
        if (stringReceiver_ == nullptr) return std::nullopt;
        if (call.optional || !call.callee ||
            call.callee->kind != NodeKind::MemberExpr ||
            call.arguments.size() != 1 || !call.arguments.front() ||
            call.arguments.front()->kind == NodeKind::SpreadElement) {
            return std::nullopt;
        }
        const auto& member = static_cast<const MemberExpr&>(*call.callee);
        if (member.optional || member.property != "charCodeAt" ||
            !isStringReceiver(member.object.get())) {
            return std::nullopt;
        }
        const auto form = snapshotIndexForm(call.arguments.front().get(),
                                            sema_, counterBinding_);
        if (!form || form->hasBase) return std::nullopt;
        return form->offset;
    }

    void rejectBoundWrite(const Identifier& id) {
        const auto binding = snapshotBindingOf(sema_, id.nodeId);
        if ((binding && boundBinding_ != 0 && *binding == boundBinding_) ||
            (!binding && !boundName_.empty() && id.name == boundName_)) {
            reject = true;
        }
    }

    // --- Volatile-mode helpers (see volatileRefresh_ above) ---

    static bool subtreeHasCall(const Expr* e) {
        if (e == nullptr) return false;
        SnapshotSubtreeCollector collector;
        collector.walk(*e);
        return !collector.calls.empty();
    }

    void collectNestedLoop(const Node& loop) {
        SnapshotSubtreeCollector collector;
        collector.walk(loop);
        volatileNestedLoopNodes_.insert(collector.ids.begin(),
                                        collector.ids.end());
    }

    // Per-top-level-statement call sets, prepared once from the walk
    // root (the loop body). The generated C++ spells most compound
    // expressions with indeterminately sequenced operands, so a call
    // anywhere in the same top-level statement as a matching site -
    // other than the call whose callee subtree contains the site,
    // whose designator C++ sequences before its arguments - could
    // execute before the site's raw load despite walk order. Such
    // sites reject (fail-closed); sites in call-free statements, or
    // in their own statement as the callee of its sole call, pass.
    void prepareVolatileStatements(const Node& root) {
        if (volatilePrepared_) return;
        volatilePrepared_ = true;
        std::vector<const Node*> statements;
        if (root.kind == NodeKind::BlockStatement) {
            for (const auto& stmt :
                 static_cast<const BlockStatement&>(root).body) {
                if (stmt) statements.push_back(stmt.get());
            }
        } else {
            statements.push_back(&root);
        }
        for (const Node* stmt : statements) {
            SnapshotSubtreeCollector stmtNodes;
            stmtNodes.walk(*stmt);
            std::unordered_set<std::uint32_t> stmtCalls;
            for (const CallExpr* call : stmtNodes.calls) {
                stmtCalls.insert(call->nodeId);
            }
            for (const std::uint32_t id : stmtNodes.ids) {
                volatileStatementCalls_[id] = stmtCalls;
            }
            for (const CallExpr* call : stmtNodes.calls) {
                if (!call->callee) continue;
                SnapshotSubtreeCollector calleeNodes;
                calleeNodes.walk(*call->callee);
                for (const std::uint32_t id : calleeNodes.ids) {
                    volatileCalleeCallsOf_[id].insert(call->nodeId);
                }
            }
        }
    }

    // True when a matching site at `nodeId` must not take the raw
    // pointer in volatile mode: inside a nested loop, after a call in
    // walk order (other than as the first call's callee, before any
    // intervening call), or sharing its top-level statement with a
    // call it is not the callee of. An unprepared/unknown site (not in
    // any prepared statement) blocks fail-closed.
    bool volatileSiteBlocked(std::uint32_t nodeId) const {
        if (volatileNestedLoopNodes_.count(nodeId) != 0) return true;
        if (volatileSeenCall_ &&
            volatilePreCallCalleeNodes_.count(nodeId) == 0) {
            return true;
        }
        const auto stmtIt = volatileStatementCalls_.find(nodeId);
        if (stmtIt == volatileStatementCalls_.end()) return true;
        const auto calleeIt = volatileCalleeCallsOf_.find(nodeId);
        for (const std::uint32_t callId : stmtIt->second) {
            if (calleeIt == volatileCalleeCallsOf_.end() ||
                calleeIt->second.count(callId) == 0) {
                return true;
            }
        }
        return false;
    }
};

// The identifier-call gate for ArraySnapshotScan: `callee` must resolve
// (by binding, so a shadowed same-name local never qualifies) to a
// FunctionDeclaration of this unit - the same `functionDecls_` table the
// call lowering resolves by name, cross-checked against the binding -
// and that declaration's body must pass PureLeafFunctionScan. The
// receiver/counter bindings are excluded first, and results are cached
// per callee binding for the scan that owns the cache.
bool snapshotPureLeafCallee(
    const Identifier& callee, const SemaResult& sema,
    const std::unordered_map<std::string, const FunctionDeclaration*>&
        declsByName,
    const std::unordered_map<std::uint32_t, double>& numericConsts,
    const std::function<bool(const std::string&)>& hasValueBinding,
    const std::function<bool(const std::string&)>& unshadowedName,
    std::uint32_t receiverBinding, std::uint32_t counterBinding,
    std::uint32_t counterBinding2,
    std::unordered_map<std::uint32_t, bool>& cache) {
    const auto binding = snapshotBindingOf(sema, callee.nodeId);
    if (!binding || *binding == receiverBinding ||
        *binding == counterBinding ||
        (counterBinding2 != 0 && *binding == counterBinding2)) {
        return false;
    }
    const auto cached = cache.find(*binding);
    if (cached != cache.end()) return cached->second;
    bool admitted = false;
    const auto decl = declsByName.find(callee.name);
    if (decl != declsByName.end() && decl->second != nullptr &&
        decl->second->nodeId == *binding) {
        PureLeafFunctionScan scan(*decl->second, sema, numericConsts,
                                 hasValueBinding, unshadowedName);
        scan.run(*decl->second);
        admitted = !scan.reject;
    }
    cache[*binding] = admitted;
    return admitted;
}

// Candidate receivers for a literal-bound (v2) snapshot: the condition
// names no receiver, so the body's matching index sites choose it - every
// `arr[counter + const]` (read or write target) whose object is a plain
// identifier and whose affine offset lies in the proven range, in
// first-seen walk order. The invariant-base form (v3) also qualifies: the
// candidate carries its first eligible site's base subtree (each receiver
// may fold a different base, as in the embedding inner loop). Each
// candidate then faces the full ArraySnapshotScan above; one that fails
// keeps its checked accessors. The emit functions snapshot every
// candidate that proves (multi-receiver), not only the first.
class SnapshotReceiverScan final : public StructuralWalk {
public:
    struct Candidate {
        const Identifier* id = nullptr;
        std::uint32_t binding = 0;
        const Expr* base = nullptr;
        bool hasBase = false;
    };

    SnapshotReceiverScan(const SemaResult& sema, std::uint32_t counterBinding,
                         std::int64_t minOffset, std::int64_t maxOffset)
        : sema_(sema),
          counterBinding_(counterBinding),
          minOffset_(minOffset),
          maxOffset_(maxOffset) {}

    std::vector<Candidate> candidates;

protected:
    bool onNode(const Node& node) override {
        if (node.kind != NodeKind::IndexExpr) return false;
        const auto& index = static_cast<const IndexExpr&>(node);
        if (index.optional || !index.object || !index.index ||
            index.object->kind != NodeKind::Identifier) {
            return false;
        }
        const auto& id = static_cast<const Identifier&>(*index.object);
        const auto binding = snapshotBindingOf(sema_, id.nodeId);
        if (!binding) return false;
        const auto form =
            snapshotIndexForm(index.index.get(), sema_, counterBinding_);
        if (!form || form->offset < minOffset_ || form->offset > maxOffset_) {
            return false;
        }
        for (const Candidate& candidate : candidates) {
            if (candidate.binding == *binding) return false;
        }
        candidates.push_back(Candidate{&id, *binding, form->base,
                                       form->hasBase});
        return false;
    }

private:
    const SemaResult& sema_;
    std::uint32_t counterBinding_;
    std::int64_t minOffset_;
    std::int64_t maxOffset_;
};

// Candidate receivers for a reverse dual-counter snapshot: per receiver
// binding (plain identifier object, resolved, distinct from both
// counters), the extremes of the plain (no-base) offsets against EACH
// counter over every matching site in first-seen walk order. Base-form
// and mixed both-counter sites are ignored here (ArraySnapshotScan
// rejects an admitted plan that contains one in range); a candidate
// needs at least one plain site per counter to be considered, and its
// extremes are range-checked again by the planner (the +-2^31 gate
// bar). Each candidate then faces the same receiver eligibility checks
// and the full dual-counter body scan as the v1-v4 twins.
class SnapshotReverseReceiverScan final : public StructuralWalk {
public:
    struct Candidate {
        const Identifier* id = nullptr;
        std::uint32_t binding = 0;
        bool hasUp = false;
        bool hasDown = false;
        std::int64_t upMin = 0;
        std::int64_t upMax = 0;
        std::int64_t downMin = 0;
        std::int64_t downMax = 0;
    };

    SnapshotReverseReceiverScan(const SemaResult& sema,
                               std::uint32_t upBinding,
                               std::uint32_t downBinding)
        : sema_(sema), upBinding_(upBinding), downBinding_(downBinding) {}

    std::vector<Candidate> candidates;

protected:
    bool onNode(const Node& node) override {
        if (node.kind != NodeKind::IndexExpr) return false;
        const auto& index = static_cast<const IndexExpr&>(node);
        if (index.optional || !index.object || !index.index ||
            index.object->kind != NodeKind::Identifier) {
            return false;
        }
        const auto& id = static_cast<const Identifier&>(*index.object);
        const auto binding = snapshotBindingOf(sema_, id.nodeId);
        if (!binding || *binding == upBinding_ || *binding == downBinding_) {
            return false;
        }
        const auto upForm =
            snapshotIndexForm(index.index.get(), sema_, upBinding_);
        const bool plainUp = upForm && !upForm->hasBase;
        const auto downForm =
            snapshotIndexForm(index.index.get(), sema_, downBinding_);
        const bool plainDown = downForm && !downForm->hasBase;
        if (!plainUp && !plainDown) return false;
        Candidate* found = nullptr;
        for (Candidate& candidate : candidates) {
            if (candidate.binding == *binding) found = &candidate;
        }
        if (found == nullptr) {
            candidates.push_back(Candidate{});
            found = &candidates.back();
            found->id = &id;
            found->binding = *binding;
        }
        if (plainUp) {
            if (!found->hasUp || upForm->offset < found->upMin) {
                found->upMin = upForm->offset;
            }
            if (!found->hasUp || upForm->offset > found->upMax) {
                found->upMax = upForm->offset;
            }
            found->hasUp = true;
        }
        if (plainDown) {
            if (!found->hasDown || downForm->offset < found->downMin) {
                found->downMin = downForm->offset;
            }
            if (!found->hasDown || downForm->offset > found->downMax) {
                found->downMax = downForm->offset;
            }
            found->hasDown = true;
        }
        return false;
    }

private:
    const SemaResult& sema_;
    std::uint32_t upBinding_;
    std::uint32_t downBinding_;
};

// Candidate string receivers for a snapshot: every `charCodeAt(counter)`
// call and string bracket read in the body whose receiver is a plain
// identifier/member chain and whose index is a plain in-range counter form,
// in first-seen order, deduplicated structurally. Each candidate then faces
// the full body scan; one that fails keeps its checked accessors.
class StringSnapshotReceiverScan final : public StructuralWalk {
public:
    struct Candidate {
        const Expr* receiver = nullptr;
        const Identifier* rootId = nullptr;
        std::uint32_t rootBinding = 0;
        std::string key;
    };

    StringSnapshotReceiverScan(const SemaResult& sema,
                              std::uint32_t counterBinding,
                              std::int64_t minOffset, std::int64_t maxOffset)
        : sema_(sema),
          counterBinding_(counterBinding),
          minOffset_(minOffset),
          maxOffset_(maxOffset) {}

    std::vector<Candidate> candidates;

protected:
    bool onNode(const Node& node) override {
        const Expr* receiver = nullptr;
        const Expr* index = nullptr;
        if (node.kind == NodeKind::CallExpr) {
            const auto& call = static_cast<const CallExpr&>(node);
            if (call.optional || !call.callee ||
                call.callee->kind != NodeKind::MemberExpr ||
                call.arguments.size() != 1 || !call.arguments.front()) {
                return false;
            }
            const auto& member = static_cast<const MemberExpr&>(*call.callee);
            if (member.optional || member.property != "charCodeAt" ||
                !member.object) {
                return false;
            }
            receiver = member.object.get();
            index = call.arguments.front().get();
        } else if (node.kind == NodeKind::IndexExpr) {
            const auto& bracket = static_cast<const IndexExpr&>(node);
            if (bracket.optional || !bracket.object || !bracket.index) {
                return false;
            }
            const Type* objectType = sema_.typeOf(bracket.object->nodeId);
            if (objectType == nullptr) return false;
            Type base = *objectType;
            if (base.isLiteral()) base = base.literalBaseType();
            if (base.kind != TypeKind::String) return false;
            receiver = bracket.object.get();
            index = bracket.index.get();
        } else {
            return false;
        }
        const auto key = stringSnapshotKeyOf(sema_, *receiver);
        if (!key) return false;
        const auto form = snapshotIndexForm(index, sema_, counterBinding_);
        if (!form || form->hasBase || form->offset < minOffset_ ||
            form->offset > maxOffset_) {
            return false;
        }
        for (const Candidate& candidate : candidates) {
            if (snapshotExprEqual(candidate.receiver, receiver, sema_)) {
                return false;
            }
        }
        const Identifier* root = snapshotRootIdentifier(receiver);
        if (root == nullptr) return false;
        const auto binding = snapshotBindingOf(sema_, root->nodeId);
        if (!binding) return false;
        candidates.push_back(Candidate{receiver, root, *binding, *key});
        return false;
    }

private:
    const SemaResult& sema_;
    std::uint32_t counterBinding_;
    std::int64_t minOffset_;
    std::int64_t maxOffset_;
};

// Whether the receiver's elements are proven integer-valued with
// `maxTrips * max|element| <= 2^53` (the exact-reduction proof for an f64
// receiver whose sequential sum stays exact under any reassociation).
// The proof itself - `cp3::detail::proveExactF64ArrayReduction`, defined
// in support/core/escape_analysis.cpp - needs the whole `Program`, which
// the Generator does not retain at emission time (no `Program` member in
// generator_state.h, and SemaResult carries node tables only), and it has
// no header declaration yet. The main agent wires it by (1) declaring it
// in a header control.cpp includes, (2) stashing the unit `Program`
// during runUnit, and (3) replacing this stub's body with the wrapper
// call. Until then this fails closed: no snapshot loop is ever marked
// exact, so no reassociation pragma is emitted for one.
bool snapshotExactReductionProven(const Program* program,
                                  const SemaResult& sema,
                                  std::uint32_t receiverBinding,
                                  std::int64_t maxTrips) {
    if (program == nullptr) return false;
    double elementBound = 0.0;
    return detail::proveExactF64ArrayReduction(*program, sema, receiverBinding,
                                               maxTrips, elementBound);
}

// Node-id collector for the subtree approvals in SnapshotExactSumScan.
class SnapshotNodeIdCollector final : public StructuralWalk {
public:
    std::unordered_set<std::uint32_t> ids;

protected:
    bool onNode(const Node& node) override {
        ids.insert(node.nodeId);
        return false;
    }
    void enterFrame(const Node&, const ParamList*) override {}
    void leaveFrame() override {}
};

// Single-receiver sum shape for the exact-reduction pragma, proven over
// the snapshot loop body on top of ArraySnapshotScan's proof: exactly one
// read of the receiver, as the whole term of one accumulation
// (`acc += arr[...]` or `acc = acc + arr[...]`), no receiver writes, no
// nested loops (their trip product would escape the caller's trip cap),
// and no arithmetic binary op anywhere else in the body except inside
// that read's index, the sum's own `+`, and the designated increment -
// reassociation may only ever regroup the proven-exact accumulation.
class SnapshotExactSumScan final : public StructuralWalk {
public:
    SnapshotExactSumScan(const SemaResult& sema,
                         std::uint32_t receiverBinding,
                         std::uint32_t counterBinding,
                         std::int64_t minOffset, std::int64_t maxOffset,
                         const Expr* planBase, bool planHasBase,
                         const Expr* designated)
        : sema_(sema),
          receiverBinding_(receiverBinding),
          counterBinding_(counterBinding),
          minOffset_(minOffset),
          maxOffset_(maxOffset),
          planBase_(planBase),
          planHasBase_(planHasBase) {
        if (designated != nullptr) {
            SnapshotNodeIdCollector collector;
            collector.walk(*designated);
            approved_.insert(collector.ids.begin(), collector.ids.end());
        }
    }

    bool proven = true;
    int receiverReads = 0;
    int sumAssignments = 0;
    std::uint32_t readNode = 0;
    std::uint32_t sumReadNode = 0;

protected:
    bool onNode(const Node& node) override {
        if (!proven) return true;
        switch (node.kind) {
            case NodeKind::ArrowFunction:
            case NodeKind::FunctionDeclaration:
            case NodeKind::ClassDeclaration:
            case NodeKind::EnumDeclaration:
            case NodeKind::AwaitExpr:
            case NodeKind::NewExpr:
            case NodeKind::TemplateLiteral:
            case NodeKind::AsExpr:
            case NodeKind::NonNullExpr:
            case NodeKind::WhileStatement:
            case NodeKind::DoWhileStatement:
            case NodeKind::ForStatement:
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement:
                // A nested loop's trip product is not the caller's cap.
                proven = false;
                return true;
            case NodeKind::AssignmentExpr:
                return assignmentShape(
                    static_cast<const AssignmentExpr&>(node));
            case NodeKind::UpdateExpr: {
                const auto& update = static_cast<const UpdateExpr&>(node);
                if (isReceiverRead(update.operand.get())) {
                    proven = false;
                    return true;
                }
                break;
            }
            case NodeKind::IndexExpr: {
                const auto& index = static_cast<const IndexExpr&>(node);
                if (!isReceiverRead(&index)) return false;
                ++receiverReads;
                if (receiverReads != 1 || index.optional ||
                    !matchingForm(index.index.get())) {
                    proven = false;
                    return true;
                }
                readNode = index.nodeId;
                SnapshotNodeIdCollector collector;
                collector.walk(index);
                approved_.insert(collector.ids.begin(),
                                 collector.ids.end());
                return false;
            }
            case NodeKind::BinaryExpr: {
                const auto& binary = static_cast<const BinaryExpr&>(node);
                if (isArithmetic(binary.op) &&
                    approved_.count(node.nodeId) == 0 &&
                    node.nodeId != sumAddNode_) {
                    proven = false;
                    return true;
                }
                break;
            }
            default:
                break;
        }
        return false;
    }

    void enterFrame(const Node&, const ParamList*) override {
        proven = false;
    }
    void leaveFrame() override {}

private:
    static bool isArithmetic(BinaryOp op) {
        switch (op) {
            case BinaryOp::Add:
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
                return true;
            default:
                return false;
        }
    }

    bool isReceiverRead(const Expr* e) const {
        if (e == nullptr || e->kind != NodeKind::IndexExpr) return false;
        const auto& index = static_cast<const IndexExpr&>(*e);
        if (!index.object ||
            index.object->kind != NodeKind::Identifier) {
            return false;
        }
        const auto binding =
            snapshotBindingOf(sema_, index.object->nodeId);
        return binding && *binding == receiverBinding_;
    }

    bool isAccumulator(const Expr* e,
                       std::uint32_t targetBinding) const {
        if (e == nullptr || e->kind != NodeKind::Identifier) return false;
        const auto binding = snapshotBindingOf(sema_, e->nodeId);
        return binding && *binding == targetBinding &&
               *binding != receiverBinding_ &&
               *binding != counterBinding_;
    }

    bool matchingForm(const Expr* index) const {
        const auto form = snapshotIndexForm(index, sema_, counterBinding_);
        if (!form || form->offset < minOffset_ ||
            form->offset > maxOffset_) {
            return false;
        }
        if (form->hasBase != planHasBase_) return false;
        return !form->hasBase ||
               snapshotExprEqual(form->base, planBase_, sema_);
    }

    bool containsReceiverRead(const Expr* e) const {
        if (e == nullptr) return false;
        if (isReceiverRead(e)) return true;
        switch (e->kind) {
            case NodeKind::BinaryExpr: {
                const auto& binary = static_cast<const BinaryExpr&>(*e);
                return containsReceiverRead(binary.left.get()) ||
                       containsReceiverRead(binary.right.get());
            }
            case NodeKind::LogicalExpr: {
                const auto& logical = static_cast<const LogicalExpr&>(*e);
                return containsReceiverRead(logical.left.get()) ||
                       containsReceiverRead(logical.right.get());
            }
            case NodeKind::ConditionalExpr: {
                const auto& conditional =
                    static_cast<const ConditionalExpr&>(*e);
                return containsReceiverRead(conditional.condition.get()) ||
                       containsReceiverRead(conditional.whenTrue.get()) ||
                       containsReceiverRead(conditional.whenFalse.get());
            }
            case NodeKind::UnaryExpr:
                return containsReceiverRead(
                    static_cast<const UnaryExpr&>(*e).operand.get());
            case NodeKind::MemberExpr:
                return containsReceiverRead(
                    static_cast<const MemberExpr&>(*e).object.get());
            case NodeKind::IndexExpr: {
                const auto& index = static_cast<const IndexExpr&>(*e);
                return containsReceiverRead(index.object.get()) ||
                       containsReceiverRead(index.index.get());
            }
            case NodeKind::CallExpr: {
                const auto& call = static_cast<const CallExpr&>(*e);
                if (containsReceiverRead(call.callee.get())) return true;
                for (const auto& arg : call.arguments) {
                    if (containsReceiverRead(arg.get())) return true;
                }
                return false;
            }
            case NodeKind::AssignmentExpr: {
                const auto& assignment =
                    static_cast<const AssignmentExpr&>(*e);
                return containsReceiverRead(assignment.target.get()) ||
                       containsReceiverRead(assignment.value.get());
            }
            case NodeKind::UpdateExpr:
                return containsReceiverRead(
                    static_cast<const UpdateExpr&>(*e).operand.get());
            default:
                return false;
        }
    }

    // Returns true to stop the walk (a shape violation).
    bool assignmentShape(const AssignmentExpr& assignment) {
        if (isReceiverRead(assignment.target.get())) {
            proven = false;
            return true;
        }
        const Expr* target = assignment.target.get();
        const auto targetBinding =
            target != nullptr && target->kind == NodeKind::Identifier
                ? snapshotBindingOf(sema_, target->nodeId)
                : std::nullopt;
        const Expr* read = nullptr;
        const Expr* sumAdd = nullptr;
        if (targetBinding && *targetBinding != receiverBinding_ &&
            *targetBinding != counterBinding_ &&
            assignment.op == AssignOp::Add &&
            isReceiverRead(assignment.value.get())) {
            read = assignment.value.get();
        } else if (targetBinding && assignment.op == AssignOp::Assign &&
                   assignment.value &&
                   assignment.value->kind == NodeKind::BinaryExpr) {
            const auto& add =
                static_cast<const BinaryExpr&>(*assignment.value);
            if (add.op == BinaryOp::Add &&
                isAccumulator(add.left.get(), *targetBinding) &&
                isReceiverRead(add.right.get())) {
                read = add.right.get();
                sumAdd = assignment.value.get();
            } else if (add.op == BinaryOp::Add &&
                       isReceiverRead(add.left.get()) &&
                       isAccumulator(add.right.get(), *targetBinding)) {
                read = add.left.get();
                sumAdd = assignment.value.get();
            }
        }
        if (read != nullptr) {
            ++sumAssignments;
            sumReadNode = read->nodeId;
            if (sumAdd != nullptr) sumAddNode_ = sumAdd->nodeId;
            return false;
        }
        if (containsReceiverRead(assignment.value.get())) {
            proven = false;
            return true;
        }
        return false;
    }

    const SemaResult& sema_;
    std::uint32_t receiverBinding_;
    std::uint32_t counterBinding_;
    std::int64_t minOffset_;
    std::int64_t maxOffset_;
    const Expr* planBase_;
    bool planHasBase_;
    std::uint32_t sumAddNode_ = 0;
    std::unordered_set<std::uint32_t> approved_;
};

// Whether `id` denotes the counter binding. Sema publishes a
// `resolvedBindings` entry only for identifier READS (`inferIdentifier`);
// assignment/update targets are looked up for typing but never recorded
// (sema targetTypeOf/checkAssignToTarget/inferUpdate write only the type
// table), so a designated increment's target normally has no entry at all
// and a binding-only test rejects every `counter = counter + 1` /
// `counter++` loop. An unrecorded target matches by NAME instead: sound
// only in harness with the body scan, which rejects every shadow
// declaration of the counter name (declarator, catch/for binding, nested
// frame) and counts name-matched writes as counter writes - a same-name
// target in a body the scan accepts can only be the counter binding. A
// recorded binding must still be exactly the counter's (a resolved target
// naming another binding rejects).
bool snapshotIsCounter(const Identifier& id, const SemaResult& sema,
                       std::uint32_t counterBinding,
                       const std::string& counterName) {
    const auto binding = snapshotBindingOf(sema, id.nodeId);
    if (binding) return *binding == counterBinding;
    return id.name == counterName;
}

// The designated unit-step shape in direction `dir` (+1:
// `counter = counter + 1` / `counter += 1` / `counter++`; -1: the exact
// mirror `counter = counter - 1` / `counter -= 1` / `counter--`).
// Returns the written identifier, or nullptr.
const Identifier* snapshotStepTarget(const Expr* e, const SemaResult& sema,
                                     std::uint32_t counterBinding,
                                     const std::string& counterName,
                                     int dir) {
    if (!e || (dir != 1 && dir != -1)) return nullptr;
    const Identifier* target = nullptr;
    if (e->kind == NodeKind::AssignmentExpr) {
        const auto& assignment = static_cast<const AssignmentExpr&>(*e);
        if (!assignment.target ||
            assignment.target->kind != NodeKind::Identifier) {
            return nullptr;
        }
        target = &static_cast<const Identifier&>(*assignment.target);
        if (!snapshotIsCounter(*target, sema, counterBinding, counterName)) {
            return nullptr;
        }
        const bool unitLiteral =
            assignment.value &&
            assignment.value->kind == NodeKind::NumberLiteral &&
            static_cast<const NumberLiteral&>(*assignment.value).value == 1.0;
        if (assignment.op ==
            (dir > 0 ? AssignOp::Add : AssignOp::Subtract)) {
            return unitLiteral ? target : nullptr;
        }
        if (assignment.op != AssignOp::Assign || !assignment.value ||
            assignment.value->kind != NodeKind::BinaryExpr) {
            return nullptr;
        }
        const auto& binary = static_cast<const BinaryExpr&>(*assignment.value);
        if (binary.op != (dir > 0 ? BinaryOp::Add : BinaryOp::Subtract) ||
            !binary.left || binary.left->kind != NodeKind::Identifier) {
            return nullptr;
        }
        const auto& left = static_cast<const Identifier&>(*binary.left);
        const bool rightOne =
            binary.right && binary.right->kind == NodeKind::NumberLiteral &&
            static_cast<const NumberLiteral&>(*binary.right).value == 1.0;
        if (!snapshotIsCounter(left, sema, counterBinding, counterName) ||
            !rightOne) {
            return nullptr;
        }
        return target;
    }
    if (e->kind == NodeKind::UpdateExpr) {
        const auto& update = static_cast<const UpdateExpr&>(*e);
        if (update.op != (dir > 0 ? UpdateOp::Increment
                                   : UpdateOp::Decrement) ||
            !update.operand ||
            update.operand->kind != NodeKind::Identifier) {
            return nullptr;
        }
        target = &static_cast<const Identifier&>(*update.operand);
        if (!snapshotIsCounter(*target, sema, counterBinding, counterName)) {
            return nullptr;
        }
        return target;
    }
    return nullptr;
}

// The designated `counter = counter + 1` / `counter += 1` / `counter++`
// shape (+1 wrapper kept for every pre-existing caller).
const Identifier* snapshotIncrementTarget(const Expr* e,
                                          const SemaResult& sema,
                                          std::uint32_t counterBinding,
                                          const std::string& counterName) {
    return snapshotStepTarget(e, sema, counterBinding, counterName, 1);
}

// The sole statement-level unit step in direction `dir` (`+1`:
// `counter = counter + 1` / `counter += 1` / `counter++`; `-1`: the
// mirror) expression statement for `counterBinding` in a `while`
// body, or nullptr (v4 relaxed placement, for identifier-bound and
// conjunction loops whose increments sit in branches ahead of a final
// statement for another counter, e.g. the merge loops' trailing
// `k = k + 1`). The search descends only through statement containers
// that execute at most once per outer iteration in walk order - blocks,
// `if` branches, labeled statements, try/catch/finally and switch cases
// - and never into a nested loop, a nested function, or any expression
// (an increment nested in an expression has no sequenced position
// relative to a matching access, and one inside a nested loop could
// repeat an access seen before it in walk order on a later inner
// iteration without the outer condition rechecking). Two or more
// candidate increments, or none, reject. Soundness for the admitted
// placement still rests on ArraySnapshotScan: it counts every other
// counter write and rejects any matching access after the designated
// increment in walk order.
const Expr* snapshotFindSoleStep(const Stmt& body, const SemaResult& sema,
                                 std::uint32_t counterBinding,
                                 const std::string& counterName, int dir) {
    std::vector<const Expr*> found;
    const std::function<void(const Stmt*)> visitStmt =
        [&](const Stmt* stmt) {
            if (stmt == nullptr) return;
            switch (stmt->kind) {
                case NodeKind::BlockStatement: {
                    for (const StmtPtr& child :
                         static_cast<const BlockStatement&>(*stmt).body) {
                        visitStmt(child.get());
                    }
                    return;
                }
                case NodeKind::expressionstatement: {
                    const auto& es =
                        static_cast<const expressionstatement&>(*stmt);
                    if (es.expression &&
                        snapshotStepTarget(es.expression.get(), sema,
                                           counterBinding, counterName, dir)) {
                        found.push_back(es.expression.get());
                    }
                    return;
                }
                case NodeKind::IfStatement: {
                    const auto& ifStmt =
                        static_cast<const IfStatement&>(*stmt);
                    visitStmt(ifStmt.thenBranch.get());
                    visitStmt(ifStmt.elseBranch.get());
                    return;
                }
                case NodeKind::LabeledStatement: {
                    visitStmt(
                        static_cast<const LabeledStatement&>(*stmt).body.get());
                    return;
                }
                case NodeKind::TryStatement: {
                    const auto& tryStmt =
                        static_cast<const TryStatement&>(*stmt);
                    visitStmt(tryStmt.tryBlock.get());
                    if (tryStmt.handler) {
                        visitStmt(tryStmt.handler->body.get());
                    }
                    visitStmt(tryStmt.finallyBlock.get());
                    return;
                }
                case NodeKind::SwitchStatement: {
                    for (const SwitchCasePtr& casePtr :
                         static_cast<const SwitchStatement&>(*stmt).cases) {
                        if (casePtr == nullptr) continue;
                        for (const StmtPtr& child : casePtr->statements) {
                            visitStmt(child.get());
                        }
                    }
                    return;
                }
                default:
                    // Nested loops, declarations, returns, function/class
                    // declarations and every other statement: increments
                    // inside them are not counted (fail-closed).
                    return;
            }
        };
    visitStmt(&body);
    return found.size() == 1 ? found.front() : nullptr;
}

// The sole statement-level `+1` step (wrapper kept for every
// pre-existing caller).
const Expr* snapshotFindSoleIncrement(const Stmt& body, const SemaResult& sema,
                                      std::uint32_t counterBinding,
                                      const std::string& counterName) {
    return snapshotFindSoleStep(body, sema, counterBinding, counterName, 1);
}

}  // namespace

// -----------------------------------------------------------------------------
// while / do-while / for
// -----------------------------------------------------------------------------
std::string Generator::emitWhile(const WhileStatement& w,
                                 const std::string& jsLabel, std::string& out,
                                 int indent) {
    const auto fast = fastDataViewLoops_.find(w.nodeId);
    const bool fastLoop = fast != fastDataViewLoops_.end();
    const auto fastWrites = fastTypedArrayLoops_.find(w.nodeId);
    const bool fastWriteLoop = fastWrites != fastTypedArrayLoops_.end() &&
                               !fastWrites->second.writes.empty();
    const bool fastScope = fastLoop || fastWriteLoop;
    // Loop-local int64 promotion (worker-transfer fix 4): a whitelisted
    // counted while loop is re-emitted on int64 aliases behind entry gates
    // (`toInt64Exact` on counter/bound/invariants/accumulator plus affine
    // range constraints, proven in support/int/int_mode.cpp). A false gate
    // - or a buffered spelling failure - emits the ordinary double loop by
    // recursion with promotion suppressed, bit-identical to the unpromoted
    // emission below (snapshot/reserve optimizations included).
    if (loopInt64Suppress_ == 0 && !intOn() && !activeLoopInt64_.active &&
        int64Loops_.count(w.nodeId) == 0 && !fastScope) {
        if (const auto plan = analyzeLoopInt64Promotion(
                sema_, numericConstBindings_, nullptr, &w,
                [this](const std::string& name) { return lookup(name); },
                [this](const Expr& e) { return effectiveType(e); },
                [this](const std::string& name) {
                    return hasValueBinding(name);
                })) {
            const std::string tag = "_" + std::to_string(uniqueCounter_++);
            const auto freshAlias = [&](const char* what) {
                return "cp3_l64_" + std::string(what) + tag;
            };
            const std::string counterAlias = freshAlias("i");
            const std::string boundAlias =
                plan->boundLiteral ? std::string() : freshAlias("bound");
            const std::string accAlias =
                plan->accumulatorName.empty() ? std::string()
                                              : freshAlias("acc");
            const std::string okName = freshAlias("ok");
            const std::string recvName =
                plan->siteReceiver ? freshAlias("recv") : std::string();
            const std::string dataName =
                plan->siteReceiver ? freshAlias("data") : std::string();
            std::unordered_map<std::uint32_t, std::string> planAliases;
            planAliases[plan->counterBinding] = counterAlias;
            if (!plan->boundLiteral) {
                planAliases[plan->boundBinding] = boundAlias;
            }
            for (const auto& inv : plan->invariants) {
                planAliases[inv.binding] = freshAlias("inv");
            }
            const auto abs128 = [](const std::string& a) {
                return "((" + a + " >= 0) ? (__int128)(" + a +
                       ") : -(__int128)(" + a + "))";
            };
            const auto ullAbs = [](std::int64_t v) {
                return std::to_string(
                    v >= 0 ? static_cast<unsigned long long>(v)
                           : static_cast<unsigned long long>(-(v + 1)) + 1);
            };
            const std::string boundAbs128 =
                plan->boundLiteral ? "(__int128)" + ullAbs(plan->boundValue)
                                   : abs128(boundAlias);
            const std::string boundIntText =
                plan->boundLiteral ? std::to_string(plan->boundValue)
                                   : boundAlias;
            const std::string counterAbs128 =
                "(" + abs128(counterAlias) + " > " + boundAbs128 +
                " ? " + abs128(counterAlias) + " : " + boundAbs128 + ")";
            std::vector<std::string> terms;
            terms.push_back("::cp3::runtime::arith::toInt64Exact((" +
                            expr(*plan->counterRep) + "), " + counterAlias +
                            ")");
            if (!plan->boundLiteral) {
                terms.push_back("::cp3::runtime::arith::toInt64Exact((" +
                                expr(*plan->boundRep) + "), " + boundAlias +
                                ")");
            }
            for (const auto& inv : plan->invariants) {
                terms.push_back("::cp3::runtime::arith::toInt64Exact((" +
                                expr(*inv.rep) + "), " +
                                planAliases[inv.binding] + ")");
            }
            if (!accAlias.empty()) {
                terms.push_back("::cp3::runtime::arith::toInt64Exact((" +
                                expr(*plan->accumulatorRep) + "), " +
                                accAlias + ")");
            }
            for (const auto& constraint : plan->affineConstraints) {
                std::string term = "(";
                bool first = true;
                const auto addPart = [&](const std::string& part) {
                    if (!first) term += " + ";
                    first = false;
                    term += part;
                };
                if (constraint.counterCoeff != 0) {
                    addPart("(__int128)" + ullAbs(constraint.counterCoeff) +
                            " * " + counterAbs128);
                }
                for (const auto& [binding, coeff] : constraint.invCoeffs) {
                    const auto alias = planAliases.find(binding);
                    if (alias == planAliases.end() || coeff == 0) continue;
                    addPart("(__int128)" + ullAbs(coeff) + " * " +
                            abs128(alias->second));
                }
                addPart("(__int128)" +
                        std::to_string(constraint.constAbs));
                term += " <= (__int128)9007199254740992)";
                terms.push_back(term);
            }
            if (!accAlias.empty()) {
                const std::string trips =
                    "((__int128)" + boundIntText + " - (__int128)" +
                    counterAlias + ")";
                terms.push_back("(((" + trips + ") > 0 ? (" + trips +
                                ") : (__int128)0) * (__int128)255 + " +
                                abs128(accAlias) +
                                " <= (__int128)9007199254740992)");
            }
            if (plan->siteReceiver) {
                terms.push_back(
                    plan->boundLiteral
                        ? "(" + std::to_string(plan->boundValue) +
                              " <= static_cast<double>(" + recvName +
                              ".size()))"
                        : "((" + expr(*plan->boundRep) +
                              ") == static_cast<double>(" + recvName +
                              ".size()))");
            }
            if (plan->minSiteOffset < 0) {
                terms.push_back(counterAlias + " >= std::int64_t(" +
                                std::to_string(-plan->minSiteOffset) + ")");
            }
            std::string okText;
            for (const std::string& term : terms) {
                if (!okText.empty()) okText += " && ";
                okText += term;
            }
            if (okText.empty()) okText = "true";
            needsArith_ = true;
            std::string tb;
            line(tb, indent, "{");
            if (plan->siteReceiver) {
                line(tb, indent + 1,
                     "const std::string& " + recvName + " = (" +
                         expr(*plan->siteReceiver) + ");");
                line(tb, indent + 1,
                     "const char* const " + dataName + " = " + recvName +
                         ".data();");
            }
            line(tb, indent + 1,
                 "std::int64_t " + counterAlias + " = 0;");
            if (!plan->boundLiteral) {
                line(tb, indent + 1,
                     "std::int64_t " + boundAlias + " = 0;");
            }
            for (const auto& inv : plan->invariants) {
                line(tb, indent + 1,
                     "std::int64_t " + planAliases[inv.binding] + " = 0;");
            }
            if (!accAlias.empty()) {
                line(tb, indent + 1, "std::int64_t " + accAlias + " = 0;");
            }
            line(tb, indent + 1,
                 "const bool " + okName + " = " + okText + ";");
            line(tb, indent + 1, "if (" + okName + ") {");
            emitPushReserveHint(w, tb, indent + 2);
            const std::string breakLabel = freshLabel("l64_while_end_");
            const std::string continueLabel = freshLabel("l64_while_next_");
            line(tb, indent + 2,
                 "while (" + counterAlias +
                     (plan->boundInclusive ? " <= " : " < ") + boundIntText +
                     ") {");
            pushFlowFrame(true, breakLabel, continueLabel, jsLabel);
            line(tb, indent + 3, "{");
            pushScope();
            const ActiveLoopInt64 savedActive = activeLoopInt64_;
            {
                ActiveLoopInt64 active;
                active.active = true;
                active.loopNode = plan->loopNode;
                active.aliases = planAliases;
                active.appendNodes = plan->appendNodes;
                active.accumulateNodes = plan->accumulateNodes;
                active.counterBinding = plan->counterBinding;
                active.counterAlias = counterAlias;
                active.accumulatorBinding = plan->accumulatorBinding;
                active.accumulatorAlias = accAlias;
                active.snapshotData = dataName;
                activeLoopInt64_ = active;
            }
            {
                const auto& block =
                    static_cast<const BlockStatement&>(*w.body);
                for (std::size_t i = 0; i + 1 < block.body.size(); ++i) {
                    if (block.body[i]) {
                        stmt(*block.body[i], tb, indent + 4);
                    }
                }
            }
            const bool failed = activeLoopInt64_.failed;
            activeLoopInt64_ = savedActive;
            popScope();
            line(tb, indent + 3, "}");
            line(tb, indent + 3, counterAlias + " += 1;");
            line(tb, indent + 3, continueLabel + ": ;");
            popFlowFrame();
            line(tb, indent + 2, "}");
            line(tb, indent + 2, breakLabel + ": ;");
            line(tb, indent + 2,
                 "(" + expr(*plan->counterRep) +
                     " = static_cast<double>(" + counterAlias + "));");
            if (!accAlias.empty()) {
                line(tb, indent + 2,
                     "(" + expr(*plan->accumulatorRep) +
                         " = static_cast<double>(" + accAlias + "));");
            }
            line(tb, indent + 1, "}");
            if (!failed) {
                out += tb;
                line(out, indent + 1, "else {");
                ++loopInt64Suppress_;
                emitWhile(w, jsLabel, out, indent + 2);
                --loopInt64Suppress_;
                line(out, indent + 1, "}");
                line(out, indent, "}");
            } else {
                ++loopInt64Suppress_;
                emitWhile(w, jsLabel, out, indent);
                --loopInt64Suppress_;
            }
            return continueLabel;
        }
    }
    // Regular-array loop snapshot (proof above): a `while` carries no init
    // in its own node, so the start cannot be proven here - the entry flag
    // re-checks `counter >= 0` (and integrality for a `number` counter) at
    // runtime and the sites fall back to the checked accessors, D99
    // included, when it is false. For the pre-v4 shapes the designated
    // increment must be the body's last statement, the one counter write
    // in the body, so every access in an iteration still sees the counter
    // the condition tested; the v4 identifier-bound and conjunction
    // shapes instead require each counter's sole statement-level
    // increment outside any nested loop, with the scan rejecting every
    // matching access after it (see the plan lambda).
    // Counted-loop condition proof (support/int/loop_proof): when the head
    // test `x < B` (or mirror) proves the body's sole unit step cannot
    // overflow, record its checked node so the assignment/update/binary
    // emitters drop the dead `checked::add`/`sub`. The facts lambda answers
    // only what the Generator knows (env binding, shared cell, ref
    // parameters); until runUnit populates `refParamBindings_` the scan
    // stays silent and every checked form is kept.
    if (refParamBindingsPopulated_) {
        if (const auto proof = detail::loopProvenNoOverflowIncrement(
                w, sema_,
                [this](const std::string& name, std::uint32_t declId) {
                    detail::CounterBindingFacts facts;
                    if (const auto binding = lookup(name)) {
                        facts.found = true;
                        facts.global = binding->global;
                        // `isCell` only sees the CURRENT frame's cells;
                        // inside a nested arrow an outer-frame cellified
                        // counter would read cell=false. The binding's own
                        // cell flag is frame-accurate.
                        facts.cell = binding->cell;
                    }
                    facts.cell = facts.cell || isCell(name);
                    facts.refParam =
                        refParamBindings_.count(declId) != 0;
                    facts.isParam =
                        paramBindings_.count(declId) != 0;
                    return facts;
                })) {
            loopProvenNoOverflow_.insert(proof->checkedNode);
            if (proof->secondCheckedNode) {
                loopProvenNoOverflow_.insert(*proof->secondCheckedNode);
            }
        }
    }
    // Parallel-array init fill -> resize: a counted while whose body
    // only pushes loop-invariant values (once per receiver per
    // iteration) and increments the counter becomes one resize per
    // array plus the counter's final value, replacing millions of
    // push_backs with vector resizes. Fail-closed on every other shape;
    // skipped under int64 modes and for rolling-claimed loops (the
    // shrunk-init intercept below owns those).
    if (!intOn() && loopInt64Suppress_ == 0 && !activeLoopInt64_.active &&
        int64Loops_.count(w.nodeId) == 0 && !fastScope) {
        bool rollingClaimed = false;
        for (const auto& planEntry : rollingPlans_) {
            if (planEntry.second.initWhileNode == w.nodeId ||
                planEntry.second.outerWhileNode == w.nodeId) {
                rollingClaimed = true;
                break;
            }
        }
        struct ResizeFill {
            const Identifier* receiver;
            const Expr* value;
        };
        std::vector<ResizeFill> fills;
        const Identifier* counterId = nullptr;
        const Expr* boundExpr = nullptr;
        bool lessEqual = false;
        bool shapeOk = false;
        if (!rollingClaimed && w.condition && w.body &&
            w.body->kind == NodeKind::BlockStatement &&
            w.condition->kind == NodeKind::BinaryExpr) {
            const auto& cond = static_cast<const BinaryExpr&>(*w.condition);
            if ((cond.op == BinaryOp::LessThan ||
                 cond.op == BinaryOp::LessThanEqual) &&
                cond.left && cond.left->kind == NodeKind::Identifier &&
                cond.right &&
                (cond.right->kind == NodeKind::Identifier ||
                 cond.right->kind == NodeKind::NumberLiteral)) {
                counterId = &static_cast<const Identifier&>(*cond.left);
                boundExpr = cond.right.get();
                lessEqual = cond.op == BinaryOp::LessThanEqual;
                shapeOk = true;
            }
        }
        if (shapeOk) {
            std::uint32_t counterBinding = 0;
            if (const auto b =
                    sema_.resolvedBindings.find(counterId->nodeId);
                b != sema_.resolvedBindings.end()) {
                counterBinding = b->second;
            }
            const std::string boundName =
                boundExpr->kind == NodeKind::Identifier
                    ? static_cast<const Identifier&>(*boundExpr).name
                    : std::string();
            // A push value is loop-invariant when it is built from
            // literals and identifiers other than the counter, the
            // bound, and the pushed receivers, with no calls, member or
            // index reads, writes, or captures anywhere inside it.
            const std::function<bool(const Expr&)> valuePure =
                [&](const Expr& e) -> bool {
                switch (e.kind) {
                    case NodeKind::NumberLiteral:
                    case NodeKind::StringLiteral:
                    case NodeKind::BoolLiteral:
                    case NodeKind::NullLiteral:
                    case NodeKind::UndefinedLiteral:
                        return true;
                    case NodeKind::Identifier: {
                        const std::string& n =
                            static_cast<const Identifier&>(e).name;
                        if (n == counterId->name || n == boundName) {
                            return false;
                        }
                        for (const auto& f : fills) {
                            if (f.receiver->name == n) return false;
                        }
                        return true;
                    }
                    case NodeKind::UnaryExpr: {
                        const auto& u = static_cast<const UnaryExpr&>(e);
                        return u.operand && valuePure(*u.operand);
                    }
                    case NodeKind::BinaryExpr:
                    case NodeKind::LogicalExpr: {
                        const Expr* l = e.kind == NodeKind::BinaryExpr
                                            ? static_cast<const BinaryExpr&>(e)
                                                  .left.get()
                                            : static_cast<const LogicalExpr&>(e)
                                                  .left.get();
                        const Expr* r = e.kind == NodeKind::BinaryExpr
                                            ? static_cast<const BinaryExpr&>(e)
                                                  .right.get()
                                            : static_cast<const LogicalExpr&>(e)
                                                  .right.get();
                        return l && r && valuePure(*l) && valuePure(*r);
                    }
                    case NodeKind::ConditionalExpr: {
                        const auto& c =
                            static_cast<const ConditionalExpr&>(e);
                        return c.condition && c.whenTrue && c.whenFalse &&
                               valuePure(*c.condition) &&
                               valuePure(*c.whenTrue) &&
                               valuePure(*c.whenFalse);
                    }
                    default:
                        return false;
                }
            };
            const auto& block = static_cast<const BlockStatement&>(*w.body);
            bool sawIncrement = false;
            for (const StmtPtr& stmtPtr : block.body) {
                if (!stmtPtr ||
                    stmtPtr->kind == NodeKind::EmptyStatement) {
                    continue;
                }
                if (sawIncrement ||
                    stmtPtr->kind != NodeKind::expressionstatement) {
                    shapeOk = false;
                    break;
                }
                const auto& es =
                    static_cast<const expressionstatement&>(*stmtPtr);
                if (!es.expression) {
                    shapeOk = false;
                    break;
                }
                const Expr* e = es.expression.get();
                if (snapshotIncrementTarget(e, sema_, counterBinding,
                                            counterId->name)) {
                    sawIncrement = true;
                    continue;
                }
                if (e->kind != NodeKind::CallExpr) {
                    shapeOk = false;
                    break;
                }
                const auto& call = static_cast<const CallExpr&>(*e);
                if (call.optional) {
                    shapeOk = false;
                    break;
                }
                if (!call.callee ||
                    call.callee->kind != NodeKind::MemberExpr ||
                    call.arguments.size() != 1 ||
                    !call.arguments.front() ||
                    call.arguments.front()->kind ==
                        NodeKind::SpreadElement) {
                    shapeOk = false;
                    break;
                }
                const auto& method =
                    static_cast<const MemberExpr&>(*call.callee);
                if (method.optional || method.property != "push" ||
                    !method.object ||
                    method.object->kind != NodeKind::Identifier) {
                    shapeOk = false;
                    break;
                }
                const auto* receiver =
                    &static_cast<const Identifier&>(*method.object);
                if (receiver->name == counterId->name ||
                    receiver->name == boundName) {
                    shapeOk = false;
                    break;
                }
                bool dup = false;
                for (const auto& f : fills) {
                    if (f.receiver->name == receiver->name) dup = true;
                }
                const auto recvBinding = lookup(receiver->name);
                if (dup || !recvBinding || recvBinding->cell ||
                    classify(recvBinding->type).shape != Shape::Array ||
                    !valuePure(*call.arguments.front())) {
                    shapeOk = false;
                    break;
                }
                fills.push_back({receiver, call.arguments.front().get()});
            }
            if (!sawIncrement || fills.empty()) shapeOk = false;
        }
        if (shapeOk) {
            const std::string breakLabel = freshLabel("while_end_");
            const std::string continueLabel = freshLabel("while_next_");
            pushFlowFrame(true, breakLabel, continueLabel, jsLabel);
            const std::string counterText = expr(*counterId);
            const std::string boundText = expr(*boundExpr);
            const std::string trips =
                lessEqual
                    ? "((" + boundText + " - " + counterText + ") + 1)"
                    : "(" + boundText + " - " + counterText + ")";
            line(out, indent,
                 "if (" + counterText + (lessEqual ? " <= " : " < ") +
                     boundText + ") {");
            for (const auto& fill : fills) {
                const std::string recv = expr(*fill.receiver);
                line(out, indent + 1,
                     recv + "->resize(" + recv + "->size() + " + trips +
                         ", " + expr(*fill.value) + ");");
            }
            line(out, indent + 1,
                 counterText + " = " + boundText +
                     (lessEqual ? " + 1" : "") + ";");
            line(out, indent, "}");
            popFlowFrame();
            line(out, indent, breakLabel + ": ;");
            return continueLabel;
        }
    }
    const auto counter = int64Loops_.find(w.nodeId);
    const TopInt64Binding* const entryCounter =
        counter != int64Loops_.end() ? counter->second : nullptr;
    std::string dotGuard;
    std::vector<ArraySnapshotPlan> snapshotPlans = [&]() {
        if (!w.condition || !w.body ||
            w.body->kind != NodeKind::BlockStatement) {
            return std::vector<ArraySnapshotPlan>{};
        }
        const auto& block = static_cast<const BlockStatement&>(*w.body);
        // The entry-counter pass already owns these loops' increments.
        // Consider only possible unit-step dot products for versioning.
        if (entryCounter && (entryCounter->step != 1 || entryCounter->start != 0 ||
                             block.body.size() != 2 || fastScope))
            return std::vector<ArraySnapshotPlan>{};
        // Reverse dual-counter interception, tried FIRST: `up < down`
        // (or `down > up`) over two plain identifiers with a sole `+1`
        // step for `up` and a sole `-1` step for `down` (distinct
        // nodes). Once that full shape matches, the loop is committed
        // to this path and never falls through to the v4
        // identifier-bound path. A condition whose putative bound has
        // no descending step is outside the admitted shape and falls
        // through unchanged: the v4 path can only succeed when its
        // bound is unwritten in the body, so no descending step can
        // exist in a loop the fallthrough could have admitted, and
        // committing on the steps therefore loses nothing. Reverse
        // plans are snapshot-once: a body call the once scan rejects
        // keeps the checked accessors - the volatile tier never
        // retries a reverse plan (and, by the commitment above, the
        // v4 volatile retry never sees the loop either).
        if (const auto reverse = parseSnapshotReverseCondition(
                w.condition.get(), sema_)) {
            const Expr* const upStep = snapshotFindSoleStep(
                *w.body, sema_, reverse->upBinding, reverse->up->name, 1);
            const Expr* const downStep = snapshotFindSoleStep(
                *w.body, sema_, reverse->downBinding, reverse->down->name,
                -1);
            if (upStep != nullptr && downStep != nullptr &&
                upStep->nodeId != downStep->nodeId) {
                Type upType = effectiveType(*reverse->up);
                if (upType.isLiteral()) {
                    upType = upType.literalBaseType();
                }
                const bool upNumber = upType.kind == TypeKind::F64;
                const bool upNativeInt =
                    upType.kind == TypeKind::Native &&
                    isNativeInteger(upType);
                Type downType = effectiveType(*reverse->down);
                if (downType.isLiteral()) {
                    downType = downType.literalBaseType();
                }
                const bool downNumber = downType.kind == TypeKind::F64;
                const bool downNativeInt =
                    downType.kind == TypeKind::Native &&
                    isNativeInteger(downType);
                if ((!upNumber && !upNativeInt) ||
                    (!downNumber && !downNativeInt)) {
                    return std::vector<ArraySnapshotPlan>{};
                }
                SnapshotReverseReceiverScan receiverScan(
                    sema_, reverse->upBinding, reverse->downBinding);
                receiverScan.walk(*w.body);
                std::vector<ArraySnapshotPlan> plans;
                for (const SnapshotReverseReceiverScan::Candidate&
                         candidate : receiverScan.candidates) {
                    if (!candidate.hasUp || !candidate.hasDown) continue;
                    if (candidate.binding == reverse->upBinding ||
                        candidate.binding == reverse->downBinding) {
                        continue;
                    }
                    constexpr std::int64_t kExtremeLimit =
                        std::int64_t{2147483648LL};
                    if (candidate.upMin < -kExtremeLimit ||
                        candidate.upMin > kExtremeLimit ||
                        candidate.upMax < -kExtremeLimit ||
                        candidate.upMax > kExtremeLimit ||
                        candidate.downMin < -kExtremeLimit ||
                        candidate.downMin > kExtremeLimit ||
                        candidate.downMax < -kExtremeLimit ||
                        candidate.downMax > kExtremeLimit) {
                        continue;
                    }
                    Type receiverType = effectiveType(*candidate.id);
                    if (receiverType.isLiteral()) {
                        receiverType = receiverType.literalBaseType();
                    }
                    if (receiverType.kind != TypeKind::Array ||
                        receiverType.isUnion() ||
                        receiverType.isNullable()) {
                        continue;
                    }
                    // `bool` has no addressable element storage (see
                    // the v1-v4 twin below).
                    Type elementType = arrayElemOf(receiverType);
                    if (elementType.isLiteral()) {
                        elementType = elementType.literalBaseType();
                    }
                    if (elementType.kind == TypeKind::Boolean) continue;
                    CppInfo elementInfo;
                    if (!arrayElementInfo(arrayElemOf(receiverType),
                                          elementInfo) ||
                        elementInfo.cpp.empty() ||
                        isStackValueArray(*candidate.id)) {
                        continue;
                    }
                    const auto receiverEnv = lookup(candidate.id->name);
                    if (receiverEnv && receiverEnv->cell) continue;
                    if (narrowU8ArrayDecls_.count(candidate.binding) != 0) {
                        continue;
                    }
                    std::unordered_map<std::uint32_t, bool> pureLeafCache;
                    ArraySnapshotScan scan(
                        sema_, candidate.binding, candidate.id->name,
                        reverse->upBinding, reverse->up->name,
                        candidate.upMin, candidate.upMax, upStep->nodeId,
                        [this](const std::string& name) {
                            return hasValueBinding(name);
                        },
                        [this, &pureLeafCache,
                         receiverBinding = candidate.binding,
                         upBinding = reverse->upBinding,
                         downBinding = reverse->downBinding](
                            const Identifier& callee) {
                            return snapshotPureLeafCallee(
                                callee, sema_, functionDecls_,
                                numericConstBindings_,
                                [this](const std::string& name) {
                                    return hasValueBinding(name);
                                },
                                [this](const std::string& name) {
                                    return functions_.count(name) == 0 &&
                                           importBindings_.count(name) == 0 &&
                                           !hasValueBinding(name);
                                },
                                receiverBinding, upBinding, downBinding,
                                pureLeafCache);
                        },
                        nullptr, false, nullptr, 0, std::string(), false,
                        reverse->downBinding, reverse->down->name,
                        candidate.downMin, candidate.downMax,
                        downStep->nodeId);
                    scan.walk(*w.body);
                    // Snapshot-once acceptance only: exactly one write
                    // per counter (its designated step), both steps
                    // seen, and at least one matching site per counter.
                    // No volatile retry for a reverse plan.
                    if (scan.reject || scan.counterWrites != 1 ||
                        scan.counterWrites2 != 1 || !scan.designatedSeen ||
                        !scan.designatedSeen2 ||
                        !(scan.hasMatchingRead || scan.hasMatchingWrite) ||
                        !(scan.hasMatchingRead2 ||
                          scan.hasMatchingWrite2)) {
                        continue;
                    }
                    ArraySnapshotPlan plan;
                    const std::string planSuffix =
                        plans.empty()
                            ? std::string()
                            : "_" + std::to_string(plans.size());
                    plan.dataName = "cp3_arr_data_" +
                                    std::to_string(w.nodeId) + planSuffix;
                    plan.gateName = "cp3_arr_snap_ok_" +
                                    std::to_string(w.nodeId) + planSuffix;
                    plan.receiverText = mapIdent(candidate.id->name);
                    if (receiverEnv && receiverEnv->global) {
                        plan.receiverText =
                            moduleRef(candidate.id->name);
                    }
                    plan.elemCpp = elementInfo.cpp;
                    plan.receiverBinding = candidate.binding;
                    plan.counterBinding = reverse->upBinding;
                    plan.minOffset = candidate.upMin;
                    plan.maxOffset = candidate.upMax;
                    plan.hasWrite =
                        scan.hasMatchingWrite || scan.hasMatchingWrite2;
                    plan.hasBase = false;
                    plan.exactReduction = false;
                    plan.literalBound = false;
                    plan.boundValue = 0;
                    plan.volatileRefresh = false;
                    plan.hasSecondCounter = true;
                    plan.counterBinding2 = reverse->downBinding;
                    plan.minOffset2 = candidate.downMin;
                    plan.maxOffset2 = candidate.downMax;
                    plan.counterText = expr(*reverse->up);
                    // The single combined gate: `down` reaches the
                    // receiver size only through `up + upMax` (integer
                    // `up <= down - 1` under the condition) and
                    // `down + downMax`, so K covers both; the up
                    // threshold lower-bounds `up` sites directly and
                    // `down` sites through `down > up`.
                    std::int64_t thrUp = 0;
                    if (candidate.upMin < 0 &&
                        -candidate.upMin > thrUp) {
                        thrUp = -candidate.upMin;
                    }
                    if (candidate.downMin < -1 &&
                        -candidate.downMin - 1 > thrUp) {
                        thrUp = -candidate.downMin - 1;
                    }
                    const std::int64_t gateK =
                        candidate.downMax > candidate.upMax - 1
                            ? candidate.downMax
                            : candidate.upMax - 1;
                    const auto startText =
                        [this](const Identifier* id, bool isNumber,
                               std::int64_t thr) {
                            const std::string text = expr(*id);
                            if (isNumber) {
                                return "(" + text + " >= " +
                                       std::to_string(thr) +
                                       ".0 && " + text +
                                       " == std::trunc(" + text + "))";
                            }
                            return "(" + text + " >= " +
                                   std::to_string(thr) + ")";
                        };
                    const std::string upStart =
                        startText(reverse->up, upNumber, thrUp);
                    const std::string downStart =
                        startText(reverse->down, downNumber, 0);
                    std::string kTerm;
                    if (gateK > 0) {
                        kTerm = " + " + std::to_string(gateK);
                    } else if (gateK < 0) {
                        kTerm = " - " + std::to_string(-gateK);
                    }
                    plan.gateText =
                        "(" + upStart + " && " + downStart + " && " +
                        "(static_cast<double>(" + expr(*reverse->down) +
                        ")" + kTerm +
                        " < static_cast<double>((" + plan.receiverText +
                        " ? (*" + plan.receiverText + ").size() : 0)))" +
                        ")";
                    plans.push_back(std::move(plan));
                }
                return plans;
            }
        }
        const auto conditions = parseSnapshotConditions(
            w.condition.get(), sema_, numericConstBindings_);
        if (!conditions) return std::vector<ArraySnapshotPlan>{};
        // The pre-v4 shapes (a single `.length`/literal-bound condition)
        // keep the last-statement increment proof exactly as before.
        // Identifier bounds and two-counter conjunctions use the relaxed
        // placement: each counter's sole statement-level increment
        // anywhere in the body outside a nested loop
        // (snapshotFindSoleIncrement), with ArraySnapshotScan rejecting
        // any matching access after that increment in walk order.
        const bool useRelaxed =
            conditions->size() > 1 || (*conditions)[0].identifierBound;
        std::vector<const Expr*> increments;
        if (!useRelaxed) {
            if (block.body.empty() || !block.body.back() ||
                block.body.back()->kind != NodeKind::expressionstatement) {
                return std::vector<ArraySnapshotPlan>{};
            }
            const auto& incrementStmt =
                static_cast<const expressionstatement&>(*block.body.back());
            const Expr* increment = incrementStmt.expression.get();
            if (!snapshotIncrementTarget(increment, sema_,
                                         (*conditions)[0].counterBinding,
                                         (*conditions)[0].counter->name)) {
                return std::vector<ArraySnapshotPlan>{};
            }
            increments.push_back(increment);
        } else {
            std::unordered_set<std::uint32_t> incrementNodes;
            for (const SnapshotCondition& each : *conditions) {
                const Expr* increment = snapshotFindSoleIncrement(
                    *w.body, sema_, each.counterBinding, each.counter->name);
                if (increment == nullptr ||
                    !incrementNodes.insert(increment->nodeId).second) {
                    return std::vector<ArraySnapshotPlan>{};
                }
                increments.push_back(increment);
            }
        }
        // Per-condition counter/bound validation. Any failure rejects
        // the whole collection (fail-closed).
        std::vector<char> counterNumbers;
        std::vector<char> boundSigned;    // identifier bound gates `>= 0`
        std::vector<char> boundIsNumber;  // ... spelled `>= 0.0` for double
        for (const SnapshotCondition& each : *conditions) {
            Type counterType = effectiveType(*each.counter);
            if (counterType.isLiteral()) {
                counterType = counterType.literalBaseType();
            }
            const bool counterNumber = counterType.kind == TypeKind::F64;
            const bool counterNativeInt =
                counterType.kind == TypeKind::Native &&
                isNativeInteger(counterType);
            if (!counterNumber && !counterNativeInt) {
                return std::vector<ArraySnapshotPlan>{};
            }
            counterNumbers.push_back(counterNumber ? 1 : 0);
            bool signedBound = false;
            bool numberBound = false;
            if (each.identifierBound) {
                if (each.boundExpr == nullptr || each.boundBinding == 0) {
                    return std::vector<ArraySnapshotPlan>{};
                }
                for (const SnapshotCondition& other : *conditions) {
                    if (each.boundBinding == other.counterBinding ||
                        (other.receiver != nullptr &&
                         each.boundBinding == other.receiverBinding)) {
                        return std::vector<ArraySnapshotPlan>{};
                    }
                }
                Type boundType = effectiveType(*each.boundExpr);
                if (boundType.isLiteral()) {
                    boundType = boundType.literalBaseType();
                }
                numberBound = boundType.kind == TypeKind::F64;
                const auto* boundNative =
                    boundType.kind == TypeKind::Native
                        ? nativeById(boundType.name)
                        : nullptr;
                const bool nativeBoundInt =
                    boundNative != nullptr && isNativeInteger(boundType);
                if (!numberBound && !nativeBoundInt) {
                    return std::vector<ArraySnapshotPlan>{};
                }
                signedBound =
                    numberBound ||
                    (boundNative != nullptr && boundNative->isSigned);
            } else if (each.receiver != nullptr) {
                for (const SnapshotCondition& other : *conditions) {
                    if (each.receiverBinding == other.counterBinding) {
                        return std::vector<ArraySnapshotPlan>{};
                    }
                }
            }
            boundSigned.push_back(signedBound ? 1 : 0);
            boundIsNumber.push_back(numberBound ? 1 : 0);
        }
        // Receivers, per condition: v1 names one in the condition (the
        // `.length` bound); v2/v4 (literal/identifier bound) discovers
        // candidates from the body's matching index sites,
        // invariant-base sites included. Every candidate faces the same
        // type checks and the full body scan; every candidate that
        // proves takes a plan (multi-receiver - the embedding inner
        // loop snapshots corpus and queries in one loop), the rest keep
        // the checked accessors. A `.length`-bound condition proves the
        // range only for its own receiver, for that condition's counter.
        // Dispatch registers one snapshot per receiver binding, so a
        // receiver indexed by both conjunction counters keeps the first
        // proving plan (in condition order) and its other-counter sites
        // keep the checked accessors.
        struct SnapshotCandidateItem {
            std::size_t conditionIndex = 0;
            SnapshotReceiverScan::Candidate candidate;
        };
        std::vector<SnapshotCandidateItem> items;
        for (std::size_t condIdx = 0; condIdx < conditions->size();
             ++condIdx) {
            const SnapshotCondition& each = (*conditions)[condIdx];
            SnapshotReceiverScan receiverScan(sema_, each.counterBinding, 0,
                                             each.condOffset);
            receiverScan.walk(*w.body);
            for (const SnapshotReceiverScan::Candidate& candidate :
                 receiverScan.candidates) {
                if (each.receiver != nullptr &&
                    candidate.binding != each.receiverBinding) {
                    continue;
                }
                items.push_back(SnapshotCandidateItem{condIdx, candidate});
            }
        }
        std::unordered_set<std::uint32_t> plannedReceivers;
        std::vector<ArraySnapshotPlan> plans;
        for (const SnapshotCandidateItem& item : items) {
            const SnapshotCondition* condition =
                &(*conditions)[item.conditionIndex];
            const Expr* increment = increments[item.conditionIndex];
            const bool counterNumber =
                counterNumbers[item.conditionIndex] != 0;
            const SnapshotReceiverScan::Candidate& receiver = item.candidate;
            if (plannedReceivers.count(receiver.binding) != 0) continue;
            if (condition->identifierBound &&
                condition->boundBinding == receiver.binding) {
                continue;
            }
            Type receiverType = effectiveType(*receiver.id);
            if (receiverType.isLiteral()) {
                receiverType = receiverType.literalBaseType();
            }
            if (receiverType.kind != TypeKind::Array ||
                receiverType.isUnion() || receiverType.isNullable()) {
                continue;
            }
            // `bool` has no addressable element storage: std::vector<bool>
            // is the bit-packed specialization whose data() is deleted -
            // the only E for which a vector's data() is deleted - so a
            // bool array never takes a snapshot.
            Type elementType = arrayElemOf(receiverType);
            if (elementType.isLiteral()) {
                elementType = elementType.literalBaseType();
            }
            if (elementType.kind == TypeKind::Boolean) continue;
            CppInfo elementInfo;
            if (!arrayElementInfo(arrayElemOf(receiverType), elementInfo) ||
                elementInfo.cpp.empty() || isStackValueArray(*receiver.id)) {
                continue;
            }
            const auto receiverEnv = lookup(receiver.id->name);
            if (receiverEnv && receiverEnv->cell) continue;
            // A narrowed byte array's storage is Array<std::uint8_t>
            // while its cp3 element type is i64/number: the snapshot's
            // element pointer would mismatch the storage (UB) - skip.
            if (narrowU8ArrayDecls_.count(receiver.binding) != 0) continue;
            // Invariant-base form (v3): the base subtree must be pure
            // (snapshotBaseAdmitted), numeric-typed at the root, and
            // outside checked-int mode, where evaluating it once before
            // the loop could trap on an iteration the original per-site
            // evaluations never reached. Its bindings must also be
            // unwritten in the body (checked against the scan below).
            std::vector<std::uint32_t> baseBindings;
            std::unordered_set<std::string> baseNames;
            if (receiver.hasBase) {
                const std::unordered_set<std::uint32_t> noForbidden;
                if (intOn() ||
                    !snapshotBaseAdmitted(receiver.base, sema_,
                                          condition->counterBinding,
                                          receiver.binding, noForbidden,
                                          baseBindings)) {
                    continue;
                }
                snapshotBaseNames(receiver.base, baseNames);
                Type baseType = effectiveType(*receiver.base);
                if (baseType.isLiteral()) {
                    baseType = baseType.literalBaseType();
                }
                if (baseType.kind != TypeKind::F64 &&
                    !(baseType.kind == TypeKind::Native &&
                      isNativeInteger(baseType))) {
                    continue;
                }
            }
            const std::string boundName =
                condition->identifierBound && condition->boundExpr != nullptr
                    ? static_cast<const Identifier&>(*condition->boundExpr)
                          .name
                    : std::string();
            std::unordered_map<std::uint32_t, bool> pureLeafCache;
            ArraySnapshotScan scan(
                sema_, receiver.binding, receiver.id->name,
                condition->counterBinding, condition->counter->name, 0,
                condition->condOffset, increment->nodeId,
                [this](const std::string& name) {
                    return hasValueBinding(name);
                },
                [this, &pureLeafCache, receiverBinding = receiver.binding,
                 counterBinding = condition->counterBinding](
                    const Identifier& callee) {
                    return snapshotPureLeafCallee(
                        callee, sema_, functionDecls_, numericConstBindings_,
                        [this](const std::string& name) {
                            return hasValueBinding(name);
                        },
                        [this](const std::string& name) {
                            return functions_.count(name) == 0 &&
                                   importBindings_.count(name) == 0 &&
                                   !hasValueBinding(name);
                        },
                        receiverBinding, counterBinding, 0, pureLeafCache);
                },
                receiver.base, receiver.hasBase, nullptr,
                condition->identifierBound ? condition->boundBinding : 0,
                boundName);
            scan.walk(*w.body);
            const bool onceAccepted =
                !scan.reject && scan.counterWrites == 1 &&
                scan.designatedSeen &&
                (scan.hasMatchingRead || scan.hasMatchingWrite);
            // Volatile fallback tier: retry ONLY when the once scan's
            // rejection was its CallExpr disqualification
            // (`rejectedByCall`). The volatile scan re-derives every
            // other disqualifier and adds its site rules, so a loop
            // rejected for anything else still fails closed here.
            std::optional<ArraySnapshotScan> volatileScan;
            bool volatileRefresh = false;
            if (!onceAccepted && scan.reject && scan.rejectedByCall) {
                volatileScan.emplace(
                    sema_, receiver.binding, receiver.id->name,
                    condition->counterBinding, condition->counter->name, 0,
                    condition->condOffset, increment->nodeId,
                    [this](const std::string& name) {
                        return hasValueBinding(name);
                    },
                    std::function<bool(const Identifier&)>{}, receiver.base,
                    receiver.hasBase, nullptr,
                    condition->identifierBound ? condition->boundBinding : 0,
                    boundName, true);
                volatileScan->walk(*w.body);
                volatileRefresh =
                    !volatileScan->reject &&
                    volatileScan->counterWrites == 1 &&
                    volatileScan->designatedSeen &&
                    (volatileScan->hasMatchingRead ||
                     volatileScan->hasMatchingWrite);
            }
            if (!onceAccepted && !volatileRefresh) {
                continue;
            }
            const ArraySnapshotScan& activeScan =
                volatileRefresh ? *volatileScan : scan;
            bool baseWritten = false;
            for (const std::uint32_t binding : baseBindings) {
                if (activeScan.writtenBindings.count(binding) != 0) {
                    baseWritten = true;
                    break;
                }
            }
            if (!baseWritten) {
                // Name fallback: plain writes carry no recorded binding.
                for (const std::string& name : baseNames) {
                    if (activeScan.writtenNames.count(name) != 0) {
                        baseWritten = true;
                        break;
                    }
                }
            }
            if (baseWritten) continue;
            // v4 identifier-bound invariance: the scan's bound tracking
            // rejects plain writes and shadow declarations, but a
            // for-of/for-in left write is only recorded in the written
            // sets - check them explicitly (binding + name fallback).
            if (condition->identifierBound &&
                (activeScan.writtenBindings.count(
                     condition->boundBinding) != 0 ||
                 activeScan.writtenNames.count(boundName) != 0)) {
                continue;
            }
            // Exact-reduction eligibility (#29b): f64 receiver, literal
            // bound (the trip cap), no writes through the snapshot, the
            // single-receiver sum shape above, and the whole-program
            // exact-contents proof (snapshotExactReductionProven). Never
            // on the v4 relaxed placement, whose shape this scan and the
            // trip-cap argument above do not cover.
            bool exactReduction = false;
            if (!volatileRefresh && !useRelaxed &&
                elementInfo.cpp == "double" && condition->literalBound &&
                !activeScan.hasMatchingWrite) {
                SnapshotExactSumScan exactScan(
                    sema_, receiver.binding, condition->counterBinding, 0,
                    condition->condOffset, receiver.base, receiver.hasBase,
                    increment);
                exactScan.walk(*w.body);
                if (exactScan.proven && exactScan.receiverReads == 1 &&
                    exactScan.sumAssignments == 1 &&
                    exactScan.readNode != 0 &&
                    exactScan.readNode == exactScan.sumReadNode &&
                    condition->boundValue > 0) {
                    // Trip count for a while loop is boundValue - start, and
                    // the start is not provable here (no init in the node;
                    // a negative start makes trips exceed boundValue while
                    // the compile-time pragma would still reassociate).
                    // Pass 0 (wrapper rejects) until a start proof exists;
                    // the for-loop twin below subtracts its proven start.
                    exactReduction = snapshotExactReductionProven(
                        currentProgram_, sema_, receiver.binding, 0);
                }
            }
            ArraySnapshotPlan plan;
            const std::string planSuffix =
                plans.empty()
                    ? std::string()
                    : "_" + std::to_string(plans.size());
            plan.dataName =
                "cp3_arr_data_" + std::to_string(w.nodeId) + planSuffix;
            plan.gateName =
                "cp3_arr_snap_ok_" + std::to_string(w.nodeId) + planSuffix;
            const std::string counterText = expr(*condition->counter);
            plan.gateText = counterNumber
                ? "(" + counterText + " >= 0.0 && " + counterText +
                      " == std::trunc(" + counterText + "))"
                : "(" + counterText + " >= 0)";
            plan.receiverText = mapIdent(receiver.id->name);
            if (receiverEnv && receiverEnv->global) {
                plan.receiverText = moduleRef(receiver.id->name);
            }
            plan.hasBase = receiver.hasBase;
            if (receiver.hasBase) plan.baseText = expr(*receiver.base);
            std::string boundText;
            if (condition->literalBound) {
                // `counter + K < B` with the entry gate `B <= size` gives
                // `counter + K < size` for every admitted iteration - the
                // same range rule as the `.length` bound, with K the
                // condition offset. The gate is computed once, before the
                // loop, and only selects the accessor spelling per site;
                // the body, its side effects and the iteration-1 prefix
                // run either way (a false gate keeps the checked forms,
                // panics included).
                boundText = condition->boundExpr != nullptr
                                ? expr(*condition->boundExpr)
                                : std::to_string(condition->boundValue);
                if (condition->inclusive &&
                    condition->boundExpr != nullptr) {
                    // Inclusive const-ident bound: `boundValue` is already
                    // B + 1, but this gate spells the identifier text, so
                    // spell the strict bound explicitly. A pure literal
                    // needs no `+ 1.0` (its text already is `boundValue`).
                    plan.gateText =
                        "(" + plan.gateText +
                        " && (static_cast<double>(" + boundText +
                        ") + 1.0 <= static_cast<double>((" +
                        plan.receiverText + " ? (*" + plan.receiverText +
                        ").size() : 0)" + "))" + ")";
                } else {
                    plan.gateText =
                        "(" + plan.gateText + " && (" + boundText +
                        " <= static_cast<double>((" + plan.receiverText +
                        " ? (*" + plan.receiverText + ").size() : 0))))";
                }
            } else if (condition->identifierBound) {
                // v4: `counter + K < bound <= size` gives
                // `counter + K < size` for every admitted iteration - the
                // v2 rule with the identifier bound (proven unwritten in
                // the body above, so the entry value the gate checked is
                // the value every iteration's condition tests). A signed
                // bound additionally gates `0 <= bound`, spelled `>= 0.0`
                // for a double bound. Computed once before the loop and
                // part of this plan's gate, so gate versioning and the
                // gated fallback treat it exactly like the v2 gate.
                boundText = expr(*condition->boundExpr);
                std::string boundCheck =
                    "(" + boundText +
                    " <= static_cast<double>((" + plan.receiverText +
                    " ? (*" + plan.receiverText + ").size() : 0))";
                if (boundSigned[item.conditionIndex] != 0) {
                    boundCheck += " && " + boundText +
                                  (boundIsNumber[item.conditionIndex] != 0
                                       ? " >= 0.0)"
                                       : " >= 0)");
                } else {
                    boundCheck += ")";
                }
                plan.gateText =
                    "(" + plan.gateText + " && " + boundCheck + ")";
            }
            if (receiver.hasBase) {
                // The folded pointer is in range for every admitted
                // iteration iff `0 <= base` and `base + bound <= size`
                // (bound = the literal/identifier bound, or the
                // receiver's own size for the `.length` form, where only
                // base == 0 passes):
                // index == base + counter + offset <= base + bound - 1 and
                // >= base. Compared in double (the v2 gate's spelling) so
                // a huge native-int base cannot overflow the check; the
                // gate also guards forming the offset pointer below. For an
                // inclusive const-ident bound the strict bound is B + 1
                // (`base + B + 1 <= size`); a pure literal's text already is
                // the normalized `boundValue`, so it needs no `+ 1.0`.
                const std::string boundDouble =
                    (condition->literalBound || condition->identifierBound)
                        ? (condition->literalBound && condition->inclusive &&
                                   condition->boundExpr != nullptr
                               ? "(static_cast<double>(" + boundText +
                                     ") + 1.0)"
                               : "static_cast<double>(" + boundText + ")")
                        : "static_cast<double>((" + plan.receiverText +
                              " ? (*" + plan.receiverText +
                              ").size() : 0))";
                // Even outside intOn(), native arithmetic in a base can
                // throw. Test the entire loop condition (including both
                // sides of a conjunction) before touching the base.
                plan.gateText += " && (" + condCondition(*w.condition) + ")";
                plan.gateText +=
                    " && (static_cast<double>((" + plan.baseText +
                    ")) >= 0.0 && static_cast<double>((" + plan.baseText +
                    ")) + " +
                    boundDouble +
                    " <= static_cast<double>((" + plan.receiverText +
                    " ? (*" + plan.receiverText + ").size() : 0)))";
            }
            plan.volatileRefresh = volatileRefresh;
            if (volatileRefresh) {
                bool baseNumber = false;
                if (receiver.hasBase) {
                    Type baseType = effectiveType(*receiver.base);
                    if (baseType.isLiteral()) {
                        baseType = baseType.literalBaseType();
                    }
                    baseNumber = baseType.kind == TypeKind::F64;
                }
                plan.gateText = snapshotVolatileGateText(
                    counterText, counterNumber, plan.receiverText, 0,
                    condition->condOffset, receiver.hasBase, plan.baseText,
                    baseNumber);
            }
            plan.elemCpp = elementInfo.cpp;
            plan.receiverBinding = receiver.binding;
            plan.counterBinding = condition->counterBinding;
            plan.minOffset = 0;
            plan.maxOffset = condition->condOffset;
            plan.hasWrite = activeScan.hasMatchingWrite;
            plan.exactReduction = volatileRefresh ? false : exactReduction;
            plan.literalBound = condition->literalBound;
            plan.boundValue = condition->boundValue;
            plan.counterText = counterText;
            plans.push_back(std::move(plan));
            plannedReceivers.insert(receiver.binding);
        }
        // Only the gated, raw-pointer version may regroup a dot product.
        // Exactly two statements leave no other floating-point operations
        // in the pragma's scope except the snapshot indices and unit step.
        if (plans.size() != 2 || useRelaxed || block.body.size() != 2 ||
            !block.body.front() ||
            block.body.front()->kind != NodeKind::expressionstatement ||
            !currentProgram_) return plans;
        const auto& test = conditions->front();
        if (!test.literalBound || test.condOffset != 0 || test.boundValue <= 0 ||
            test.boundValue > 1000000000) return plans;
        // A promoted counter already has a precomputed for header. Keep
        // its original lowering for folded bases: hoisting a checked base
        // would otherwise evaluate it even on an empty repeat visit.
        if (entryCounter && (plans[0].hasBase || plans[1].hasBase ||
            entryCounter->bound != test.boundValue - (entryCounter->inclusive ? 1 : 0)))
            return plans;
        const auto counterEnv = lookup(test.counter->name);
        if (!counterEnv || counterEnv->cell || counterEnv->type.kind != TypeKind::Native ||
            !isNativeInteger(counterEnv->type)) return plans;
        const auto* native = nativeById(counterEnv->type.name);
        if (!native || native->bits < 32) return plans;
        const auto& first =
            static_cast<const expressionstatement&>(*block.body.front());
        if (!first.expression || first.expression->kind != NodeKind::AssignmentExpr)
            return plans;
        const auto& store = static_cast<const AssignmentExpr&>(*first.expression);
        if (store.op != AssignOp::Assign || !store.target ||
            store.target->kind != NodeKind::Identifier || !store.value ||
            store.value->kind != NodeKind::BinaryExpr) return plans;
        const auto& acc = static_cast<const Identifier&>(*store.target);
        const auto& sum = static_cast<const BinaryExpr&>(*store.value);
        if (sum.op != BinaryOp::Add || !sum.left ||
            sum.left->kind != NodeKind::Identifier ||
            static_cast<const Identifier&>(*sum.left).name != acc.name ||
            !sum.right || sum.right->kind != NodeKind::BinaryExpr) return plans;
        const auto accBinding = snapshotBindingOf(sema_, sum.left->nodeId);
        const auto accEnv = lookup(acc.name);
        if (!accBinding || *accBinding == test.counterBinding ||
            !snapshotIsCounter(acc, sema_, *accBinding, acc.name) ||
            !accEnv || accEnv->cell || accEnv->type.kind != TypeKind::F64)
            return plans;
        const auto& product = static_cast<const BinaryExpr&>(*sum.right);
        if (product.op != BinaryOp::Multiply) return plans;
        // Each plan already proves a matching read and rejects writes to
        // its base. Match both sites explicitly, including the folded base.
        const auto matches = [&](const Expr* term, const ArraySnapshotPlan& plan) {
            if (!term || term->kind != NodeKind::IndexExpr || plan.hasWrite ||
                plan.volatileRefresh || plan.hasSecondCounter ||
                plan.elemCpp != "double" || plan.counterBinding != test.counterBinding)
                return false;
            const auto& read = static_cast<const IndexExpr&>(*term);
            if (read.optional || !read.object || read.object->kind != NodeKind::Identifier ||
                snapshotBindingOf(sema_, read.object->nodeId) != plan.receiverBinding)
                return false;
            const auto form = snapshotIndexForm(read.index.get(), sema_, test.counterBinding);
            if (!form || form->offset != 0 || form->hasBase != plan.hasBase) return false;
            for (const auto& item : items) {
                if (item.candidate.binding == plan.receiverBinding)
                    return snapshotExprEqual(form->base, item.candidate.base, sema_);
            }
            return false;
        };
        if (!((matches(product.left.get(), plans[0]) && matches(product.right.get(), plans[1])) ||
              (matches(product.left.get(), plans[1]) && matches(product.right.get(), plans[0]))))
            return plans;
        // Every subset sum, including a vector lane or a fused multiply-add,
        // is integral with magnitude <= 2^53. Divide the budget in integers
        // so a product just above the limit cannot round down to it.
        std::uint64_t budget = (std::uint64_t{1} << 53) / test.boundValue;
        for (const auto& plan : plans) {
            double bound = 0.0;
            if (!detail::proveExactF64ArrayReduction(*currentProgram_, sema_,
                    plan.receiverBinding, test.boundValue, bound)) return plans;
            const auto magnitude = static_cast<std::uint64_t>(bound);
            if (magnitude > budget) return plans;
            if (magnitude != 0) budget /= magnitude;
        }
        // A while loop has no initializer. Guard both the trip cap and
        // the positive-zero seed at entry, including on repeated visits.
        const std::string seed = expr(*sum.left);
        dotGuard = plans.front().counterText + " == 0 && " + seed +
                   " == 0.0 && !std::signbit(" + seed + ")";
        // Constant folding and native integer division need not agree.
        // Check the actual trip limit before relying on the proof.
        if (test.boundExpr) {
            const auto sameBound = "(" + expr(*test.boundExpr) + ") == " +
                std::to_string(test.boundValue - (test.inclusive ? 1 : 0));
            // A promoted loop tests its folded bound even on fallback.
            // Disable raw accesses there too if the actual bound differs.
            for (auto& plan : plans) {
                plan.gateText = sameBound + " && (" + plan.gateText + ")";
            }
        }
        return plans;
    }();
    if (entryCounter && dotGuard.empty()) snapshotPlans.clear();
    // String-receiver loop snapshot (worker-transfer fix 1): the while
    // twin of the array proof above. The entry gate re-checks the counter
    // start (this node carries no init) and, for an identifier/literal
    // bound, the bound against the receiver size; a false gate keeps the
    // checked `charCodeAt`/`byteAt` bit-for-bit at dispatch.
    const std::vector<StringSnapshotPlan> stringSnapshotPlans = [&]() {
        if (int64Loops_.count(w.nodeId) != 0 || intOn() || !w.condition ||
            !w.body || w.body->kind != NodeKind::BlockStatement) {
            return std::vector<StringSnapshotPlan>{};
        }
        const auto& block = static_cast<const BlockStatement&>(*w.body);
        if (block.body.empty() || !block.body.back() ||
            block.body.back()->kind != NodeKind::expressionstatement) {
            return std::vector<StringSnapshotPlan>{};
        }
        const auto condition = parseStringSnapshotCondition(
            w.condition.get(), sema_, numericConstBindings_);
        if (!condition) return std::vector<StringSnapshotPlan>{};
        const auto& incrementStmt =
            static_cast<const expressionstatement&>(*block.body.back());
        const Expr* increment = incrementStmt.expression.get();
        if (!snapshotIncrementTarget(increment, sema_,
                                     condition->counterBinding,
                                     condition->counter->name)) {
            return std::vector<StringSnapshotPlan>{};
        }
        Type counterType = effectiveType(*condition->counter);
        if (counterType.isLiteral()) counterType = counterType.literalBaseType();
        const bool counterNumber = counterType.kind == TypeKind::F64;
        const bool counterNativeInt =
            counterType.kind == TypeKind::Native &&
            isNativeInteger(counterType);
        if (!counterNumber && !counterNativeInt) {
            return std::vector<StringSnapshotPlan>{};
        }
        std::vector<StringSnapshotReceiverScan::Candidate> receivers;
        {
            StringSnapshotReceiverScan receiverScan(
                sema_, condition->counterBinding, 0, condition->condOffset);
            receiverScan.walk(*w.body);
            if (condition->boundKind ==
                StringSnapshotCondition::BoundKind::ReceiverLength) {
                for (const auto& candidate : receiverScan.candidates) {
                    if (snapshotExprEqual(candidate.receiver,
                                          condition->receiver, sema_)) {
                        receivers.push_back(candidate);
                    }
                }
            } else {
                receivers = std::move(receiverScan.candidates);
            }
        }
        const std::string boundName =
            condition->boundKind ==
                    StringSnapshotCondition::BoundKind::IdentifierBound &&
                condition->boundExpr
                ? static_cast<const Identifier&>(*condition->boundExpr).name
                : std::string();
        const std::uint32_t scanBoundBinding =
            condition->boundKind ==
                    StringSnapshotCondition::BoundKind::IdentifierBound
                ? condition->boundBinding
                : 0;
        // Identifier-bound validation (the array v4 twin): numeric-typed,
        // with the signed/number spelling of the entry gate's sign
        // conjunct. Any failure rejects the whole collection, fail-closed.
        // Receiver-distinctness is per-receiver below.
        bool boundSigned = false;
        bool boundIsNumber = false;
        if (condition->boundKind ==
            StringSnapshotCondition::BoundKind::IdentifierBound) {
            if (condition->boundExpr == nullptr || scanBoundBinding == 0 ||
                scanBoundBinding == condition->counterBinding) {
                return std::vector<StringSnapshotPlan>{};
            }
            Type boundType = effectiveType(*condition->boundExpr);
            if (boundType.isLiteral()) {
                boundType = boundType.literalBaseType();
            }
            boundIsNumber = boundType.kind == TypeKind::F64;
            const auto* boundNative =
                boundType.kind == TypeKind::Native
                    ? nativeById(boundType.name)
                    : nullptr;
            const bool nativeBoundInt =
                boundNative != nullptr && isNativeInteger(boundType);
            if (!boundIsNumber && !nativeBoundInt) {
                return std::vector<StringSnapshotPlan>{};
            }
            boundSigned =
                boundIsNumber ||
                (boundNative != nullptr && boundNative->isSigned);
        }
        std::vector<StringSnapshotPlan> plans;
        for (const auto& receiver : receivers) {
            Type receiverType = effectiveType(*receiver.receiver);
            if (receiverType.isLiteral()) {
                receiverType = receiverType.literalBaseType();
            }
            if (receiverType.kind != TypeKind::String ||
                receiverType.isUnion() || receiverType.isNullable()) {
                continue;
            }
            const auto receiverEnv = lookup(receiver.rootId->name);
            if (receiverEnv && receiverEnv->cell) continue;
            if (receiver.rootBinding == condition->counterBinding ||
                (scanBoundBinding != 0 &&
                 receiver.rootBinding == scanBoundBinding)) {
                continue;
            }
            if (!stringReceiverChainPlain(receiver.receiver, sema_)) continue;
            std::unordered_map<std::uint32_t, bool> pureLeafCache;
            ArraySnapshotScan scan(
                sema_, receiver.rootBinding, receiver.rootId->name,
                condition->counterBinding, condition->counter->name, 0,
                condition->condOffset, increment->nodeId,
                [this](const std::string& name) {
                    return hasValueBinding(name);
                },
                [this, &pureLeafCache,
                 receiverBinding = receiver.rootBinding,
                 counterBinding = condition->counterBinding](
                    const Identifier& callee) {
                    return snapshotPureLeafCallee(
                        callee, sema_, functionDecls_, numericConstBindings_,
                        [this](const std::string& name) {
                            return hasValueBinding(name);
                        },
                        [this](const std::string& name) {
                            return functions_.count(name) == 0 &&
                                   importBindings_.count(name) == 0 &&
                                   !hasValueBinding(name);
                        },
                        receiverBinding, counterBinding, 0, pureLeafCache);
                },
                nullptr, false, receiver.receiver, scanBoundBinding,
                boundName);
            scan.walk(*w.body);
            if (scan.reject || scan.counterWrites != 1 ||
                !scan.designatedSeen || !scan.hasMatchingRead) {
                continue;
            }
            // Identifier-bound invariance (the array v4 twin): the scan's
            // bound tracking rejects plain writes and shadow declarations,
            // but a for-of/for-in left write is only recorded in the
            // written sets - check them explicitly (binding + name
            // fallback). The condition itself is a pure identifier/const
            // shape by the parse, so no write can hide there.
            if (condition->boundKind ==
                    StringSnapshotCondition::BoundKind::IdentifierBound &&
                (scan.writtenBindings.count(condition->boundBinding) != 0 ||
                 scan.writtenNames.count(boundName) != 0)) {
                continue;
            }
            StringSnapshotPlan plan;
            const std::string planSuffix =
                plans.empty()
                    ? std::string()
                    : "_" + std::to_string(plans.size());
            plan.dataName =
                "cp3_str_data_" + std::to_string(w.nodeId) + planSuffix;
            plan.gateName =
                "cp3_str_snap_ok_" + std::to_string(w.nodeId) + planSuffix;
            plan.recvName =
                "cp3_str_recv_" + std::to_string(w.nodeId) + planSuffix;
            plan.receiverText = expr(*receiver.receiver);
            plan.key = receiver.key;
            plan.rootBinding = receiver.rootBinding;
            plan.counterBinding = condition->counterBinding;
            plan.minOffset = 0;
            plan.maxOffset = condition->condOffset;
            const std::string counterText = expr(*condition->counter);
            std::string gateText = counterNumber
                ? "(" + counterText + " >= 0.0 && " + counterText +
                      " == std::trunc(" + counterText + "))"
                : "(" + counterText + " >= 0)";
            if (condition->boundKind ==
                StringSnapshotCondition::BoundKind::IdentifierBound) {
                // `counter + K < bound <= size` gives
                // `counter + K < size` for every admitted iteration - the
                // v2 literal rule with the identifier bound (proven
                // unwritten in the body above, so the entry value the
                // gate checked is the value every iteration's condition
                // tests; the condition shape itself is a pure identifier
                // read). A signed bound additionally gates `0 <= bound`,
                // spelled `>= 0.0` for a double bound. Computed once
                // before the loop and part of this plan's gate, so gate
                // versioning and the gated fallback treat it exactly
                // like the v2 gate. (The pre-widening `bound == size`
                // spelling fired the raw read only when the bound named
                // the whole string.)
                const std::string boundText = expr(*condition->boundExpr);
                std::string boundCheck =
                    "(" + boundText +
                    " <= static_cast<double>(" + plan.recvName + ".size())";
                if (boundSigned) {
                    boundCheck += " && " + boundText +
                                  (boundIsNumber ? " >= 0.0)" : " >= 0)");
                } else {
                    boundCheck += ")";
                }
                gateText += " && " + boundCheck;
            } else if (condition->boundKind ==
                       StringSnapshotCondition::BoundKind::LiteralBound) {
                const std::string boundText =
                    condition->boundExpr != nullptr
                        ? expr(*condition->boundExpr)
                        : std::to_string(condition->boundValue);
                if (condition->inclusive &&
                    condition->boundExpr != nullptr) {
                    // Inclusive const-ident bound: spell the strict bound
                    // B + 1 explicitly (a pure literal's text already is
                    // the normalized `boundValue`).
                    gateText +=
                        " && (static_cast<double>(" + boundText +
                        ") + 1.0 <= static_cast<double>(" + plan.recvName +
                        ".size()" + "))";
                } else {
                    gateText += " && (" + boundText +
                                " <= static_cast<double>(" + plan.recvName +
                                ".size()))";
                }
            }
            plan.gateText = gateText;
            plans.push_back(std::move(plan));
        }
        return plans;
    }();
    const bool snapshotScope =
        !snapshotPlans.empty() || !stringSnapshotPlans.empty();
    // The reassociate pragma is loop-scoped, so it may fire only when
    // EVERY plan's receiver is proven exact; one unproven receiver's
    // accumulation would otherwise be reassociated too.
    bool snapshotExactReduction = !snapshotPlans.empty();
    for (const ArraySnapshotPlan& plan : snapshotPlans) {
        snapshotExactReduction =
            snapshotExactReduction && plan.exactReduction;
    }
    std::vector<std::pair<std::uint32_t, std::optional<ArraySnapshot>>>
        previousSnapshots;
    std::vector<std::pair<std::string, std::optional<StringSnapshot>>>
        previousStringSnapshots;
    std::string fastRawName;
    std::string fastReceiverText;
    std::optional<std::string> previousRaw;
    std::vector<std::pair<std::uint32_t, std::optional<std::string>>>
        previousTypedPointers;
    if (fastScope || snapshotScope) {
        line(out, indent, "{");
        ++indent;
    }
    if (fastLoop) {
        fastRawName = "cp3_fast_bytes_" + std::to_string(w.nodeId);
        fastReceiverText = mapIdent(fast->second.receiver);
        const auto binding = lookup(fast->second.receiver);
        if (binding && binding->global) {
            fastReceiverText = moduleRef(fast->second.receiver);
        }
        const auto previous = activeFastDataViews_.find(fast->second.receiver);
        if (previous != activeFastDataViews_.end()) previousRaw = previous->second;
        if (fast->second.exactReduction) {
            line(out, indent, "#if defined(__clang__)");
            line(out, indent, "#pragma clang fp reassociate(on)");
            line(out, indent, "#endif");
        }
        line(out, indent, "const std::uint8_t* const " + fastRawName + " = " +
                             fastReceiverText + "->rawData;");
        line(out, indent, "if (static_cast<double>(" + expr(*fast->second.bound) +
                             ") > static_cast<double>(" + fastReceiverText +
                             "->byteLength / " + std::to_string(fast->second.width) +
                             ")) ::cp3::runtime::typedArrayPanic(\"DataView access is outside the view\");");
        activeFastDataViews_[fast->second.receiver] = fastRawName;
    }
    if (fastWriteLoop) {
        std::unordered_set<std::uint32_t> checked;
        std::size_t ordinal = 0;
        for (const FastTypedArrayWrite& write : fastWrites->second.writes) {
            std::string receiverText = mapIdent(write.receiver);
            const auto binding = lookup(write.receiver);
            if (binding && binding->global) receiverText = moduleRef(write.receiver);
            std::optional<std::string> previous;
            const auto active = activeFastTypedArrays_.find(write.receiverBinding);
            if (active != activeFastTypedArrays_.end()) previous = active->second;
            previousTypedPointers.push_back({write.receiverBinding, previous});
            const std::string rawName = "cp3_fast_typed_bytes_" +
                std::to_string(w.nodeId) + "_" + std::to_string(ordinal++);
            line(out, indent, "std::uint8_t* const " + rawName + " = " +
                 receiverText + "->buffer->data() + " + receiverText +
                 "->byteOffset;");
            if (checked.insert(write.receiverBinding).second) {
                line(out, indent, "if (static_cast<double>(" +
                     expr(*fastWrites->second.bound) + ") > static_cast<double>(" +
                     receiverText + "->length)) ::cp3::runtime::typedArrayPanic(\"TypedArray access is outside the view\");");
            }
            activeFastTypedArrays_[write.receiverBinding] = rawName;
        }
    }
    if (!snapshotPlans.empty() || !stringSnapshotPlans.empty()) {
        // The `.length` bound is re-read by the loop condition every
        // iteration; the literal/identifier bound is checked once here,
        // into the same entry gate. The proof admitted no resize either
        // way, so a matching index is in range by the condition that
        // admitted the iteration (and the gate, for a literal/identifier
        // bound).
        needsTypedArray_ = true;
        if (snapshotExactReduction) {
            // The DataView fast loop's exact-reduction spelling (above):
            // reassociation is sound only where the plan proved the
            // single-receiver sum over exact-integer contents.
            line(out, indent, "#if defined(__clang__)");
            line(out, indent, "#pragma clang fp reassociate(on)");
            line(out, indent, "#endif");
        }
        for (const ArraySnapshotPlan& snapshotPlan : snapshotPlans) {
            if (snapshotPlan.volatileRefresh) {
                // Mutable gate/pointer, refreshed unread at the top of
                // every iteration before the first matching site (the
                // body-top hook in emitNormalLoop below). The initial
                // values are never read by a site: dispatch only reads
                // the raw pointer under a true gate, and the gate is
                // false until the first refresh runs.
                line(out, indent,
                     "bool " + snapshotPlan.gateName + " = false;");
                line(out, indent,
                     std::string(snapshotPlan.hasWrite ? "" : "const ") +
                         snapshotPlan.elemCpp + "* " +
                         snapshotPlan.dataName + " = nullptr;");
            } else if (snapshotPlan.hasBase) {
                // Gate first: it proves the base range before the offset
                // pointer is formed, and the ternary forms that pointer
                // only under the gate (forming `data() + base` out of
                // range would be UB even if never dereferenced).
                line(out, indent,
                     "const bool " + snapshotPlan.gateName + " = " +
                         snapshotPlan.gateText + ";");
                {
                    // Plain pointer, no `__restrict__`: the proof admits
                    // element writes and non-matching receiver reads
                    // through the vector's own pointer, which a restrict
                    // promise would contradict.
                    const std::string plainDecl =
                        std::string(snapshotPlan.hasWrite ? "" : "const ") +
                        snapshotPlan.elemCpp + "* const " +
                        snapshotPlan.dataName + " = (" +
                        snapshotPlan.gateName + " && " +
                        snapshotPlan.receiverText + ") ? (*" +
                        snapshotPlan.receiverText +
                        ").data() + static_cast<std::size_t>((" +
                        snapshotPlan.baseText + ")) : (" +
                        snapshotPlan.receiverText + " ? (*" +
                        snapshotPlan.receiverText +
                        ").data() : nullptr);";
                    line(out, indent, plainDecl);
                }
            } else {
                const std::string plainDecl =
                    std::string(snapshotPlan.hasWrite ? "" : "const ") +
                    snapshotPlan.elemCpp + "* const " +
                    snapshotPlan.dataName + " = (" +
                    snapshotPlan.receiverText + " ? (*" +
                    snapshotPlan.receiverText + ").data() : nullptr);";
                line(out, indent, plainDecl);
                line(out, indent,
                     "const bool " + snapshotPlan.gateName + " = " +
                         snapshotPlan.gateText + ";");
            }
            // Registration into activeArraySnapshots_ is deferred to
            // the loop emission below (gate versioning registers per branch).
        }
        // String snapshots: the receiver is evaluated once into a
        // reference and its data pointer taken before the loop; the gate
        // (when present) is computed once and only selects the spelling.
        for (const StringSnapshotPlan& stringPlan : stringSnapshotPlans) {
            needsString_ = true;
            line(out, indent,
                 "const std::string& " + stringPlan.recvName + " = (" +
                     stringPlan.receiverText + ");");
            line(out, indent,
                 "const char* const " + stringPlan.dataName + " = " +
                     stringPlan.recvName + ".data();");
            if (!stringPlan.gateText.empty()) {
                line(out, indent,
                     "const bool " + stringPlan.gateName + " = " +
                         stringPlan.gateText + ";");
            }
            // Registration deferred with the array plans above.
        }
    }
    // DP rolling-rows plans (#30): the init loop shrinks to 2*W pushes
    // (one checked evaluation of the original H*W bound first, so an
    // overflowing H*W still traps before the first push exactly as the
    // original condition's checked multiply did), and the outer nest
    // pushes its plan for the dispatch in typed-arrays/codegen_methods.
    const RollingPlan* rollingOuterPlan = nullptr;
    const RollingPlan* rollingInitPlan = nullptr;
    for (const auto& planEntry : rollingPlans_) {
        if (planEntry.second.outerWhileNode == w.nodeId) {
            rollingOuterPlan = &planEntry.second;
        }
        if (planEntry.second.initWhileNode == w.nodeId) {
            rollingInitPlan = &planEntry.second;
        }
    }
    const std::string rollingHwName =
        "cp3_roll_hw_" + std::to_string(w.nodeId);
    if (rollingInitPlan != nullptr && !intOn() &&
        int64Loops_.count(w.nodeId) == 0 && w.condition &&
        rollingInitPlan->initBoundExpr != nullptr &&
        rollingInitPlan->wId != nullptr) {
        line(out, indent,
             "// rolling-rows init (#30): min(H*W, 2*W), one checked H*W");
        line(out, indent, "const auto " + rollingHwName + " = (" +
                              expr(*rollingInitPlan->initBoundExpr) + ");");
        rollingShrunkBindings_.insert(rollingInitPlan->binding);
    } else {
        rollingInitPlan = nullptr;
    }
    const auto finishFastLoop = [&]() {
        if (!fastScope && !snapshotScope) return;
        if (fastLoop) {
            if (previousRaw) activeFastDataViews_[fast->second.receiver] = *previousRaw;
            else activeFastDataViews_.erase(fast->second.receiver);
        }
        for (auto it = previousTypedPointers.rbegin();
             it != previousTypedPointers.rend(); ++it) {
            if (it->second) activeFastTypedArrays_[it->first] = *it->second;
            else activeFastTypedArrays_.erase(it->first);
        }
        for (auto it = previousSnapshots.rbegin();
             it != previousSnapshots.rend(); ++it) {
            if (it->second) activeArraySnapshots_[it->first] = *it->second;
            else activeArraySnapshots_.erase(it->first);
        }
        for (auto it = previousStringSnapshots.rbegin();
             it != previousStringSnapshots.rend(); ++it) {
            if (it->second) activeStringSnapshots_[it->first] = *it->second;
            else activeStringSnapshots_.erase(it->first);
        }
        --indent;
        line(out, indent, "}");
    };
    // A counted push loop reserves its remaining pushes once (emit/push_reserve.cpp).
    emitPushReserveHint(w, out, indent);
    // Rolling-rows nest context (#30): pushed only when the init loop
    // was actually emitted shrunk above, so a nest whose init took the
    // int64-loop path can never rewrite against a full buffer.
    bool rollingPushed = false;
    if (rollingOuterPlan != nullptr && !intOn() &&
        rollingShrunkBindings_.count(rollingOuterPlan->binding) != 0) {
        activeRollingPlans_.push_back(rollingOuterPlan);
        rollingPushed = true;
    }
    // A proven entry-body counter: the increment is the body's last statement
    // (skipped by emitBranch), so the `for` header performs it. The proof
    // rejected a `continue` in this loop, so the header step is never skipped.
    const auto entryHeader = [](const TopInt64Binding& b) {
        const std::string op = b.inclusive ? " <= " : " < ";
        return "for (; " + b.alias + op + std::to_string(b.bound) +
               "; " + b.alias + " += " + std::to_string(b.step) + ") {";
    };
    if (entryCounter && dotGuard.empty()) {
        const std::string breakLabel = freshLabel("while_end_");
        const std::string continueLabel = freshLabel("while_next_");
        pushFlowFrame(true, breakLabel, continueLabel, jsLabel);
        line(out, indent, entryHeader(*entryCounter));
        if (w.body) {
            line(out, indent + 1, "{");
            emitBranch(*w.body, out, indent + 2);
            line(out, indent + 1, "}");
        }
        line(out, indent + 1, continueLabel + ": ;");
        line(out, indent, "}");
        popFlowFrame();
        line(out, indent, breakLabel + ": ;");
        finishFastLoop();
        if (rollingPushed) activeRollingPlans_.pop_back();
        return continueLabel;
    }
    // Snapshot registration for one emission of the loop below. With
    // versioned=true the dispatchers skip their per-site gate ternary
    // (the enclosing branch has already established every gate).
    const std::size_t prevSnapCount = previousSnapshots.size();
    const std::size_t prevStrCount = previousStringSnapshots.size();
    const auto registerSnapshots = [&](bool versioned) {
        for (const ArraySnapshotPlan& snapshotPlan : snapshotPlans) {
            std::optional<ArraySnapshot> previous;
            const auto found =
                activeArraySnapshots_.find(snapshotPlan.receiverBinding);
            if (found != activeArraySnapshots_.end()) {
                previous = found->second;
            }
            previousSnapshots.push_back(
                {snapshotPlan.receiverBinding, previous});
            activeArraySnapshots_[snapshotPlan.receiverBinding] =
                ArraySnapshot{snapshotPlan.dataName, snapshotPlan.gateName,
                              snapshotPlan.counterBinding,
                              snapshotPlan.minOffset,
                              snapshotPlan.maxOffset, versioned,
                              snapshotPlan.hasSecondCounter,
                              snapshotPlan.counterBinding2,
                              snapshotPlan.minOffset2,
                              snapshotPlan.maxOffset2};
        }
        for (const StringSnapshotPlan& stringPlan : stringSnapshotPlans) {
            std::optional<StringSnapshot> previous;
            const auto found = activeStringSnapshots_.find(stringPlan.key);
            if (found != activeStringSnapshots_.end()) {
                previous = found->second;
            }
            previousStringSnapshots.push_back({stringPlan.key, previous});
            activeStringSnapshots_[stringPlan.key] =
                StringSnapshot{stringPlan.dataName,
                               stringPlan.gateText.empty()
                                   ? std::string()
                                   : stringPlan.gateName,
                               stringPlan.counterBinding,
                               stringPlan.minOffset, stringPlan.maxOffset,
                               versioned};
        }
    };
    const auto unregisterSnapshots = [&]() {
        for (auto it = previousStringSnapshots.begin() +
                       static_cast<std::ptrdiff_t>(prevStrCount);
             it != previousStringSnapshots.end(); ++it) {
            if (it->second) {
                activeStringSnapshots_[it->first] = *it->second;
            } else {
                activeStringSnapshots_.erase(it->first);
            }
        }
        previousStringSnapshots.resize(prevStrCount);
        for (auto it = previousSnapshots.begin() +
                       static_cast<std::ptrdiff_t>(prevSnapCount);
             it != previousSnapshots.end(); ++it) {
            if (it->second) {
                activeArraySnapshots_[it->first] = *it->second;
            } else {
                activeArraySnapshots_.erase(it->first);
            }
        }
        previousSnapshots.resize(prevSnapCount);
    };
    // Gate versioning: when every plan's gate can be established by one
    // enclosing branch, emit the loop twice -- raw snapshot reads inside
    // `if (all gates)` (no per-site ternary test in the hot loop) and the
    // ordinary gated emission in `else`. Skipped for fast/DataView
    // scopes, rolling loops, int64-counter loops (returned above),
    // volatile plans (their gate is recomputed per iteration, never
    // loop-invariant), and large bodies (duplication cost).
    std::string versionCondition;
    for (const ArraySnapshotPlan& plan : snapshotPlans) {
        if (!plan.gateName.empty()) {
            if (!versionCondition.empty()) versionCondition += " && ";
            versionCondition += plan.gateName;
        }
    }
    for (const StringSnapshotPlan& plan : stringSnapshotPlans) {
        if (!plan.gateText.empty()) {
            if (!versionCondition.empty()) versionCondition += " && ";
            versionCondition += plan.gateName;
        }
    }
    const std::size_t bodyStmtCount =
        w.body && w.body->kind == NodeKind::BlockStatement
            ? static_cast<const BlockStatement&>(*w.body).body.size()
            : 1;
    bool anyVolatilePlan = false;
    for (const ArraySnapshotPlan& plan : snapshotPlans) {
        anyVolatilePlan = anyVolatilePlan || plan.volatileRefresh;
    }
    const bool canVersion =
        snapshotScope && !fastScope && rollingInitPlan == nullptr &&
        rollingOuterPlan == nullptr && !versionCondition.empty() &&
        !anyVolatilePlan && bodyStmtCount <= 64;
    if (canVersion && !dotGuard.empty()) versionCondition += " && " + dotGuard;
    const auto emitNormalLoop = [&](bool versioned, int baseIndent) -> std::string {
        registerSnapshots(versioned);
        const std::string breakLabel = freshLabel("while_end_");
        const std::string continueLabel = freshLabel("while_next_");
        pushFlowFrame(true, breakLabel, continueLabel, jsLabel);
    std::string condition = w.condition ? condCondition(*w.condition) : "false";
    if (rollingInitPlan != nullptr && w.condition) {
        const auto& condExpr =
            static_cast<const BinaryExpr&>(*w.condition);
        const std::string counterText = expr(*condExpr.left);
        const std::string wText = expr(*rollingInitPlan->wId);
        condition = counterText +
                    " < ((static_cast<std::int64_t>(" + rollingHwName +
                    ") < (2 * static_cast<std::int64_t>(" + wText +
                    "))) ? static_cast<std::int64_t>(" + rollingHwName +
                    ") : (2 * static_cast<std::int64_t>(" + wText + ")))";
    }
    if (fastLoop && fast->second.exactReduction) {
        line(out, baseIndent, "#if defined(__clang__)");
        line(out, baseIndent, "#pragma clang loop vectorize(enable)");
        line(out, baseIndent, "#endif");
    }
    const bool exactLoop = snapshotExactReduction || (versioned && !dotGuard.empty());
    if (exactLoop) {
        // Exact-reduction vectorize extension (probe-verified clang 23):
        // width 4 is the conservative double width. Exact plans already
        // require double elements; the all-plans check keeps any mixed
        // plan set on the plain spelling. Hint-only either way.
        bool allDouble = !snapshotPlans.empty();
        for (const ArraySnapshotPlan& plan : snapshotPlans) {
            allDouble = allDouble && plan.elemCpp == "double";
        }
        if (allDouble) {
            line(out, baseIndent, "#if defined(__clang__) && __clang_major__ >= 19");
            line(out, baseIndent,
                 "#pragma clang loop vectorize(enable) vectorize_width(4) interleave(enable) interleave_count(2) vectorize_predicate(enable)");
            line(out, baseIndent, "#endif");
        } else {
            line(out, baseIndent, "#if defined(__clang__)");
            line(out, baseIndent, "#pragma clang loop vectorize(enable)");
            line(out, baseIndent, "#endif");
        }
    }
    {
        // Snapshot-loop unroll (#30): a proven literal trip bound of at
        // most 32 may fully unroll; spelling mirrors the vectorize
        // pragma above (clang-only, guarded).
        bool unroll = false;
        for (const ArraySnapshotPlan& plan : snapshotPlans) {
            unroll = unroll || (plan.literalBound && plan.boundValue > 0 &&
                                plan.boundValue <= 32);
        }
        if (unroll) {
            line(out, baseIndent, "#if defined(__clang__)");
            line(out, baseIndent, "#pragma clang loop unroll(full)");
            line(out, baseIndent, "#endif");
        }
        // Partial unroll (probe-verified clang 23): long literal trips on
        // non-exact plans unroll by 4 (exact-reduction loops are already
        // vectorized; unrolling them further only bloats). `boundValue`
        // is the condition bound - a proxy for the trip count (on this
        // while twin the start is unproven, so trips may be fewer).
        // Hint-only, clang-guarded like the full unroll above.
        bool partialUnroll = false;
        for (const ArraySnapshotPlan& plan : snapshotPlans) {
            partialUnroll = partialUnroll ||
                            (plan.literalBound && plan.boundValue >= 64 &&
                             !plan.exactReduction);
        }
        if (partialUnroll && !exactLoop) {
            line(out, baseIndent, "#if defined(__clang__) && __clang_major__ >= 19");
            line(out, baseIndent, "#pragma clang loop unroll_count(4)");
            line(out, baseIndent, "#endif");
        }
    }
    line(out, baseIndent, entryCounter ? entryHeader(*entryCounter)
                                      : "while (" + condition + ") {");
    if (w.body) {
        // The body is one scope deeper than the continue label: a `goto` to
        // that label must not jump over an initialized declaration in the
        // loop body's own block.
        line(out, baseIndent + 1, "{");
        // Volatile refresh, at the very top of the body - before every
        // statement, hence before the first matching site and before
        // any call of this iteration: recompute the gate from the
        // current counter/base/size, then re-form the pointer under
        // it (the `data() + base` arm is gate-guarded exactly like the
        // entry spelling). A callee of a PREVIOUS iteration may have
        // resized/rebound/corrupted anything; at worst the gate is
        // false and every site keeps its checked form this iteration.
        for (const ArraySnapshotPlan& plan : snapshotPlans) {
            if (!plan.volatileRefresh) continue;
            line(out, baseIndent + 2,
                 plan.gateName + " = " + plan.gateText + ";");
            if (plan.hasBase) {
                line(out, baseIndent + 2,
                     plan.dataName + " = (" + plan.gateName + " && " +
                         plan.receiverText + ") ? (*" + plan.receiverText +
                         ").data() + static_cast<std::size_t>((" +
                         plan.baseText + ")) : (" + plan.receiverText +
                         " ? (*" + plan.receiverText +
                         ").data() : nullptr);");
            } else {
                line(out, baseIndent + 2,
                     plan.dataName + " = (" + plan.receiverText +
                         " ? (*" + plan.receiverText +
                         ").data() : nullptr);");
            }
        }
        // Snapshot-loop intrinsics (#30), at the top of the body: a
        // guarded assume of the entry gate on gated plans (sound form:
        // the branch is taken only when the gate holds, so the checked
        // fallback keeps its exact behaviour when it does not). No
        // prefetch here: a `while` counter start is unproven, so forming
        // `data + counter + 8` could be UB even for a hint. The `for`
        // twin keeps its prefetch (literal start proven by the header).
        // Volatile plans drop the assume: their gate is not the
        // entry-invariant flag this hint was spelled for.
        for (const ArraySnapshotPlan& plan : snapshotPlans) {
            if (!plan.gateName.empty() && !plan.volatileRefresh) {
                line(out, baseIndent + 2,
                     "#if defined(__clang__) && __clang_major__ >= 19");
                line(out, baseIndent + 2,
                     "if (" + plan.gateName + ") __builtin_assume(" +
                         plan.gateName + ");");
                line(out, baseIndent + 2, "#endif");
            }
        }
        emitBranch(*w.body, out, baseIndent + 2);
        line(out, baseIndent + 1, "}");
    }
    line(out, baseIndent + 1, continueLabel + ": ;");
    line(out, baseIndent, "}");
    popFlowFrame();
    line(out, baseIndent, breakLabel + ": ;");
    unregisterSnapshots();
    return continueLabel;
    };
    std::string resultLabel;
    if (canVersion) {
        line(out, indent, "if (" + versionCondition + ") {");
        if (!dotGuard.empty()) {
            line(out, indent + 1, "#if defined(__clang__)");
            line(out, indent + 1, "#pragma clang fp reassociate(on)");
            line(out, indent + 1, "#endif");
        }
        resultLabel = emitNormalLoop(true, indent + 1);
        line(out, indent, "} else {");
        emitNormalLoop(false, indent + 1);
        line(out, indent, "}");
    } else {
        resultLabel = emitNormalLoop(false, indent);
    }
    finishFastLoop();
    if (rollingPushed) activeRollingPlans_.pop_back();
    return resultLabel;
}

std::string Generator::emitDoWhile(const DoWhileStatement& d,
                                   const std::string& jsLabel, std::string& out,
                                   int indent) {
    const std::string breakLabel = freshLabel("do_end_");
    const std::string continueLabel = freshLabel("do_next_");
    pushFlowFrame(true, breakLabel, continueLabel, jsLabel);
    line(out, indent, "do {");
    if (d.body) {
        line(out, indent + 1, "{");
        emitBranch(*d.body, out, indent + 2);
        line(out, indent + 1, "}");
    }
    line(out, indent + 1, continueLabel + ": ;");
    const std::string condition = d.condition ? condCondition(*d.condition) : "false";
    line(out, indent, "} while (" + condition + ");");
    popFlowFrame();
    line(out, indent, breakLabel + ": ;");
    return continueLabel;
}

namespace {
// Every binding written anywhere inside a `for` header init (declarator
// targets and assignment/update targets nested in sibling initializers,
// e.g. `for (let i = 0, j = (b = 3); ...)`): the snapshot block folds base
// expressions before the header runs, so a base binding written during
// init evaluation would read its pre-init value there.
class ForInitWriteScan final : public StructuralWalk {
public:
    explicit ForInitWriteScan(const SemaResult& sema) : sema_(sema) {}
    std::unordered_set<std::uint32_t> written;
    // Names of writes sema did not record a binding for (plain targets):
    // the name-based fallback for the base-unwritten check.
    std::unordered_set<std::string> writtenNames;

protected:
    bool onNode(const Node& node) override {
        const Expr* target = nullptr;
        if (node.kind == NodeKind::AssignmentExpr) {
            target = static_cast<const AssignmentExpr&>(node).target.get();
        } else if (node.kind == NodeKind::UpdateExpr) {
            target = static_cast<const UpdateExpr&>(node).operand.get();
        }
        if (target != nullptr) {
            // Plain identifier or pattern target (`[b] = arr`): every
            // leaf identifier is written by this node.
            snapshotCollectPatternLeaves(sema_, *target, written,
                                         &writtenNames);
        }
        return false;
    }

    void boundDeclarator(const VariableDeclarator& declaration) override {
        written.insert(declaration.nodeId);
        if (declaration.id) {
            // Plain or pattern declarator id (`let {b} = obj`): every
            // leaf identifier is declared/written by this declarator.
            snapshotCollectPatternLeaves(sema_, *declaration.id, written,
                                         &writtenNames);
        }
    }

private:
    const SemaResult& sema_;
};
}  // namespace

std::string Generator::emitFor(const ForStatement& f,
                               const std::string& jsLabel, std::string& out,
                               int indent) {
    // Loop-local int64 promotion (worker-transfer fix 4): the `for` twin
    // of the emitWhile gate above. The literal start is proven by the
    // header, so the entry gates cover the bound, the affine invariants
    // and the accumulator; a false gate (or a failed buffered spelling)
    // emits the ordinary double loop by recursion with promotion
    // suppressed.
    if (loopInt64Suppress_ == 0 && !intOn() && !activeLoopInt64_.active &&
        int64Loops_.count(f.nodeId) == 0) {
        if (const auto plan = analyzeLoopInt64Promotion(
                sema_, numericConstBindings_, &f, nullptr,
                [this](const std::string& name) { return lookup(name); },
                [this](const Expr& e) { return effectiveType(e); },
                [this](const std::string& name) {
                    return hasValueBinding(name);
                })) {
            const std::string tag = "_" + std::to_string(uniqueCounter_++);
            const auto freshAlias = [&](const char* what) {
                return "cp3_l64_" + std::string(what) + tag;
            };
            const std::string counterAlias = freshAlias("i");
            const std::string boundAlias =
                plan->boundLiteral ? std::string() : freshAlias("bound");
            const std::string accAlias =
                plan->accumulatorName.empty() ? std::string()
                                              : freshAlias("acc");
            const std::string okName = freshAlias("ok");
            const std::string recvName =
                plan->siteReceiver ? freshAlias("recv") : std::string();
            const std::string dataName =
                plan->siteReceiver ? freshAlias("data") : std::string();
            std::unordered_map<std::uint32_t, std::string> planAliases;
            planAliases[plan->counterBinding] = counterAlias;
            if (!plan->boundLiteral) {
                planAliases[plan->boundBinding] = boundAlias;
            }
            for (const auto& inv : plan->invariants) {
                planAliases[inv.binding] = freshAlias("inv");
            }
            const auto abs128 = [](const std::string& a) {
                return "((" + a + " >= 0) ? (__int128)(" + a +
                       ") : -(__int128)(" + a + "))";
            };
            const auto ullAbs = [](std::int64_t v) {
                return std::to_string(
                    v >= 0 ? static_cast<unsigned long long>(v)
                           : static_cast<unsigned long long>(-(v + 1)) + 1);
            };
            const std::string boundAbs128 =
                plan->boundLiteral ? "(__int128)" + ullAbs(plan->boundValue)
                                   : abs128(boundAlias);
            const std::string boundIntText =
                plan->boundLiteral ? std::to_string(plan->boundValue)
                                   : boundAlias;
            const std::string startAbs128 =
                "(__int128)" + ullAbs(plan->counterStart);
            const std::string counterAbs128 =
                "(" + boundAbs128 + " > " + startAbs128 +
                " ? " + boundAbs128 + " : " + startAbs128 + ")";
            std::vector<std::string> terms;
            if (!plan->boundLiteral) {
                terms.push_back("::cp3::runtime::arith::toInt64Exact((" +
                                expr(*plan->boundRep) + "), " + boundAlias +
                                ")");
            }
            for (const auto& inv : plan->invariants) {
                terms.push_back("::cp3::runtime::arith::toInt64Exact((" +
                                expr(*inv.rep) + "), " +
                                planAliases[inv.binding] + ")");
            }
            if (!accAlias.empty()) {
                terms.push_back("::cp3::runtime::arith::toInt64Exact((" +
                                expr(*plan->accumulatorRep) + "), " +
                                accAlias + ")");
            }
            for (const auto& constraint : plan->affineConstraints) {
                std::string term = "(";
                bool first = true;
                const auto addPart = [&](const std::string& part) {
                    if (!first) term += " + ";
                    first = false;
                    term += part;
                };
                if (constraint.counterCoeff != 0) {
                    addPart("(__int128)" + ullAbs(constraint.counterCoeff) +
                            " * " + counterAbs128);
                }
                for (const auto& [binding, coeff] : constraint.invCoeffs) {
                    const auto alias = planAliases.find(binding);
                    if (alias == planAliases.end() || coeff == 0) continue;
                    addPart("(__int128)" + ullAbs(coeff) + " * " +
                            abs128(alias->second));
                }
                addPart("(__int128)" +
                        std::to_string(constraint.constAbs));
                term += " <= (__int128)9007199254740992)";
                terms.push_back(term);
            }
            if (!accAlias.empty()) {
                const std::string trips =
                    "((__int128)" + boundIntText + " - (__int128)(" +
                    std::to_string(plan->counterStart) + "))";
                terms.push_back("(((" + trips + ") > 0 ? (" + trips +
                                ") : (__int128)0) * (__int128)255 + " +
                                abs128(accAlias) +
                                " <= (__int128)9007199254740992)");
            }
            if (plan->siteReceiver) {
                terms.push_back(
                    plan->boundLiteral
                        ? "(" + std::to_string(plan->boundValue) +
                              " <= static_cast<double>(" + recvName +
                              ".size()))"
                        : "((" + expr(*plan->boundRep) +
                              ") == static_cast<double>(" + recvName +
                              ".size()))");
            }
            std::string okText;
            for (const std::string& term : terms) {
                if (!okText.empty()) okText += " && ";
                okText += term;
            }
            if (okText.empty()) okText = "true";
            needsArith_ = true;
            std::string tb;
            line(tb, indent, "{");
            if (plan->siteReceiver) {
                line(tb, indent + 1,
                     "const std::string& " + recvName + " = (" +
                         expr(*plan->siteReceiver) + ");");
                line(tb, indent + 1,
                     "const char* const " + dataName + " = " + recvName +
                         ".data();");
            }
            if (!plan->boundLiteral) {
                line(tb, indent + 1,
                     "std::int64_t " + boundAlias + " = 0;");
            }
            for (const auto& inv : plan->invariants) {
                line(tb, indent + 1,
                     "std::int64_t " + planAliases[inv.binding] + " = 0;");
            }
            if (!accAlias.empty()) {
                line(tb, indent + 1, "std::int64_t " + accAlias + " = 0;");
            }
            line(tb, indent + 1,
                 "const bool " + okName + " = " + okText + ";");
            line(tb, indent + 1, "if (" + okName + ") {");
            emitCountedForReserveHint(*this, f, tb, indent + 2);
            const std::string breakLabel = freshLabel("l64_for_end_");
            const std::string continueLabel = freshLabel("l64_for_next_");
            line(tb, indent + 2,
                 "for (std::int64_t " + counterAlias + " = " +
                     std::to_string(plan->counterStart) + "; " +
                     counterAlias +
                     (plan->boundInclusive ? " <= " : " < ") + boundIntText +
                     "; " + counterAlias + " += 1) {");
            pushFlowFrame(true, breakLabel, continueLabel, jsLabel);
            line(tb, indent + 3, "{");
            const ActiveLoopInt64 savedActive = activeLoopInt64_;
            {
                ActiveLoopInt64 active;
                active.active = true;
                active.loopNode = plan->loopNode;
                active.aliases = planAliases;
                active.appendNodes = plan->appendNodes;
                active.accumulateNodes = plan->accumulateNodes;
                active.counterBinding = plan->counterBinding;
                active.counterAlias = counterAlias;
                active.accumulatorBinding = plan->accumulatorBinding;
                active.accumulatorAlias = accAlias;
                active.snapshotData = dataName;
                activeLoopInt64_ = active;
            }
            if (f.body) {
                line(tb, indent + 4, "{");
                emitBranch(*f.body, tb, indent + 5);
                line(tb, indent + 4, "}");
            }
            const bool failed = activeLoopInt64_.failed;
            activeLoopInt64_ = savedActive;
            popFlowFrame();
            line(tb, indent + 3, "}");
            line(tb, indent + 3, continueLabel + ": ;");
            line(tb, indent + 2, "}");
            line(tb, indent + 2, breakLabel + ": ;");
            if (!accAlias.empty()) {
                line(tb, indent + 2,
                     "(" + expr(*plan->accumulatorRep) +
                         " = static_cast<double>(" + accAlias + "));");
            }
            line(tb, indent + 1, "}");
            if (!failed) {
                out += tb;
                line(out, indent + 1, "else {");
                ++loopInt64Suppress_;
                emitFor(f, jsLabel, out, indent + 2);
                --loopInt64Suppress_;
                line(out, indent + 1, "}");
                line(out, indent, "}");
            } else {
                ++loopInt64Suppress_;
                emitFor(f, jsLabel, out, indent);
                --loopInt64Suppress_;
            }
            return continueLabel;
        }
    }
    // Regular-array loop snapshot (proof above): unlike `while`, a `for`
    // header proves the start syntactically - an integral literal init of
    // the counter - so no entry gate is needed and matching sites emit the
    // raw pointer directly. The update must be the unit increment and the
    // body must not write the counter at all (the header step runs after
    // the body, including on `continue`). A v4 identifier bound gates
    // like the v2 literal bound; a conjunction condition keeps the
    // checked accessors here (the header update steps one counter).
    const std::vector<ArraySnapshotPlan> snapshotPlans = [&]() {
        if (!f.condition || !f.body || !f.update) {
            return std::vector<ArraySnapshotPlan>{};
        }
        const auto condition = parseSnapshotCondition(
            f.condition.get(), sema_, numericConstBindings_);
        if (!condition) return std::vector<ArraySnapshotPlan>{};
        std::optional<std::int64_t> start;
        if (f.init && f.init->kind == NodeKind::VariableDeclaration) {
            const auto& vd = static_cast<const VariableDeclaration&>(*f.init);
            for (const auto& declaration : vd.declarations) {
                if (!declaration || !declaration->id ||
                    declaration->id->kind != NodeKind::Identifier) {
                    continue;
                }
                const auto& id =
                    static_cast<const Identifier&>(*declaration->id);
                const auto binding = snapshotBindingOf(sema_, id.nodeId);
                if (id.name != condition->counter->name ||
                    (declaration->nodeId != condition->counterBinding &&
                     (!binding || *binding != condition->counterBinding))) {
                    continue;
                }
                start = snapshotConstInt(declaration->init.get());
                break;
            }
        } else if (f.init) {
            const Expr* initExpr = dynamic_cast<const Expr*>(f.init.get());
            if (initExpr &&
                initExpr->kind == NodeKind::AssignmentExpr) {
                const auto& assignment =
                    static_cast<const AssignmentExpr&>(*initExpr);
                const auto binding =
                    assignment.target &&
                            assignment.target->kind == NodeKind::Identifier
                        ? snapshotBindingOf(sema_, assignment.target->nodeId)
                        : std::nullopt;
                if (assignment.op == AssignOp::Assign && binding &&
                    *binding == condition->counterBinding) {
                    start = snapshotConstInt(assignment.value.get());
                }
            }
        }
        if (!start || *start < 0) return std::vector<ArraySnapshotPlan>{};
        if (!snapshotIncrementTarget(f.update.get(), sema_,
                                     condition->counterBinding,
                                     condition->counter->name)) {
            return std::vector<ArraySnapshotPlan>{};
        }
        Type counterType = effectiveType(*condition->counter);
        if (counterType.isLiteral()) counterType = counterType.literalBaseType();
        const bool counterNumber = counterType.kind == TypeKind::F64;
        const bool counterNativeInt =
            counterType.kind == TypeKind::Native &&
            isNativeInteger(counterType);
        if (!counterNumber && !counterNativeInt) {
            return std::vector<ArraySnapshotPlan>{};
        }
        // v4 identifier bound: numeric-typed, distinct from the counter
        // (the parse checks the latter); receiver-distinctness is
        // per-receiver below and the for-init exclusion follows the
        // initBindings computation.
        bool boundSigned = false;
        bool boundIsNumber = false;
        const std::string boundName =
            condition->identifierBound && condition->boundExpr != nullptr
                ? static_cast<const Identifier&>(*condition->boundExpr).name
                : std::string();
        if (condition->identifierBound) {
            if (condition->boundExpr == nullptr ||
                condition->boundBinding == 0 ||
                condition->boundBinding == condition->counterBinding) {
                return std::vector<ArraySnapshotPlan>{};
            }
            Type boundType = effectiveType(*condition->boundExpr);
            if (boundType.isLiteral()) boundType = boundType.literalBaseType();
            boundIsNumber = boundType.kind == TypeKind::F64;
            const auto* boundNative =
                boundType.kind == TypeKind::Native
                    ? nativeById(boundType.name)
                    : nullptr;
            const bool nativeBoundInt =
                boundNative != nullptr && isNativeInteger(boundType);
            if (!boundIsNumber && !nativeBoundInt) {
                return std::vector<ArraySnapshotPlan>{};
            }
            boundSigned =
                boundIsNumber ||
                (boundNative != nullptr && boundNative->isSigned);
        }
        // Bindings the init declares or assigns run in the header, after
        // the snapshot block below: a base over any of them would read the
        // pre-init value there, so invariant-base admission forbids them.
        std::unordered_set<std::uint32_t> initBindings;
        std::unordered_set<std::string> initWrittenNames;
        if (f.init && f.init->kind == NodeKind::VariableDeclaration) {
            const auto& vd = static_cast<const VariableDeclaration&>(*f.init);
            for (const auto& declaration : vd.declarations) {
                if (!declaration) continue;
                initBindings.insert(declaration->nodeId);
                if (declaration->id) {
                    // Plain or pattern declarator id: every leaf
                    // identifier binding/name is init-written.
                    snapshotCollectPatternLeaves(sema_, *declaration->id,
                                                 initBindings,
                                                 &initWrittenNames);
                }
            }
        } else if (f.init) {
            const Expr* initExpr = dynamic_cast<const Expr*>(f.init.get());
            if (initExpr &&
                initExpr->kind == NodeKind::AssignmentExpr) {
                const auto& assignment =
                    static_cast<const AssignmentExpr&>(*initExpr);
                if (assignment.target) {
                    // Plain or pattern assignment target: every leaf
                    // identifier binding/name is init-written.
                    snapshotCollectPatternLeaves(sema_, *assignment.target,
                                                 initBindings,
                                                 &initWrittenNames);
                }
            }
        }
        if (f.init) {
            // Sibling initializers can write base bindings too
            // (`for (let i = 0, j = (b = 3); ...)`): the snapshot block
            // folds bases before the header runs, so any binding written
            // anywhere in the init subtree is forbidden as a base.
            ForInitWriteScan initWrites(sema_);
            initWrites.walk(*f.init);
            initBindings.insert(initWrites.written.begin(),
                                initWrites.written.end());
            initWrittenNames.insert(initWrites.writtenNames.begin(),
                                    initWrites.writtenNames.end());
        }
        // The snapshot block precedes the header, so an identifier bound
        // the init declares or writes would read its pre-init value (or
        // no value) in the gate - reject the collection, as for bases.
        if (condition->identifierBound &&
            (initBindings.count(condition->boundBinding) != 0 ||
             initWrittenNames.count(boundName) != 0)) {
            return std::vector<ArraySnapshotPlan>{};
        }
        // Receivers: v1 names one in the condition (the `.length` bound);
        // v2/v4 (literal/identifier bound) discovers candidates from the
        // body's matching index sites (range already narrowed by the
        // proven start), invariant-base sites included. Every candidate
        // faces the same type checks and the full body scan; every
        // candidate that proves takes a plan (multi-receiver), the rest
        // keep the checked accessors. A `.length`-bound loop stays
        // single-receiver.
        std::vector<SnapshotReceiverScan::Candidate> receivers;
        {
            SnapshotReceiverScan receiverScan(sema_, condition->counterBinding,
                                             -*start, condition->condOffset);
            receiverScan.walk(*f.body);
            if (condition->receiver != nullptr) {
                for (const SnapshotReceiverScan::Candidate& candidate :
                     receiverScan.candidates) {
                    if (candidate.binding == condition->receiverBinding) {
                        receivers.push_back(candidate);
                    }
                }
            } else {
                receivers = std::move(receiverScan.candidates);
            }
        }
        std::vector<ArraySnapshotPlan> plans;
        for (const SnapshotReceiverScan::Candidate& receiver : receivers) {
            if (condition->identifierBound &&
                condition->boundBinding == receiver.binding) {
                continue;
            }
            Type receiverType = effectiveType(*receiver.id);
            if (receiverType.isLiteral()) {
                receiverType = receiverType.literalBaseType();
            }
            if (receiverType.kind != TypeKind::Array ||
                receiverType.isUnion() || receiverType.isNullable()) {
                continue;
            }
            // `bool` has no addressable element storage: std::vector<bool>
            // is the bit-packed specialization whose data() is deleted -
            // the only E for which a vector's data() is deleted - so a
            // bool array never takes a snapshot.
            Type elementType = arrayElemOf(receiverType);
            if (elementType.isLiteral()) {
                elementType = elementType.literalBaseType();
            }
            if (elementType.kind == TypeKind::Boolean) continue;
            CppInfo elementInfo;
            if (!arrayElementInfo(arrayElemOf(receiverType), elementInfo) ||
                elementInfo.cpp.empty() || isStackValueArray(*receiver.id)) {
                continue;
            }
            const auto receiverEnv = lookup(receiver.id->name);
            if (receiverEnv && receiverEnv->cell) continue;
            // Narrowed byte storage (Array<std::uint8_t> under an
            // i64/number element type) mismatches the snapshot pointer -
            // skip (see the emitWhile twin).
            if (narrowU8ArrayDecls_.count(receiver.binding) != 0) continue;
            // Invariant-base form (v3): see the emitWhile twin - pure
            // numeric base, no checked-int mode, no for-init bindings
            // (the snapshot block precedes the header), and no body writes
            // to a base binding (checked against the scan below).
            std::vector<std::uint32_t> baseBindings;
            std::unordered_set<std::string> baseNames;
            if (receiver.hasBase) {
                if (intOn() ||
                    !snapshotBaseAdmitted(receiver.base, sema_,
                                          condition->counterBinding,
                                          receiver.binding, initBindings,
                                          baseBindings)) {
                    continue;
                }
                snapshotBaseNames(receiver.base, baseNames);
                Type baseType = effectiveType(*receiver.base);
                if (baseType.isLiteral()) {
                    baseType = baseType.literalBaseType();
                }
                if (baseType.kind != TypeKind::F64 &&
                    !(baseType.kind == TypeKind::Native &&
                      isNativeInteger(baseType))) {
                    continue;
                }
            }
            std::unordered_map<std::uint32_t, bool> pureLeafCache;
            ArraySnapshotScan scan(
                sema_, receiver.binding, receiver.id->name,
                condition->counterBinding, condition->counter->name, -*start,
                condition->condOffset, 0,
                [this](const std::string& name) {
                    return hasValueBinding(name);
                },
                [this, &pureLeafCache, receiverBinding = receiver.binding,
                 counterBinding = condition->counterBinding](
                    const Identifier& callee) {
                    return snapshotPureLeafCallee(
                        callee, sema_, functionDecls_, numericConstBindings_,
                        [this](const std::string& name) {
                            return hasValueBinding(name);
                        },
                        [this](const std::string& name) {
                            return functions_.count(name) == 0 &&
                                   importBindings_.count(name) == 0 &&
                                   !hasValueBinding(name);
                        },
                        receiverBinding, counterBinding, 0, pureLeafCache);
                },
                receiver.base, receiver.hasBase, nullptr,
                condition->identifierBound ? condition->boundBinding : 0,
                boundName);
            scan.walk(*f.body);
            const bool onceAccepted =
                !scan.reject && scan.counterWrites == 0 &&
                (scan.hasMatchingRead || scan.hasMatchingWrite);
            // Volatile fallback tier (see the emitWhile twin): retry
            // ONLY on a call-only rejection of the once scan; the
            // volatile scan re-derives every other disqualifier.
            std::optional<ArraySnapshotScan> volatileScan;
            bool volatileRefresh = false;
            if (!onceAccepted && scan.reject && scan.rejectedByCall) {
                volatileScan.emplace(
                    sema_, receiver.binding, receiver.id->name,
                    condition->counterBinding, condition->counter->name,
                    -*start, condition->condOffset, 0,
                    [this](const std::string& name) {
                        return hasValueBinding(name);
                    },
                    std::function<bool(const Identifier&)>{}, receiver.base,
                    receiver.hasBase, nullptr,
                    condition->identifierBound ? condition->boundBinding : 0,
                    boundName, true);
                volatileScan->walk(*f.body);
                volatileRefresh =
                    !volatileScan->reject &&
                    volatileScan->counterWrites == 0 &&
                    (volatileScan->hasMatchingRead ||
                     volatileScan->hasMatchingWrite);
            }
            if (!onceAccepted && !volatileRefresh) {
                continue;
            }
            const ArraySnapshotScan& activeScan =
                volatileRefresh ? *volatileScan : scan;
            bool baseWritten = false;
            for (const std::uint32_t binding : baseBindings) {
                if (activeScan.writtenBindings.count(binding) != 0) {
                    baseWritten = true;
                    break;
                }
            }
            if (!baseWritten) {
                // Name fallbacks: plain writes carry no recorded binding,
                // in the body scan and in the for-init write scan alike.
                for (const std::string& name : baseNames) {
                    if (activeScan.writtenNames.count(name) != 0 ||
                        initWrittenNames.count(name) != 0) {
                        baseWritten = true;
                        break;
                    }
                }
            }
            if (baseWritten) continue;
            // v4 identifier-bound invariance (see the emitWhile twin):
            // the scan's written sets cover for-of/for-in left writes
            // that its plain-write bound tracking does not reject.
            if (condition->identifierBound &&
                (activeScan.writtenBindings.count(
                     condition->boundBinding) != 0 ||
                 activeScan.writtenNames.count(boundName) != 0)) {
                continue;
            }
            // Exact-reduction eligibility (#29b): see the emitWhile twin;
            // the trip cap is bound - start (the header step is outside
            // the body scan, so no designated subtree is approved).
            bool exactReduction = false;
            if (!volatileRefresh && elementInfo.cpp == "double" &&
                condition->literalBound && !activeScan.hasMatchingWrite) {
                SnapshotExactSumScan exactScan(
                    sema_, receiver.binding, condition->counterBinding,
                    -*start, condition->condOffset, receiver.base,
                    receiver.hasBase, nullptr);
                exactScan.walk(*f.body);
                if (exactScan.proven && exactScan.receiverReads == 1 &&
                    exactScan.sumAssignments == 1 &&
                    exactScan.readNode != 0 &&
                    exactScan.readNode == exactScan.sumReadNode &&
                    condition->boundValue - *start > 0) {
                    exactReduction = snapshotExactReductionProven(
                        currentProgram_, sema_, receiver.binding,
                        condition->boundValue - *start);
                }
            }
            ArraySnapshotPlan plan;
            const std::string planSuffix =
                plans.empty()
                    ? std::string()
                    : "_" + std::to_string(plans.size());
            plan.dataName =
                "cp3_arr_data_" + std::to_string(f.nodeId) + planSuffix;
            plan.receiverText = mapIdent(receiver.id->name);
            if (receiverEnv && receiverEnv->global) {
                plan.receiverText = moduleRef(receiver.id->name);
            }
            plan.hasBase = receiver.hasBase;
            if (receiver.hasBase) plan.baseText = expr(*receiver.base);
            std::string boundText;
            if (condition->literalBound) {
                // The start is proven by the init literal, so the only
                // entry gate is the bound check, computed once before the
                // loop: `counter + K < B <= size` puts every matching
                // index in range (the `.length` form's rule with the
                // condition offset K). A false gate keeps the checked
                // accessors - the loop, its side effects and its panics
                // are unchanged; the gate only selects the spelling.
                boundText = condition->boundExpr != nullptr
                                ? expr(*condition->boundExpr)
                                : std::to_string(condition->boundValue);
                plan.gateName = "cp3_arr_snap_ok_" +
                                std::to_string(f.nodeId) + planSuffix;
                if (condition->inclusive &&
                    condition->boundExpr != nullptr) {
                    // Inclusive const-ident bound: spell the strict bound
                    // B + 1 explicitly (a pure literal's text already is
                    // the normalized `boundValue`).
                    plan.gateText =
                        "(static_cast<double>(" + boundText +
                        ") + 1.0 <= static_cast<double>((" +
                        plan.receiverText + " ? (*" + plan.receiverText +
                        ").size() : 0)" + "))";
                } else {
                    plan.gateText = "(" + boundText +
                                    " <= static_cast<double>((" +
                                    plan.receiverText + " ? (*" +
                                    plan.receiverText + ").size() : 0)))";
                }
            } else if (condition->identifierBound) {
                // v4 twin of the literal gate above: the proven start
                // plus `counter + K < bound <= size` puts every matching
                // index in range; a signed bound also gates `0 <= bound`
                // (`>= 0.0` for a double bound). Computed once before
                // the loop (after the for-init exclusion above proves
                // the bound readable there); a false gate keeps the
                // checked accessors, panics included.
                boundText = expr(*condition->boundExpr);
                plan.gateName = "cp3_arr_snap_ok_" +
                                std::to_string(f.nodeId) + planSuffix;
                std::string boundCheck =
                    "(" + boundText +
                    " <= static_cast<double>((" + plan.receiverText +
                    " ? (*" + plan.receiverText + ").size() : 0))";
                if (boundSigned) {
                    boundCheck += " && " + boundText +
                                  (boundIsNumber ? " >= 0.0)" : " >= 0)");
                } else {
                    boundCheck += ")";
                }
                plan.gateText = boundCheck;
            }
            if (receiver.hasBase) {
                // As in emitWhile: `0 <= base && base + bound <= size`
                // (bound = literal/identifier bound, or the receiver's
                // own size for the `.length` form, where only base == 0
                // passes) puts every matching index in range and guards
                // forming the offset pointer. A base plan always carries
                // a gate. For an inclusive const-ident bound the strict
                // bound is B + 1 (`base + B + 1 <= size`); a pure literal's
                // text already is the normalized `boundValue`.
                const std::string boundDouble =
                    (condition->literalBound || condition->identifierBound)
                        ? (condition->literalBound && condition->inclusive &&
                                   condition->boundExpr != nullptr
                               ? "(static_cast<double>(" + boundText +
                                     ") + 1.0)"
                               : "static_cast<double>(" + boundText + ")")
                        : "static_cast<double>((" + plan.receiverText +
                              " ? (*" + plan.receiverText +
                              ").size() : 0))";
                // The header's counter is not in scope yet. Compare the
                // known start against the strict bound before evaluating
                // a potentially trapping base on an empty loop.
                const std::string baseCheck =
                    "(" + std::to_string(*start + condition->condOffset) +
                    " < " + boundDouble + ") && (static_cast<double>((" + plan.baseText +
                    ")) >= 0.0 && static_cast<double>((" + plan.baseText +
                    ")) + " +
                    boundDouble +
                    " <= static_cast<double>((" + plan.receiverText +
                    " ? (*" + plan.receiverText + ").size() : 0)))";
                if (plan.gateName.empty()) {
                    plan.gateName = "cp3_arr_snap_ok_" +
                                    std::to_string(f.nodeId) + planSuffix;
                    plan.gateText = baseCheck;
                } else {
                    plan.gateText += " && " + baseCheck;
                }
            }
            plan.volatileRefresh = volatileRefresh;
            if (volatileRefresh) {
                // A `.length`-bound plan otherwise carries no gate
                // (the proven start); volatile plans always gate, so
                // dispatch never raw-fires on the refreshed pointer
                // without the per-iteration range proof.
                if (plan.gateName.empty()) {
                    plan.gateName = "cp3_arr_snap_ok_" +
                                    std::to_string(f.nodeId) + planSuffix;
                }
                bool baseNumber = false;
                if (receiver.hasBase) {
                    Type baseType = effectiveType(*receiver.base);
                    if (baseType.isLiteral()) {
                        baseType = baseType.literalBaseType();
                    }
                    baseNumber = baseType.kind == TypeKind::F64;
                }
                plan.gateText = snapshotVolatileGateText(
                    expr(*condition->counter), counterNumber,
                    plan.receiverText, -*start, condition->condOffset,
                    receiver.hasBase, plan.baseText, baseNumber);
            }
            plan.elemCpp = elementInfo.cpp;
            plan.receiverBinding = receiver.binding;
            plan.counterBinding = condition->counterBinding;
            plan.minOffset = -*start;
            plan.maxOffset = condition->condOffset;
            plan.hasWrite = activeScan.hasMatchingWrite;
            plan.exactReduction = volatileRefresh ? false : exactReduction;
            plan.literalBound = condition->literalBound;
            plan.boundValue = condition->boundValue;
            plan.counterText = expr(*condition->counter);
            plans.push_back(std::move(plan));
        }
        return plans;
    }();
    // The reassociate pragma is loop-scoped, so it may fire only when
    // EVERY plan's receiver is proven exact; one unproven receiver's
    // accumulation would otherwise be reassociated too.
    bool snapshotExactReduction = !snapshotPlans.empty();
    for (const ArraySnapshotPlan& plan : snapshotPlans) {
        snapshotExactReduction =
            snapshotExactReduction && plan.exactReduction;
    }
    // String-receiver loop snapshot (worker-transfer fix 1): the `for`
    // twin of the emitWhile proof above. The literal start is proven by
    // the header, so a receiver-`.length` bound needs no gate; an
    // identifier bound is gated on `bound <= receiver.size()` (plus
    // `0 <= bound` for a signed/number bound) and a literal bound on
    // `bound <= size`, computed once before the loop.
    const std::vector<StringSnapshotPlan> stringSnapshotPlans = [&]() {
        if (intOn() || !f.condition || !f.body || !f.update) {
            return std::vector<StringSnapshotPlan>{};
        }
        const auto condition = parseStringSnapshotCondition(
            f.condition.get(), sema_, numericConstBindings_);
        if (!condition) return std::vector<StringSnapshotPlan>{};
        std::optional<std::int64_t> start;
        if (f.init && f.init->kind == NodeKind::VariableDeclaration) {
            const auto& vd = static_cast<const VariableDeclaration&>(*f.init);
            for (const auto& declaration : vd.declarations) {
                if (!declaration || !declaration->id ||
                    declaration->id->kind != NodeKind::Identifier) {
                    continue;
                }
                const auto& id =
                    static_cast<const Identifier&>(*declaration->id);
                const auto binding = snapshotBindingOf(sema_, id.nodeId);
                if (id.name != condition->counter->name ||
                    (declaration->nodeId != condition->counterBinding &&
                     (!binding || *binding != condition->counterBinding))) {
                    continue;
                }
                start = snapshotConstInt(declaration->init.get());
                break;
            }
        } else if (f.init) {
            const Expr* initExpr = dynamic_cast<const Expr*>(f.init.get());
            if (initExpr &&
                initExpr->kind == NodeKind::AssignmentExpr) {
                const auto& assignment =
                    static_cast<const AssignmentExpr&>(*initExpr);
                const auto binding =
                    assignment.target &&
                            assignment.target->kind == NodeKind::Identifier
                        ? snapshotBindingOf(sema_, assignment.target->nodeId)
                        : std::nullopt;
                if (assignment.op == AssignOp::Assign && binding &&
                    *binding == condition->counterBinding) {
                    start = snapshotConstInt(assignment.value.get());
                }
            }
        }
        if (!start || *start < 0) return std::vector<StringSnapshotPlan>{};
        if (!snapshotIncrementTarget(f.update.get(), sema_,
                                     condition->counterBinding,
                                     condition->counter->name)) {
            return std::vector<StringSnapshotPlan>{};
        }
        Type counterType = effectiveType(*condition->counter);
        if (counterType.isLiteral()) counterType = counterType.literalBaseType();
        const bool counterNumber = counterType.kind == TypeKind::F64;
        const bool counterNativeInt =
            counterType.kind == TypeKind::Native &&
            isNativeInteger(counterType);
        if (!counterNumber && !counterNativeInt) {
            return std::vector<StringSnapshotPlan>{};
        }
        // The snapshot block precedes the header: a receiver root or bound
        // declared/written by the init would read its pre-init value there.
        std::unordered_set<std::uint32_t> initBindings;
        std::unordered_set<std::string> initWrittenNames;
        if (f.init && f.init->kind == NodeKind::VariableDeclaration) {
            const auto& vd = static_cast<const VariableDeclaration&>(*f.init);
            for (const auto& declaration : vd.declarations) {
                if (!declaration) continue;
                initBindings.insert(declaration->nodeId);
                if (declaration->id) {
                    // Plain or pattern declarator id: every leaf
                    // identifier binding/name is init-written.
                    snapshotCollectPatternLeaves(sema_, *declaration->id,
                                                 initBindings,
                                                 &initWrittenNames);
                }
            }
        } else if (f.init) {
            const Expr* initExpr = dynamic_cast<const Expr*>(f.init.get());
            if (initExpr &&
                initExpr->kind == NodeKind::AssignmentExpr) {
                const auto& assignment =
                    static_cast<const AssignmentExpr&>(*initExpr);
                if (assignment.target) {
                    // Plain or pattern assignment target: every leaf
                    // identifier binding/name is init-written.
                    snapshotCollectPatternLeaves(sema_, *assignment.target,
                                                 initBindings,
                                                 &initWrittenNames);
                }
            }
        }
        if (f.init) {
            ForInitWriteScan initWrites(sema_);
            initWrites.walk(*f.init);
            initBindings.insert(initWrites.written.begin(),
                                initWrites.written.end());
            initWrittenNames.insert(initWrites.writtenNames.begin(),
                                    initWrites.writtenNames.end());
        }
        std::vector<StringSnapshotReceiverScan::Candidate> receivers;
        {
            StringSnapshotReceiverScan receiverScan(
                sema_, condition->counterBinding, -*start,
                condition->condOffset);
            receiverScan.walk(*f.body);
            if (condition->boundKind ==
                StringSnapshotCondition::BoundKind::ReceiverLength) {
                for (const auto& candidate : receiverScan.candidates) {
                    if (snapshotExprEqual(candidate.receiver,
                                          condition->receiver, sema_)) {
                        receivers.push_back(candidate);
                    }
                }
            } else {
                receivers = std::move(receiverScan.candidates);
            }
        }
        const std::string boundName =
            condition->boundKind ==
                    StringSnapshotCondition::BoundKind::IdentifierBound &&
                condition->boundExpr
                ? static_cast<const Identifier&>(*condition->boundExpr).name
                : std::string();
        const std::uint32_t scanBoundBinding =
            condition->boundKind ==
                    StringSnapshotCondition::BoundKind::IdentifierBound
                ? condition->boundBinding
                : 0;
        // Identifier-bound validation (the array v4 twin; see the
        // emitWhile string twin for the gate spelling).
        bool boundSigned = false;
        bool boundIsNumber = false;
        if (condition->boundKind ==
            StringSnapshotCondition::BoundKind::IdentifierBound) {
            if (condition->boundExpr == nullptr || scanBoundBinding == 0 ||
                scanBoundBinding == condition->counterBinding) {
                return std::vector<StringSnapshotPlan>{};
            }
            Type boundType = effectiveType(*condition->boundExpr);
            if (boundType.isLiteral()) {
                boundType = boundType.literalBaseType();
            }
            boundIsNumber = boundType.kind == TypeKind::F64;
            const auto* boundNative =
                boundType.kind == TypeKind::Native
                    ? nativeById(boundType.name)
                    : nullptr;
            const bool nativeBoundInt =
                boundNative != nullptr && isNativeInteger(boundType);
            if (!boundIsNumber && !nativeBoundInt) {
                return std::vector<StringSnapshotPlan>{};
            }
            boundSigned =
                boundIsNumber ||
                (boundNative != nullptr && boundNative->isSigned);
        }
        std::vector<StringSnapshotPlan> plans;
        for (const auto& receiver : receivers) {
            Type receiverType = effectiveType(*receiver.receiver);
            if (receiverType.isLiteral()) {
                receiverType = receiverType.literalBaseType();
            }
            if (receiverType.kind != TypeKind::String ||
                receiverType.isUnion() || receiverType.isNullable()) {
                continue;
            }
            const auto receiverEnv = lookup(receiver.rootId->name);
            if (receiverEnv && receiverEnv->cell) continue;
            if (receiver.rootBinding == condition->counterBinding ||
                (scanBoundBinding != 0 &&
                 receiver.rootBinding == scanBoundBinding) ||
                initBindings.count(receiver.rootBinding) != 0 ||
                initWrittenNames.count(receiver.rootId->name) != 0 ||
                (scanBoundBinding != 0 &&
                 (initBindings.count(scanBoundBinding) != 0 ||
                  initWrittenNames.count(boundName) != 0))) {
                continue;
            }
            if (!stringReceiverChainPlain(receiver.receiver, sema_)) continue;
            std::unordered_map<std::uint32_t, bool> pureLeafCache;
            ArraySnapshotScan scan(
                sema_, receiver.rootBinding, receiver.rootId->name,
                condition->counterBinding, condition->counter->name, -*start,
                condition->condOffset, 0,
                [this](const std::string& name) {
                    return hasValueBinding(name);
                },
                [this, &pureLeafCache,
                 receiverBinding = receiver.rootBinding,
                 counterBinding = condition->counterBinding](
                    const Identifier& callee) {
                    return snapshotPureLeafCallee(
                        callee, sema_, functionDecls_, numericConstBindings_,
                        [this](const std::string& name) {
                            return hasValueBinding(name);
                        },
                        [this](const std::string& name) {
                            return functions_.count(name) == 0 &&
                                   importBindings_.count(name) == 0 &&
                                   !hasValueBinding(name);
                        },
                        receiverBinding, counterBinding, 0, pureLeafCache);
                },
                nullptr, false, receiver.receiver, scanBoundBinding,
                boundName);
            scan.walk(*f.body);
            if (scan.reject || scan.counterWrites != 0 ||
                !scan.hasMatchingRead) {
                continue;
            }
            // Identifier-bound invariance (see the emitWhile string
            // twin): the scan's written sets cover for-of/for-in left
            // writes that its plain-write bound tracking does not reject.
            if (condition->boundKind ==
                    StringSnapshotCondition::BoundKind::IdentifierBound &&
                (scan.writtenBindings.count(condition->boundBinding) != 0 ||
                 scan.writtenNames.count(boundName) != 0)) {
                continue;
            }
            StringSnapshotPlan plan;
            const std::string planSuffix =
                plans.empty()
                    ? std::string()
                    : "_" + std::to_string(plans.size());
            plan.dataName =
                "cp3_str_data_" + std::to_string(f.nodeId) + planSuffix;
            plan.recvName =
                "cp3_str_recv_" + std::to_string(f.nodeId) + planSuffix;
            plan.receiverText = expr(*receiver.receiver);
            plan.key = receiver.key;
            plan.rootBinding = receiver.rootBinding;
            plan.counterBinding = condition->counterBinding;
            plan.minOffset = -*start;
            plan.maxOffset = condition->condOffset;
            if (condition->boundKind ==
                StringSnapshotCondition::BoundKind::IdentifierBound) {
                // The v4 twin of the literal gate below (see the
                // emitWhile string twin): the proven start plus
                // `counter + K < bound <= size` puts every matching
                // index in range; a signed bound also gates
                // `0 <= bound` (`>= 0.0` for a double bound). Computed
                // once before the loop (after the for-init exclusion
                // above proves the bound readable there); a false gate
                // keeps the checked accessors bit-for-bit.
                plan.gateName =
                    "cp3_str_snap_ok_" + std::to_string(f.nodeId) + planSuffix;
                const std::string boundText = expr(*condition->boundExpr);
                std::string boundCheck =
                    "(" + boundText +
                    " <= static_cast<double>(" + plan.recvName + ".size())";
                if (boundSigned) {
                    boundCheck += " && " + boundText +
                                  (boundIsNumber ? " >= 0.0)" : " >= 0)");
                } else {
                    boundCheck += ")";
                }
                plan.gateText = boundCheck;
            } else if (condition->boundKind ==
                       StringSnapshotCondition::BoundKind::LiteralBound) {
                plan.gateName =
                    "cp3_str_snap_ok_" + std::to_string(f.nodeId) + planSuffix;
                const std::string boundText =
                    condition->boundExpr != nullptr
                        ? expr(*condition->boundExpr)
                        : std::to_string(condition->boundValue);
                if (condition->inclusive &&
                    condition->boundExpr != nullptr) {
                    // Inclusive const-ident bound: spell the strict bound
                    // B + 1 explicitly (a pure literal's text already is
                    // the normalized `boundValue`).
                    plan.gateText =
                        "(static_cast<double>(" + boundText +
                        ") + 1.0 <= static_cast<double>(" + plan.recvName +
                        ".size()" + "))";
                } else {
                    plan.gateText =
                        "(" + boundText +
                        " <= static_cast<double>(" + plan.recvName + ".size()))";
                }
            }
            plans.push_back(std::move(plan));
        }
        return plans;
    }();
    std::vector<std::pair<std::uint32_t, std::optional<ArraySnapshot>>>
        previousSnapshots;
    std::vector<std::pair<std::string, std::optional<StringSnapshot>>>
        previousStringSnapshots;
    const bool anySnapshotPlans =
        !snapshotPlans.empty() || !stringSnapshotPlans.empty();
    const std::string breakLabel = freshLabel("for_end_");
    const std::string continueLabel = freshLabel("for_next_");
    pushFlowFrame(true, breakLabel, continueLabel, jsLabel);
    pushScope();
    std::string init;
    if (f.init) {
        if (f.init->kind == NodeKind::VariableDeclaration) {
            const auto& vd = static_cast<const VariableDeclaration&>(*f.init);
            init = forInitText(vd, out, indent);
        } else if (auto exp = dynamic_cast<const Expr*>(f.init.get())) {
            init = expr(*exp);
        }
    }
    // Counted-loop condition proof (support/int/loop_proof), after the init
    // emission so the counter binding is in scope for the facts lambda: a
    // proven header step (`x++` / `x += 1` / `x = x + 1`) records its checked
    // node for the plain-operator consumption sites. Silent until runUnit
    // populates `refParamBindings_`.
    if (refParamBindingsPopulated_) {
        if (const auto proof = detail::loopProvenNoOverflowIncrement(
                f, sema_,
                [this](const std::string& name, std::uint32_t declId) {
                    detail::CounterBindingFacts facts;
                    if (const auto binding = lookup(name)) {
                        facts.found = true;
                        facts.global = binding->global;
                        // See the while-site twin: `isCell` is current-frame
                        // only; the binding flag covers outer-frame cells.
                        facts.cell = binding->cell;
                    }
                    facts.cell = facts.cell || isCell(name);
                    facts.refParam =
                        refParamBindings_.count(declId) != 0;
                    facts.isParam =
                        paramBindings_.count(declId) != 0;
                    return facts;
                })) {
            loopProvenNoOverflow_.insert(proof->checkedNode);
        }
    }
    const std::string condition = f.condition ? condCondition(*f.condition) : "";
    const std::string update = f.update ? expr(*f.update) : "";
    // Reserve before taking any data pointers or emitting loop pragmas.
    emitCountedForReserveHint(*this, f, out, indent);
    if (anySnapshotPlans) {
        needsTypedArray_ = true;
        line(out, indent, "{");
        ++indent;
        if (snapshotExactReduction) {
            // The DataView fast loop's exact-reduction spelling (see
            // emitWhile): only under the proven single-receiver sum.
            line(out, indent, "#if defined(__clang__)");
            line(out, indent, "#pragma clang fp reassociate(on)");
            line(out, indent, "#endif");
        }
        for (const ArraySnapshotPlan& snapshotPlan : snapshotPlans) {
            if (snapshotPlan.volatileRefresh) {
                // Mutable gate/pointer refreshed at the top of every
                // iteration (see emitWhile); the literal initializers
                // also keep this pre-header block free of any receiver/
                // base/bound evaluation the header has not reached yet.
                line(out, indent,
                     "bool " + snapshotPlan.gateName + " = false;");
                line(out, indent,
                     std::string(snapshotPlan.hasWrite ? "" : "const ") +
                         snapshotPlan.elemCpp + "* " +
                         snapshotPlan.dataName + " = nullptr;");
            } else if (snapshotPlan.hasBase) {
                // Gate first (see emitWhile): it proves the base range
                // and guards forming the offset pointer in the ternary.
                line(out, indent, "const bool " + snapshotPlan.gateName +
                                      " = " + snapshotPlan.gateText + ";");
                {
                    // Plain pointer, no `__restrict__`: the proof admits
                    // element writes and non-matching receiver reads
                    // through the vector's own pointer, which a restrict
                    // promise would contradict.
                    const std::string plainDecl =
                        std::string(snapshotPlan.hasWrite ? "" : "const ") +
                        snapshotPlan.elemCpp + "* const " +
                        snapshotPlan.dataName + " = (" +
                        snapshotPlan.gateName + " && " +
                        snapshotPlan.receiverText + ") ? (*" +
                        snapshotPlan.receiverText +
                        ").data() + static_cast<std::size_t>((" +
                        snapshotPlan.baseText + ")) : (" +
                        snapshotPlan.receiverText + " ? (*" +
                        snapshotPlan.receiverText +
                        ").data() : nullptr);";
                    line(out, indent, plainDecl);
                }
            } else {
                const std::string plainDecl =
                    std::string(snapshotPlan.hasWrite ? "" : "const ") +
                    snapshotPlan.elemCpp + "* const " +
                    snapshotPlan.dataName + " = (" +
                    snapshotPlan.receiverText + " ? (*" +
                    snapshotPlan.receiverText + ").data() : nullptr);";
                line(out, indent, plainDecl);
                if (!snapshotPlan.gateName.empty()) {
                    // Literal bound (v2): the start is already proven by
                    // the init, so the gate is the bound check alone,
                    // computed once here.
                    line(out, indent,
                         "const bool " + snapshotPlan.gateName + " = " +
                             snapshotPlan.gateText + ";");
                }
            }
            std::optional<ArraySnapshot> previous;
            const auto found = activeArraySnapshots_.find(
                snapshotPlan.receiverBinding);
            if (found != activeArraySnapshots_.end()) {
                previous = found->second;
            }
            previousSnapshots.push_back({snapshotPlan.receiverBinding,
                                         previous});
            activeArraySnapshots_[snapshotPlan.receiverBinding] =
                ArraySnapshot{snapshotPlan.dataName, snapshotPlan.gateName,
                              snapshotPlan.counterBinding,
                              snapshotPlan.minOffset,
                              snapshotPlan.maxOffset};
        }
        // String snapshots (see the emitWhile twin): receiver reference
        // and data pointer taken once, before the loop header runs.
        for (const StringSnapshotPlan& stringPlan : stringSnapshotPlans) {
            needsString_ = true;
            line(out, indent,
                 "const std::string& " + stringPlan.recvName + " = (" +
                     stringPlan.receiverText + ");");
            line(out, indent,
                 "const char* const " + stringPlan.dataName + " = " +
                     stringPlan.recvName + ".data();");
            if (!stringPlan.gateText.empty()) {
                line(out, indent,
                     "const bool " + stringPlan.gateName + " = " +
                         stringPlan.gateText + ";");
            }
            std::optional<StringSnapshot> previous;
            const auto found =
                activeStringSnapshots_.find(stringPlan.key);
            if (found != activeStringSnapshots_.end()) {
                previous = found->second;
            }
            previousStringSnapshots.push_back({stringPlan.key, previous});
            activeStringSnapshots_[stringPlan.key] =
                StringSnapshot{stringPlan.dataName,
                               stringPlan.gateText.empty()
                                   ? std::string()
                                   : stringPlan.gateName,
                               stringPlan.counterBinding,
                               stringPlan.minOffset, stringPlan.maxOffset};
        }
    }
    if (snapshotExactReduction) {
        // Exact-reduction vectorize extension (probe-verified clang 23):
        // width 4 is the conservative double width. Exact plans already
        // require double elements; the all-plans check keeps any mixed
        // plan set on the plain spelling. Hint-only either way.
        bool allDouble = !snapshotPlans.empty();
        for (const ArraySnapshotPlan& plan : snapshotPlans) {
            allDouble = allDouble && plan.elemCpp == "double";
        }
        if (allDouble) {
            line(out, indent, "#if defined(__clang__) && __clang_major__ >= 19");
            line(out, indent,
                 "#pragma clang loop vectorize(enable) vectorize_width(4) interleave(enable) interleave_count(2) vectorize_predicate(enable)");
            line(out, indent, "#endif");
        } else {
            line(out, indent, "#if defined(__clang__)");
            line(out, indent, "#pragma clang loop vectorize(enable)");
            line(out, indent, "#endif");
        }
    }
    {
        // Snapshot-loop unroll (#30): see the emitWhile twin (the
        // boundValue proxy and the exact-reduction exclusion included).
        bool unroll = false;
        for (const ArraySnapshotPlan& plan : snapshotPlans) {
            unroll = unroll || (plan.literalBound && plan.boundValue > 0 &&
                                plan.boundValue <= 32);
        }
        if (unroll) {
            line(out, indent, "#if defined(__clang__)");
            line(out, indent, "#pragma clang loop unroll(full)");
            line(out, indent, "#endif");
        }
        bool partialUnroll = false;
        for (const ArraySnapshotPlan& plan : snapshotPlans) {
            partialUnroll = partialUnroll ||
                            (plan.literalBound && plan.boundValue >= 64 &&
                             !plan.exactReduction);
        }
        if (partialUnroll) {
            line(out, indent, "#if defined(__clang__) && __clang_major__ >= 19");
            line(out, indent, "#pragma clang loop unroll_count(4)");
            line(out, indent, "#endif");
        }
    }
    line(out, indent, "for (" + init + "; " + condition + "; " + update + ") {");
    if (f.body) {
        line(out, indent + 1, "{");
        // Volatile refresh, at the very top of the body (see emitWhile):
        // before every statement, hence before the first matching site
        // and before any call of this iteration.
        for (const ArraySnapshotPlan& plan : snapshotPlans) {
            if (!plan.volatileRefresh) continue;
            line(out, indent + 2,
                 plan.gateName + " = " + plan.gateText + ";");
            if (plan.hasBase) {
                line(out, indent + 2,
                     plan.dataName + " = (" + plan.gateName + " && " +
                         plan.receiverText + ") ? (*" + plan.receiverText +
                         ").data() + static_cast<std::size_t>((" +
                         plan.baseText + ")) : (" + plan.receiverText +
                         " ? (*" + plan.receiverText +
                         ").data() : nullptr);");
            } else {
                line(out, indent + 2,
                     plan.dataName + " = (" + plan.receiverText +
                         " ? (*" + plan.receiverText +
                         ").data() : nullptr);");
            }
        }
        // Snapshot-loop intrinsics (#30): the guarded prefetch stays here
        // (the literal start is proven by the header, unlike the `while`
        // twin where it was removed), plus the guarded gate assume.
        // Volatile plans drop both: the prefetch would form
        // `data + counter + 8` on a pointer/counter a callee may have
        // moved, and their gate is not the entry-invariant flag.
        for (const ArraySnapshotPlan& plan : snapshotPlans) {
            if (!plan.volatileRefresh && plan.literalBound &&
                plan.boundValue >= 64 && !plan.dataName.empty() &&
                !plan.counterText.empty()) {
                line(out, indent + 2, "#if defined(__clang__) || defined(__GNUC__)");
                line(out, indent + 2,
                     "__builtin_prefetch(" + plan.dataName +
                         " + static_cast<std::size_t>(" + plan.counterText +
                         ") + 8, 0, 1);");
                line(out, indent + 2, "#endif");
            }
            if (!plan.gateName.empty() && !plan.volatileRefresh) {
                line(out, indent + 2,
                     "#if defined(__clang__) && __clang_major__ >= 19");
                line(out, indent + 2,
                     "if (" + plan.gateName + ") __builtin_assume(" +
                         plan.gateName + ");");
                line(out, indent + 2, "#endif");
            }
        }
        emitBranch(*f.body, out, indent + 2);
        line(out, indent + 1, "}");
    }
    line(out, indent + 1, continueLabel + ": ;");
    line(out, indent, "}");
    popScope();
    popFlowFrame();
    if (anySnapshotPlans) {
        for (auto it = previousSnapshots.rbegin();
             it != previousSnapshots.rend(); ++it) {
            if (it->second) activeArraySnapshots_[it->first] = *it->second;
            else activeArraySnapshots_.erase(it->first);
        }
        for (auto it = previousStringSnapshots.rbegin();
             it != previousStringSnapshots.rend(); ++it) {
            if (it->second) activeStringSnapshots_[it->first] = *it->second;
            else activeStringSnapshots_.erase(it->first);
        }
        --indent;
        line(out, indent, "}");
    }
    line(out, indent, breakLabel + ": ;");
    return continueLabel;
}

// -----------------------------------------------------------------------------
// for-of / for-in
// -----------------------------------------------------------------------------
// The array lowering lives in its family unit (src/language/arrays/codegen_methods.cpp):
// it owns the element-type gate and the lifetime-safe source handle.
void Generator::emitForOf(const ForOfStatement& f, const std::string& jsLabel,
                          std::string& out, int indent) {
    // `for await (...)` awaits every value it binds; it is the same loop with
    // an await on the bound value.
    if (f.isAwait) {
        ArrayEmitter::forAwait(*this, f, jsLabel, out, indent);
        return;
    }
    ArrayEmitter::forOf(*this, f, jsLabel, out, indent);
}

// The `for...in` binding: the key (the index, or a `Map`'s key) bound to the
// loop variable. A destructuring target unpacks the key the same way the
// `for...of` loop unpacks an element.
void Generator::emitForInBinding(const ForInStatement& f,
                                 const std::string& keyExpr,
                                 const std::string& keyCpp, std::string& out,
                                 int indent) {
    const auto* vd =
        f.left && f.left->kind == NodeKind::VariableDeclaration
            ? static_cast<const VariableDeclaration*>(f.left.get())
            : nullptr;
    if (vd != nullptr) {
        const std::string cv = (vd->kind == VarKind::Const) ? "const " : "";
        for (const auto& declPtr : vd->declarations) {
            const VariableDeclarator* d = declPtr.get();
            if (d == nullptr || !d->id) continue;
            if (d->id->kind == NodeKind::Identifier) {
                const std::string name =
                    mapIdent(static_cast<const Identifier&>(*d->id).name);
                const std::optional<Type> bt = bindingType(*d);
                const CppInfo ci = bt ? classify(*bt) : CppInfo{};
                line(out, indent,
                     cv + (ci.representable ? ci.cpp : keyCpp) + " " + name +
                         " = " + keyExpr + ";");
                declare(static_cast<const Identifier&>(*d->id).name, bt);
            } else {
                const std::optional<Type> bt = resolvedBindingType(*d);
                PatternEmitter(*this).emitBindings(*d->id, keyExpr, bt, out,
                                                   indent);
            }
        }
        return;
    }
    if (f.left && isPatternNode(*f.left)) {
        PatternEmitter(*this).emitBindings(*f.left, keyExpr, Type::unknown(),
                                           out, indent);
        return;
    }
    // An assignment target (`for (existing in src)`) is not a binding.
    reportCodegenError(f, diagcode::kTypeMismatch,
                       "type mismatch: the for...in target must be a binding");
}

// `for (const k in source)`: the keys of a `Map` and the indices of an
// ordered collection (an array, a `Set`) - spec 06: "loop over keys/indices".
// A plain object (or a class instance) is banned (spec 08): its field list is
// known at compile time.
void Generator::emitForIn(const ForInStatement& f, const std::string& jsLabel,
                          std::string& out, int indent) {
    if (intOn()) intFail();
    const Type src = f.right ? effectiveType(*f.right) : Type::unknown();
    const bool isMap = src.kind == TypeKind::Class && src.name == "Map";
    const bool isSet = src.kind == TypeKind::Class && src.name == "Set";
    const bool isArray = src.kind == TypeKind::Array;
    if (!f.right || (!isMap && !isSet && !isArray)) {
        reportCodegenError(f, diagcode::kTypeMismatch,
                           "type mismatch: for...in needs an array, a Set or a "
                           "Map");
        line(out, indent, "{");
        line(out, indent + 1, "/* for...in: unsupported source */");
        line(out, indent, "}");
        return;
    }

    const std::string breakLabel = freshLabel("forin_end_");
    const std::string continueLabel = freshLabel("forin_next_");
    // The source handle is bound to a named local before the loop: the
    // expression may build a fresh array (a literal) and the loop must not
    // rebuild it on every iteration.
    const std::string source = freshLabel("forin_src_");
    const std::string recv = expr(*f.right);
    // The key: the index of an ordered collection, a `Map`'s own key type.
    std::string keyExpr;
    std::string keyCpp = "double";
    std::string header;
    if (isMap) {
        const Type keyType =
            src.parts.empty() ? Type::unknown() : src.parts.front();
        const CppInfo kc = classify(keyType);
        if (!kc.representable) {
            reportCodegenError(f, diagcode::kTypeMismatch,
                               "type mismatch: a Map key type has no C++ "
                               "spelling");
            line(out, indent, "{");
            line(out, indent + 1, "/* for...in: unsupported Map key */");
            line(out, indent, "}");
            return;
        }
        keyCpp = kc.cpp;
        // `m.keys()` is the runtime's insertion-ordered key array (D44).
        const std::string keys = freshLabel("forin_keys_");
        const std::string item = freshLabel("forin_key_");
        needsCollections_ = true;
        header = "for (auto " + keys + " = (" + recv + ")->keys(); " + kc.cpp +
                 " " + item + " : *" + keys + ") {";
        keyExpr = item;
    } else {
        // The indices: the array's slots, the `Set`'s entries. The counter is
        // declared before the loop: a C++ `for` header carries one
        // declaration list, so it cannot hold the source handle and the
        // counter at once.
        needsTypedArray_ = true;
        const std::string idx = freshLabel("forin_idx_");
        line(out, indent, "double " + idx + " = 0.0;");
        header = "for (auto " + source + " = " + recv + "; " + idx +
                 " < static_cast<double>(" + source + "->size()); " + idx +
                 " += 1.0) {";
        keyExpr = idx;
    }

    pushFlowFrame(true, breakLabel, continueLabel, jsLabel);
    pushScope();
    line(out, indent, header);
    emitForInBinding(f, keyExpr, keyCpp, out, indent + 1);
    if (f.body) emitBranch(*f.body, out, indent + 1);
    line(out, indent + 1, continueLabel + ": ;");
    line(out, indent, "}");
    popScope();
    popFlowFrame();
    line(out, indent, breakLabel + ": ;");
}

// -----------------------------------------------------------------------------
// switch
// -----------------------------------------------------------------------------
namespace {

// The eq text of `disc == test` for the switch test chain. The caller has
// already checked that both sides lower to the same representable C++ type.
std::string switchCompare(const std::string& disc, const std::string& test) {
    return "(" + disc + " == " + test + ")";
}

// The "does it hold a value" test of an optional (`std::optional`) or of a
// flavored `Maybe` (the three-way nullable).
std::string optionalHasText(Shape shape, const std::string& text) {
    return shape == Shape::Optional ? text + ".has_value()" : text + ".hasValue()";
}

// The value an optional (`std::optional`) or a flavored `Maybe` holds.
std::string optionalValueText(Shape shape, const std::string& text) {
    return shape == Shape::Optional ? "*" + text : text + ".value()";
}

}  // namespace

// The comparison of a switch case test against the discriminant. A `switch`
// compares with `===` (JS): two different primitive kinds never match (D15), a
// union matches when it holds the test's alternative, and an optional matches
// when it holds the value. A test that cannot match the discriminant is dead
// code, but its expression is still evaluated (JS evaluates the case
// expressions in order, until one matches).
std::string Generator::switchCaseCompare(const std::string& disc,
                                         const CppInfo& discInfo,
                                         const std::string& test,
                                         const CppInfo& testInfo) {
    // The same representation: compare directly.
    if (discInfo.representable && testInfo.representable &&
        discInfo.cpp == testInfo.cpp) {
        return switchCompare(disc, test);
    }
    // A primitive union on either side: the held alternative must match.
    const bool lUnion = discInfo.shape == Shape::Union;
    const bool rUnion = testInfo.shape == Shape::Union;
    if (lUnion || rUnion) {
        needsUnion_ = true;
        const std::string uni = lUnion ? disc : test;
        const std::string other = lUnion ? test : disc;
        return "(::cp3::runtime::unions::strictEq(" + uni + ", " + other + "))";
    }
    // An optional (or a flavored `Maybe`) on either side: it matches only
    // when it holds a value, and the value must match.
    const bool lOpt =
        discInfo.shape == Shape::Optional || discInfo.shape == Shape::Maybe;
    const bool rOpt =
        testInfo.shape == Shape::Optional || testInfo.shape == Shape::Maybe;
    if (lOpt && rOpt) {
        return "((" + optionalHasText(discInfo.shape, disc) + ") && (" +
               optionalHasText(testInfo.shape, test) + ") && (" +
               optionalValueText(discInfo.shape, disc) + " == " +
               optionalValueText(testInfo.shape, test) + "))";
    }
    if (lOpt) {
        return "((" + optionalHasText(discInfo.shape, disc) + ") && (" +
               optionalValueText(discInfo.shape, disc) + " == " + test + "))";
    }
    if (rOpt) {
        return "((" + optionalHasText(testInfo.shape, test) + ") && (" + disc +
               " == " + optionalValueText(testInfo.shape, test) + "))";
    }
    // A number-backed enum member against a plain number: the underlying
    // value compares (JS parity, the same rule the `==` lowering uses). A
    // string-backed member never equals a number.
    if (discInfo.shape == Shape::Enum && testInfo.cpp == "double") {
        const auto it = enums_.find(discInfo.type.name);
        if (it == enums_.end() || !it->second.stringBacked) {
            return "((static_cast<double>(" + disc + ")) == " + test + ")";
        }
    }
    if (testInfo.shape == Shape::Enum && discInfo.cpp == "double") {
        const auto it = enums_.find(testInfo.type.name);
        if (it == enums_.end() || !it->second.stringBacked) {
            return "((" + disc + " == static_cast<double>(" + test + ")))";
        }
    }
    // A native number against a plain number: compare numerically.
    if ((discInfo.shape == Shape::Native &&
         (testInfo.shape == Shape::Native || testInfo.shape == Shape::Number)) ||
        (testInfo.shape == Shape::Native &&
         (discInfo.shape == Shape::Native || discInfo.shape == Shape::Number))) {
        return switchCompare(disc, test);
    }
    // Two different kinds: the test can never match, but it is still
    // evaluated (the comma operator keeps the order JS prescribes).
    return "(" + test + ", false)";
}

namespace {

using StringCaseBuckets = std::map<std::size_t, std::vector<std::size_t>>;

StringCaseBuckets bucketStringCases(const SwitchStatement& statement) {
    constexpr std::size_t minLiteralCases = 8;
    constexpr std::size_t minLengths = 4;
    constexpr std::size_t maxCasesPerLength = 4;
    if (statement.cases.size() < minLiteralCases) return {};

    StringCaseBuckets buckets;
    std::size_t literalCount = 0;
    for (std::size_t i = 0; i < statement.cases.size(); ++i) {
        const auto& entry = statement.cases[i];
        if (!entry || entry->isDefault || !entry->test) continue;
        if (entry->test->kind != NodeKind::StringLiteral) return {};
        const auto& literal = static_cast<const StringLiteral&>(*entry->test);
        // Preserve the ordinary literal construction for embedded NUL bytes.
        if (literal.value.find('\0') != std::string::npos) return {};
        auto& bucket = buckets[literal.value.size()];
        if (bucket.size() == maxCasesPerLength) return {};
        bucket.push_back(i);
        ++literalCount;
    }
    if (literalCount < minLiteralCases || buckets.size() < minLengths) return {};
    return buckets;
}

} // namespace

std::string Generator::emitSwitch(const SwitchStatement& s,
                                  const std::string& jsLabel, std::string& out,
                                  int indent) {
    if (intOn()) intFail();
    const std::string breakLabel = freshLabel("switch_end_");

    // A same-enum switch keeps the native C++ lowering; the frame still makes
    // `break`/`continue` obey the JS labels.
    if (s.discriminant &&
        effectiveType(*s.discriminant).kind == TypeKind::Enum) {
        pushFlowFrame(false, breakLabel, std::string(), jsLabel);
        const bool lowered = lowerEnumSwitch(s, out, indent);
        popFlowFrame();
        if (lowered) {
            line(out, indent, breakLabel + ": ;");
            return breakLabel;
        }
    }

    const std::string dispatchLabel = freshLabel("switch_dispatch_");
    const std::string sw = freshLabel("switch_value_");
    pushFlowFrame(false, breakLabel, std::string(), jsLabel);

    const std::string disc = s.discriminant ? expr(*s.discriminant) : "0.0";
    const CppInfo discInfo =
        s.discriminant ? info(*s.discriminant) : CppInfo{};
    const auto buckets = discInfo.shape == Shape::String
        ? bucketStringCases(s) : StringCaseBuckets{};
    // Literal comparisons cannot mutate a named value during dispatch. Keep
    // materializing other expressions, which may read from a temporary owner.
    const bool borrowDiscriminant = !buckets.empty() &&
        s.discriminant && s.discriminant->kind == NodeKind::Identifier;
    const std::string binding = borrowDiscriminant ? "const auto& " : "auto ";
    line(out, indent, binding + sw + " = " + disc + ";");
    line(out, indent, "goto " + dispatchLabel + ";");

    std::vector<std::string> caseLabels;
    std::size_t defaultIndex = static_cast<std::size_t>(-1);
    for (std::size_t i = 0; i < s.cases.size(); ++i) {
        caseLabels.push_back(freshLabel("switch_case_"));
    }
    for (std::size_t i = 0; i < s.cases.size(); ++i) {
        const SwitchCase* c = s.cases[i].get();
        if (!c) continue;
        if (c->isDefault || !c->test) defaultIndex = i;
        line(out, indent, caseLabels[i] + ": {");
        for (const auto& stmtPtr : c->statements) {
            if (stmtPtr) stmt(*stmtPtr, out, indent + 1);
        }
        line(out, indent, "}");
    }
    // Falling out of the last case block ends the switch; without this the
    // fall-through would reach `dispatch:` and re-enter the chain forever.
    line(out, indent, "goto " + breakLabel + ";");

    line(out, indent, dispatchLabel + ": {");
    if (buckets.empty()) {
        for (std::size_t i = 0; i < s.cases.size(); ++i) {
            const SwitchCase* c = s.cases[i].get();
            if (!c || c->isDefault || !c->test) continue;
            const CppInfo testInfo = info(*c->test);
            const std::string cond =
                switchCaseCompare(sw, discInfo, expr(*c->test), testInfo);
            line(out, indent + 1, "if (" + cond + ") goto " + caseLabels[i] + ";");
        }
    } else {
        line(out, indent + 1, "switch (" + sw + ".size()) {");
        for (const auto& [length, indices] : buckets) {
            line(out, indent + 2, "case " + std::to_string(length) + ":");
            for (const std::size_t i : indices) {
                const auto& literal = static_cast<const StringLiteral&>(*s.cases[i]->test);
                line(out, indent + 3, "if (" + sw + " == " + cppStringLiteral(literal.value) +
                    ") goto " + caseLabels[i] + ";");
            }
            line(out, indent + 3, "break;");
        }
        line(out, indent + 1, "}");
    }
    if (defaultIndex != static_cast<std::size_t>(-1)) {
        line(out, indent + 1, "goto " + caseLabels[defaultIndex] + ";");
    }
    line(out, indent + 1, "goto " + breakLabel + ";");
    line(out, indent, "}");
    popFlowFrame();
    line(out, indent, breakLabel + ": ;");
    return breakLabel;
}

// -----------------------------------------------------------------------------
// labels + break / continue
// -----------------------------------------------------------------------------
void Generator::emitLabeled(const LabeledStatement& l, std::string& out,
                            int indent) {
    if (!l.body) {
        line(out, indent, "/* empty labeled statement */");
        return;
    }
    switch (l.body->kind) {
        case NodeKind::WhileStatement:
            emitWhile(static_cast<const WhileStatement&>(*l.body), l.label, out,
                      indent);
            return;
        case NodeKind::DoWhileStatement:
            emitDoWhile(static_cast<const DoWhileStatement&>(*l.body), l.label,
                        out, indent);
            return;
        case NodeKind::ForStatement:
            emitFor(static_cast<const ForStatement&>(*l.body), l.label, out,
                    indent);
            return;
        case NodeKind::ForOfStatement:
            emitForOf(static_cast<const ForOfStatement&>(*l.body), l.label, out,
                      indent);
            return;
        case NodeKind::SwitchStatement:
            emitSwitch(static_cast<const SwitchStatement&>(*l.body), l.label,
                       out, indent);
            return;
        default: {
            const std::string endLabel = freshLabel("label_end_");
            labelStack_.push_back(
                LabelFrame{l.label, false, endLabel, std::string()});
            stmt(*l.body, out, indent);
            labelStack_.pop_back();
            line(out, indent, endLabel + ": ;");
            return;
        }
    }
}

void Generator::emitBreak(const BreakStatement& b, std::string& out,
                          int indent) {
    if (b.hasLabel) {
        for (auto it = labelStack_.rbegin(); it != labelStack_.rend(); ++it) {
            if (it->name == b.label) {
                line(out, indent, "goto " + it->breakLabel + ";");
                return;
            }
        }
        // Sema rejects an undefined label (CP3306); the codegen repeats the
        // diagnostic so the statement never lowers to a C++ `break` outside a
        // loop.
        reportCodegenError(b, diagcode::kUndefinedLabel,
                           "undefined label '" + b.label + "'");
        line(out, indent, "{ /* break to an undefined label */ }");
        return;
    }
    if (!flowStack_.empty()) {
        line(out, indent, "goto " + flowStack_.back().breakLabel + ";");
        return;
    }
    // Sema rejects this form (CP3502); the codegen repeats the diagnostic so
    // the statement never lowers to a C++ `break` outside a loop.
    reportCodegenError(b, diagcode::kBreakOutsideLoop,
                       "break outside of a loop or switch");
    line(out, indent, "{ /* break outside a loop or switch */ }");
}

void Generator::emitContinue(const ContinueStatement& c, std::string& out,
                             int indent) {
    if (c.hasLabel) {
        for (auto it = labelStack_.rbegin(); it != labelStack_.rend(); ++it) {
            if (it->name == c.label && it->isLoop) {
                line(out, indent, "goto " + it->continueLabel + ";");
                return;
            }
        }
        // Sema rejects both forms (an undefined label, and a label that does
        // not denote an iteration statement), so this only runs for a program
        // that reached codegen without the frontend diagnostic. The error is
        // reported here too, with the same wording, and the statement lowers
        // to a no-op: a C++ `continue` outside a loop would not compile.
        bool found = false;
        for (auto it = labelStack_.rbegin(); it != labelStack_.rend(); ++it) {
            if (it->name == c.label) {
                found = true;
                break;
            }
        }
        if (found) {
            reportCodegenError(
                c, diagcode::kContinueNonIterationLabel,
                "continue label '" + c.label +
                    "' does not denote an iteration statement");
        } else {
            reportCodegenError(c, diagcode::kUndefinedLabel,
                               "undefined label '" + c.label + "'");
        }
        line(out, indent, "{ /* continue outside an iteration statement */ }");
        return;
    }
    for (auto it = flowStack_.rbegin(); it != flowStack_.rend(); ++it) {
        if (it->isLoop) {
            line(out, indent, "goto " + it->continueLabel + ";");
            return;
        }
    }
    // Sema reports this form (CP3503); the codegen repeats the diagnostic so
    // the statement never lowers to a C++ `continue` outside a loop.
    reportCodegenError(c, diagcode::kContinueOutsideLoop,
                       "continue outside of a loop");
    line(out, indent, "{ /* continue outside of a loop */ }");
}

// -----------------------------------------------------------------------------
// the stmt() hook
// -----------------------------------------------------------------------------
// The statements this unit owns, reached before the ordinary arm table in
// stmt() (which keeps the if/block/declaration arms). Returns false for
// everything else so that table still runs.
bool Generator::emitControlDispatch(const Stmt& s, std::string& out,
                                    int indent) {
    switch (s.kind) {
        case NodeKind::WhileStatement:
            emitWhile(static_cast<const WhileStatement&>(s), std::string(), out,
                      indent);
            return true;
        case NodeKind::DoWhileStatement:
            emitDoWhile(static_cast<const DoWhileStatement&>(s), std::string(),
                        out, indent);
            return true;
        case NodeKind::ForStatement:
            emitFor(static_cast<const ForStatement&>(s), std::string(), out,
                    indent);
            return true;
        case NodeKind::ForOfStatement:
            emitForOf(static_cast<const ForOfStatement&>(s), std::string(), out,
                      indent);
            return true;
        case NodeKind::ForInStatement:
            emitForIn(static_cast<const ForInStatement&>(s), std::string(), out,
                      indent);
            return true;
        case NodeKind::SwitchStatement:
            emitSwitch(static_cast<const SwitchStatement&>(s), std::string(),
                       out, indent);
            return true;
        case NodeKind::LabeledStatement:
            emitLabeled(static_cast<const LabeledStatement&>(s), out, indent);
            return true;
        case NodeKind::BreakStatement:
            emitBreak(static_cast<const BreakStatement&>(s), out, indent);
            return true;
        case NodeKind::ContinueStatement:
            emitContinue(static_cast<const ContinueStatement&>(s), out, indent);
            return true;
        default:
            return false;
    }
}

}  // namespace cp3
