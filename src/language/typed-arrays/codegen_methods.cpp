// =============================================================================
// src/language/typed-arrays/codegen_methods.cpp - the JS-compat typed-array family
// (D69): the member, property and index surface.
//
// `fill` / `join` / `includes` on regular arrays and typed views, the typed
// method table (`subarray` / `slice` / `copyWithin` / `reverse` / `indexOf` /
// `includes` / `set`), the `DataView` `get*` / `set*` calls, the property reads
// (`length`, `byteLength`, `byteOffset`, `buffer`, `X.BYTES_PER_ELEMENT`) and
// the indexed reads / writes. The constructors and statics live in the sibling
// codegen.cpp.
// =============================================================================
#include "detail/generator/generator.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "cp3/host/native_types.hpp"
#include "cp3/host/native_bindings.hpp"
#include "detail/generator/family.h"
#include "detail/parallel/parallel.h"
#include "detail/generator/type_map.h"
#include "cp3/diag/diagnostic_codes.hpp"

namespace cp3 {

using namespace detail;

namespace {

// The element-type gate's diagnostic. An array whose element type has no C++
// spelling cannot be lowered - cp3 has no dynamic array (docs 09) - so the
// site reports the type error the array declaration sites report (CP3401),
// not a missing-feature skip: the program is ill-typed, and the fix is to
// name the element type.
std::string elementTypeMessage(const Type& elem, const std::string& what) {
    if (elem.isUnknown()) {
        return "cannot infer the element type of " + what + "; annotate the binding";
    }
    return "type mismatch: an array cannot hold elements of type '" +
           describe(elem) + "'";
}

// Only a direct comparison of the two inputs is guaranteed to read no
// shared cp3 state. General callbacks keep their usual calling-thread behavior.
std::optional<bool> directSortOrder(const ArrowFunction& arrow) {
    if (arrow.isAsync || !arrow.typeParams.empty() ||
        !arrow.expressionBody || !arrow.body || arrow.params.size() != 2 ||
        !arrow.params[0] || !arrow.params[1] ||
        arrow.body->kind != NodeKind::BinaryExpr) return std::nullopt;
    for (const auto& parameter : arrow.params) {
        if (parameter->defaultValue || parameter->isRef || parameter->optional ||
            parameter->isRest) return std::nullopt;
    }
    const auto& comparison = static_cast<const BinaryExpr&>(*arrow.body);
    if (comparison.op != BinaryOp::LessThan && comparison.op != BinaryOp::GreaterThan)
        return std::nullopt;
    const Identifier* first = asIdentifier(arrow.params[0]->name.get());
    const Identifier* second = asIdentifier(arrow.params[1]->name.get());
    const Identifier* left = asIdentifier(comparison.left.get());
    const Identifier* right = asIdentifier(comparison.right.get());
    if (!first || !second || !left || !right || first->name == second->name) {
        return std::nullopt;
    }
    const bool less = comparison.op == BinaryOp::LessThan;
    if (left->name == first->name && right->name == second->name) return less;
    if (left->name == second->name && right->name == first->name) return !less;
    return std::nullopt;
}

// Does a comparator-less `sort`/`toSorted` over `elem` elements order by the
// elements' text instead of their `<`? Scalar-comparable shapes (number,
// string, bool, a native integer, an enum - and a value union / nullish
// wrapper over those) keep the existing `ArraySortLess` default. Class,
// object, nested-array and typed-view elements have no meaningful `<` (a
// handle would compare by address), so JS's default applies as adapted:
// stringify each element with the cp3_ts console formatting and compare the
// texts. Tuples keep their lexicographic `std::tuple` `<`, as do the
// `$`-marker records whose C++ form is not a cp3 object value. A nullish
// wrapper unwraps to its single non-nullish member; several members keep
// the existing ordering.
bool sortsByText(const Type& elem) {
    const CppInfo ci = classify(elem);
    switch (ci.shape) {
        case Shape::Array:
        case Shape::ClassRef:
        case Shape::TypedArray:
            return true;
        case Shape::Object:
            return !isTupleType(elem) && elem.name != "$settled" &&
                   elem.name != "$withResolvers" && elem.name != "$mapEntry";
        case Shape::Optional:
        case Shape::Maybe: {
            const Type* inner = nullptr;
            for (const Type& part : elem.parts) {
                if (part.isNullish()) continue;
                if (inner != nullptr) return false;
                inner = &part;
            }
            return inner != nullptr && sortsByText(*inner);
        }
        default:
            return false;
    }
}

// The cp3 type label of an index receiver, for the not-indexable diagnostic:
// the class/enum name when the type has one, the kind's stable name
// otherwise ("number", "array", "object", ...).
std::string typeLabel(const Type& t) {
    if (!t.name.empty()) return t.name;
    return typeKindName(t.kind);
}

// Loop-snapshot sites (emit/control/control.cpp): the affine offset of an
// index expression from the proven counter binding, or nullopt when the
// shape is not `counter`, `counter + const` or `counter - const` with
// integral literals only. This mirrors the proof's shape test exactly; a
// site that does not reproduce it keeps the checked accessors.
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

bool snapshotContainsCounter(const Expr* e, const SemaResult& sema,
                             std::uint32_t counterBinding) {
    if (!e) return false;
    if (e->kind == NodeKind::Identifier) {
        const auto binding = sema.resolvedBindings.find(e->nodeId);
        return binding != sema.resolvedBindings.end() &&
               binding->second == counterBinding;
    }
    switch (e->kind) {
        case NodeKind::BinaryExpr: {
            const auto& b = static_cast<const BinaryExpr&>(*e);
            return snapshotContainsCounter(b.left.get(), sema, counterBinding) ||
                   snapshotContainsCounter(b.right.get(), sema, counterBinding);
        }
        case NodeKind::UnaryExpr: {
            const auto& u = static_cast<const UnaryExpr&>(*e);
            return snapshotContainsCounter(u.operand.get(), sema, counterBinding);
        }
        default:
            return false;
    }
}

// Base-subtree purity mirror (control.cpp snapshotBaseAdmitted): the mirror
// dispatch must never raw-fire on a base shape the proof rejected. A base
// is admissible only if it is built from literals, bound identifiers,
// negation, and `+`/`-`/`*` — any other node kind (call, index, member
// other than receiver `.length`, assignment, conditional, ...) rejects.
// The receiver binding is passed for the `.length` allowance.
bool snapshotBasePure(const Expr* e, const SemaResult& sema,
                      std::uint32_t receiverBinding) {
    if (!e) return false;
    switch (e->kind) {
        case NodeKind::NumberLiteral:
        case NodeKind::StringLiteral:
        case NodeKind::BoolLiteral:
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
        case NodeKind::Identifier:
            return true;
        case NodeKind::MemberExpr: {
            const auto& m = static_cast<const MemberExpr&>(*e);
            if (m.optional || m.property != "length" || !m.object ||
                m.object->kind != NodeKind::Identifier) {
                return false;
            }
            const auto binding =
                sema.resolvedBindings.find(m.object->nodeId);
            return binding != sema.resolvedBindings.end() &&
                   binding->second == receiverBinding;
        }
        case NodeKind::BinaryExpr: {
            const auto& b = static_cast<const BinaryExpr&>(*e);
            if (b.op != BinaryOp::Add && b.op != BinaryOp::Subtract &&
                b.op != BinaryOp::Multiply) {
                return false;
            }
            return snapshotBasePure(b.left.get(), sema, receiverBinding) &&
                   snapshotBasePure(b.right.get(), sema, receiverBinding);
        }
        case NodeKind::UnaryExpr: {
            const auto& u = static_cast<const UnaryExpr&>(*e);
            return u.op == UnaryOp::Negate && u.operand &&
                   snapshotBasePure(u.operand.get(), sema, receiverBinding);
        }
        default:
            return false;
    }
}

// Decomposition mirror of control.cpp's snapshotIndexForm: accepts
// `counter`, `counter ± const`, `const + counter`, and invariant-base forms
// `base + counter` / `counter + base` (additive consts may ride on the
// counter side), returning the counter offset plus the counter identifier
// node. Base purity (no calls, unwritten bindings) is the control-side
// proof's job; the mirror only needs the counter part, and rejects every
// shape the proof rejects (`counter*K`, `base-counter`, `counter-base`,
// counter twice) so a dispatch site can never raw-fire outside the proven
// range. The base itself is folded into the snapshot data pointer by
// control.cpp, so dispatch subscripts the counter part only.
std::optional<std::pair<std::int64_t, const Expr*>> snapshotDecomposeInner(
    const Expr* e, const SemaResult& sema, std::uint32_t counterBinding,
    std::uint32_t receiverBinding, bool& usedBase) {
    if (!e) return std::nullopt;
    if (e->kind == NodeKind::Identifier) {
        const auto binding = sema.resolvedBindings.find(e->nodeId);
        if (binding != sema.resolvedBindings.end() &&
            binding->second == counterBinding) {
            return std::pair<std::int64_t, const Expr*>{0, e};
        }
        return std::nullopt;
    }
    if (e->kind != NodeKind::BinaryExpr) return std::nullopt;
    const auto& binary = static_cast<const BinaryExpr&>(*e);
    if (binary.op == BinaryOp::Add) {
        // At most ONE invariant-base chunk is admitted (control's
        // snapshotIndexForm rejects a second): `usedBase` tracks whether
        // the decomposed side already consumed one, and a second pure
        // chunk must reject here exactly as the proof rejects it -
        // otherwise dispatch would silently drop the extra base.
        bool leftUsed = usedBase;
        if (const auto left = snapshotDecomposeInner(
                binary.left.get(), sema, counterBinding, receiverBinding,
                leftUsed)) {
            if (const auto right = snapshotConstInt(binary.right.get())) {
                usedBase = leftUsed;
                return std::pair<std::int64_t, const Expr*>{left->first + *right,
                                                            left->second};
            }
            // counter side + invariant base (base must be pure and must not
            // mention the counter — mirror of control-side base admission)
            if (!leftUsed &&
                !snapshotContainsCounter(binary.right.get(), sema,
                                         counterBinding) &&
                snapshotBasePure(binary.right.get(), sema, receiverBinding)) {
                usedBase = true;
                return left;
            }
        }
        bool rightUsed = usedBase;
        if (const auto right = snapshotDecomposeInner(
                binary.right.get(), sema, counterBinding, receiverBinding,
                rightUsed)) {
            if (const auto left = snapshotConstInt(binary.left.get())) {
                usedBase = rightUsed;
                return std::pair<std::int64_t, const Expr*>{right->first + *left,
                                                            right->second};
            }
            if (!rightUsed &&
                !snapshotContainsCounter(binary.left.get(), sema,
                                         counterBinding) &&
                snapshotBasePure(binary.left.get(), sema, receiverBinding)) {
                usedBase = true;
                return right;
            }
        }
        return std::nullopt;
    }
    if (binary.op == BinaryOp::Subtract) {
        bool leftUsed = usedBase;
        const auto left = snapshotDecomposeInner(
            binary.left.get(), sema, counterBinding, receiverBinding, leftUsed);
        const auto right = snapshotConstInt(binary.right.get());
        if (left && right) {
            usedBase = leftUsed;
            return std::pair<std::int64_t, const Expr*>{left->first - *right,
                                                        left->second};
        }
    }
    return std::nullopt;
}

std::optional<std::pair<std::int64_t, const Expr*>> snapshotDecompose(
    const Expr* e, const SemaResult& sema, std::uint32_t counterBinding,
    std::uint32_t receiverBinding) {
    bool usedBase = false;
    return snapshotDecomposeInner(e, sema, counterBinding, receiverBinding,
                                  usedBase);
}

// The active loop snapshot for this exact receiver binding + index shape, or
// nullptr: the receiver must be the plain identifier the snapshot was taken
// on (same sema binding - a shadowed name never matches), the access must
// not be optional, and the affine offset must lie inside the proven range.
const GeneratorState::ArraySnapshot* snapshotForSite(
    const SemaResult& sema,
    const std::unordered_map<std::uint32_t, GeneratorState::ArraySnapshot>&
        active,
    const Expr& receiver, const Expr& index, bool optional,
    std::int64_t* offsetOut = nullptr, const Expr** counterOut = nullptr) {
    if (optional || receiver.kind != NodeKind::Identifier) return nullptr;
    const auto binding = sema.resolvedBindings.find(receiver.nodeId);
    if (binding == sema.resolvedBindings.end()) return nullptr;
    const auto activeIt = active.find(binding->second);
    if (activeIt == active.end()) return nullptr;
    const GeneratorState::ArraySnapshot& snap = activeIt->second;
    if (!snap.hasSecondCounter) {
        const auto decomposed = snapshotDecompose(
            &index, sema, snap.counterBinding, binding->second);
        if (!decomposed || decomposed->first < snap.minOffset ||
            decomposed->first > snap.maxOffset) {
            return nullptr;
        }
        if (offsetOut) *offsetOut = decomposed->first;
        if (counterOut) *counterOut = decomposed->second;
        return &snap;
    }
    // Reverse dual-counter dispatch: try the primary counter first,
    // then the second counter. On EITHER attempt, when a second
    // counter is registered, both guards must hold: the index must not
    // mention the OTHER counter, and the decomposition must have
    // consumed no invariant base (a reverse plan folds no base into
    // its pointer, so a base-form site raw-firing on the counter part
    // alone would read the wrong element). First success wins; any
    // other shape keeps the checked accessors.
    const auto tryCounter = [&sema, &index, &snap,
                             receiverBinding = binding->second](
                                std::uint32_t counterBinding,
                                std::uint32_t otherBinding,
                                std::int64_t lo, std::int64_t hi,
                                std::int64_t& offsetWinner,
                                const Expr*& counterWinner) {
        if (snapshotContainsCounter(&index, sema, otherBinding)) {
            return false;
        }
        bool usedBase = false;
        const auto decomposed = snapshotDecomposeInner(
            &index, sema, counterBinding, receiverBinding, usedBase);
        if (!decomposed || usedBase || decomposed->first < lo ||
            decomposed->first > hi) {
            return false;
        }
        offsetWinner = decomposed->first;
        counterWinner = decomposed->second;
        return true;
    };
    std::int64_t winnerOffset = 0;
    const Expr* winnerCounter = nullptr;
    if (!tryCounter(snap.counterBinding, snap.counterBinding2,
                    snap.minOffset, snap.maxOffset, winnerOffset,
                    winnerCounter) &&
        !tryCounter(snap.counterBinding2, snap.counterBinding,
                    snap.minOffset2, snap.maxOffset2, winnerOffset,
                    winnerCounter)) {
        return nullptr;
    }
    if (offsetOut) *offsetOut = winnerOffset;
    if (counterOut) *counterOut = winnerCounter;
    return &snap;
}

// String loop-snapshot dispatch mirror (control.cpp plans): plain
// `counter ± const` only - invariant-base forms reject here even though the
// array mirror above accepts them, because no base is folded into a string
// snapshot's data pointer.
std::optional<std::pair<std::int64_t, const Expr*>> stringSnapPlainDecompose(
    const Expr* e, const SemaResult& sema, std::uint32_t counterBinding) {
    if (!e) return std::nullopt;
    if (e->kind == NodeKind::Identifier) {
        const auto binding = sema.resolvedBindings.find(e->nodeId);
        if (binding != sema.resolvedBindings.end() &&
            binding->second == counterBinding) {
            return std::pair<std::int64_t, const Expr*>{0, e};
        }
        return std::nullopt;
    }
    if (e->kind != NodeKind::BinaryExpr) return std::nullopt;
    const auto& binary = static_cast<const BinaryExpr&>(*e);
    if (binary.op == BinaryOp::Add) {
        if (const auto left =
                stringSnapPlainDecompose(binary.left.get(), sema, counterBinding)) {
            if (const auto k = snapshotConstInt(binary.right.get())) {
                return std::pair<std::int64_t, const Expr*>{left->first + *k,
                                                            left->second};
            }
        }
        if (const auto right = stringSnapPlainDecompose(binary.right.get(),
                                                         sema, counterBinding)) {
            if (const auto k = snapshotConstInt(binary.left.get())) {
                return std::pair<std::int64_t, const Expr*>{right->first + *k,
                                                            right->second};
            }
        }
        return std::nullopt;
    }
    if (binary.op == BinaryOp::Subtract) {
        if (const auto left =
                stringSnapPlainDecompose(binary.left.get(), sema, counterBinding)) {
            if (const auto k = snapshotConstInt(binary.right.get())) {
                return std::pair<std::int64_t, const Expr*>{left->first - *k,
                                                            left->second};
            }
        }
    }
    return std::nullopt;
}

std::optional<std::string> stringSnapshotKeyOfTyped(const SemaResult& sema,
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
    const auto binding = sema.resolvedBindings.find(current->nodeId);
    if (binding == sema.resolvedBindings.end()) return std::nullopt;
    std::string key = std::to_string(binding->second);
    for (auto it = path.rbegin(); it != path.rend(); ++it) {
        key += ".";
        key += *it;
    }
    return key;
}

// DP rolling-rows dispatch (#30): decomposition mirror of the plan
// proof in escape_analysis.cpp. An index decomposes as
// `Add(Mul(row, W), col)` (either Mul order, W the plan's binding);
// rowKind is 0 (row == outer), 1 (row == outer - 1) or 2 (post-read
// literal row == outerBoundValue - 1). The dispatch fires only for
// IndexExpr node ids the plan classified (nest sites while the plan's
// context is active, post-reads once the init loop was emitted shrunk),
// never under checked-int mode, and always through the checked
// accessors on the shrunk 2*W buffer - the column range proof is the
// plan's obligation (see escape_analysis.cpp).
struct RollingSiteInfo {
    int rowKind = -1;
    const Expr* col = nullptr;
    const GeneratorState::RollingPlan* plan = nullptr;
};

std::optional<RollingSiteInfo> rollingSiteFor(
    const SemaResult& sema,
    const std::unordered_map<std::uint32_t, GeneratorState::RollingPlan>&
        plans,
    const std::vector<const GeneratorState::RollingPlan*>& active,
    const std::unordered_set<std::uint32_t>& shrunk,
    const IndexExpr& ix, bool intOnNow) {
    if (intOnNow || ix.optional || !ix.object || !ix.index ||
        ix.object->kind != NodeKind::Identifier) {
        return std::nullopt;
    }
    const auto binding = sema.resolvedBindings.find(ix.object->nodeId);
    if (binding == sema.resolvedBindings.end()) return std::nullopt;
    const auto planIt = plans.find(binding->second);
    if (planIt == plans.end()) return std::nullopt;
    const GeneratorState::RollingPlan& plan = planIt->second;
    const bool isNest = plan.nestIndexNodes.count(ix.nodeId) != 0;
    const bool isPost = plan.postReadNodes.count(ix.nodeId) != 0;
    if (!isNest && !isPost) return std::nullopt;
    if (isNest) {
        bool live = false;
        for (const GeneratorState::RollingPlan* activePlan : active) {
            if (activePlan == &plan) live = true;
        }
        if (!live) return std::nullopt;
    } else if (shrunk.count(binding->second) == 0) {
        return std::nullopt;
    }
    const auto outerBinding =
        plan.outerId != nullptr
            ? sema.resolvedBindings.find(plan.outerId->nodeId)
            : sema.resolvedBindings.end();
    const Expr& index = *ix.index;
    if (index.kind != NodeKind::BinaryExpr) return std::nullopt;
    const auto& add = static_cast<const BinaryExpr&>(index);
    if (add.op != BinaryOp::Add) return std::nullopt;
    const Expr* sides[2] = {add.left.get(), add.right.get()};
    for (int side = 0; side < 2; ++side) {
        const Expr* mulExpr = sides[side];
        if (mulExpr == nullptr || mulExpr->kind != NodeKind::BinaryExpr) {
            continue;
        }
        const auto& mul = static_cast<const BinaryExpr&>(*mulExpr);
        if (mul.op != BinaryOp::Multiply) continue;
        const Expr* rowSides[2] = {mul.left.get(), mul.right.get()};
        for (int r = 0; r < 2; ++r) {
            const Expr* wCandidate = rowSides[r];
            if (wCandidate == nullptr ||
                wCandidate->kind != NodeKind::Identifier) {
                continue;
            }
            const auto wBinding =
                sema.resolvedBindings.find(wCandidate->nodeId);
            if (wBinding == sema.resolvedBindings.end() ||
                wBinding->second != plan.wBinding) {
                continue;
            }
            const Expr* rowExpr = rowSides[1 - r];
            int rowKind = -1;
            if (rowExpr != nullptr &&
                rowExpr->kind == NodeKind::Identifier &&
                outerBinding != sema.resolvedBindings.end()) {
                const auto rowBinding =
                    sema.resolvedBindings.find(rowExpr->nodeId);
                if (rowBinding != sema.resolvedBindings.end() &&
                    rowBinding->second == outerBinding->second) {
                    rowKind = 0;
                }
            } else if (rowExpr != nullptr &&
                       rowExpr->kind == NodeKind::BinaryExpr &&
                       outerBinding != sema.resolvedBindings.end()) {
                const auto& sub = static_cast<const BinaryExpr&>(*rowExpr);
                const Expr* subLeft = sub.left.get();
                if (sub.op == BinaryOp::Subtract && subLeft != nullptr &&
                    subLeft->kind == NodeKind::Identifier &&
                    snapshotConstInt(sub.right.get()).value_or(-2) == 1) {
                    const auto rowBinding =
                        sema.resolvedBindings.find(subLeft->nodeId);
                    if (rowBinding != sema.resolvedBindings.end() &&
                        rowBinding->second == outerBinding->second) {
                        rowKind = 1;
                    }
                }
            }
            if (rowKind < 0 && isPost && rowExpr != nullptr) {
                if (snapshotConstInt(rowExpr).value_or(-2) ==
                    plan.outerBoundValue - 1) {
                    rowKind = 2;
                }
            }
            if (rowKind < 0) continue;
            if (isNest && rowKind == 2) continue;
            if (isPost && rowKind != 2) continue;
            if (sides[1 - side] == nullptr) return std::nullopt;
            return RollingSiteInfo{rowKind, sides[1 - side], &plan};
        }
    }
    return std::nullopt;
}

}  // namespace

// =============================================================================
// Methods
// =============================================================================
// `arr.fill(value, start?, end?)`: in place, returning the receiver. On a
// regular array the element type is the *call's* (an `Array(n)` receiver is
// fixed by the fill, `Array(3).fill("x")`).
std::string Generator::arrayFillCallText(const CallExpr& c, const MemberExpr& m,
                                         const Type& recv) {
    if (recv.kind == TypeKind::Array) {
        const Type result = effectiveType(c);
        const Type elem = result.kind == TypeKind::Array ? arrayElemOf(result)
                                                         : arrayElemOf(recv);
        CppInfo ec;
        if (!arrayElementInfo(elem, ec)) {
            reportTypeError(c, elementTypeMessage(elem, "a fill"));
            return "0.0";
        }
        needsTypedArray_ = true;
        std::string out = "::cp3::runtime::arrayFill<" + ec.cpp + ">(" +
                          familyReceiverText(*m.object, elem, c);
        // The fill value is an element (emit it against the element type,
        // like a push value); `start`/`end` are index operands and take
        // no expectation (see indexOperandText).
        for (std::size_t i = 0; i < c.arguments.size(); ++i) {
            const auto& arg = c.arguments[i];
            out += ", ";
            if (!arg) {
                out += "0.0";
                continue;
            }
            const std::optional<Type> savedExpected = expected_;
            if (i == 0) {
                expected_ = elem;
            } else {
                expected_.reset();
            }
            out += expr(*arg);
            expected_ = savedExpected;
        }
        return out + ")";
    }
    const char* tag =
        recv.kind == TypeKind::Class ? familyTag(recv.name) : nullptr;
    if (tag == nullptr) return std::string();
    needsTypedArray_ = true;
    std::string out = "::cp3::runtime::typedArrayFill<::cp3::runtime::" +
                      std::string(tag) + ">(" + expr(*m.object);
    for (const auto& arg : c.arguments) {
        out += ", ";
        out += arg ? expr(*arg) : "0.0";
    }
    return out + ")";
}

// `arr.join(sep)` on a regular array (sema pins the separator as required
// there; the typed surface alone allows the no-argument form).
std::string Generator::arrayJoinCallText(const CallExpr& c, const MemberExpr& m,
                                         const Type& recv) {
    if (m.property != "join" || recv.kind != TypeKind::Array) {
        return std::string();
    }
    CppInfo ec;
    if (!arrayElementInfo(arrayElemOf(recv), ec)) {
        reportTypeError(c, elementTypeMessage(arrayElemOf(recv), "a join"));
        return "0.0";
    }
    needsTypedArray_ = true;
    const std::string recvText =
        familyReceiverText(*m.object, arrayElemOf(recv), c);
    // The separator is a plain string operand, never the caller's
    // expected slot (see indexOperandText): clear any outer expectation
    // while emitting it.
    std::string sep = "std::string(\",\")";
    if (!c.arguments.empty() && c.arguments.front()) {
        const std::optional<Type> savedExpected = expected_;
        expected_.reset();
        sep = expr(*c.arguments.front());
        expected_ = savedExpected;
    }
    return "::cp3::runtime::arrayJoin<" + ec.cpp + ">(" + recvText + ", " + sep +
           ")";
}

std::string Generator::arraySortCallText(const CallExpr& c, const MemberExpr& m,
                                         const Type& recv) {
    const Type elem = arrayElemOf(recv);
    CppInfo ec;
    if (!arrayElementInfo(elem, ec)) {
        reportTypeError(c, elementTypeMessage(elem, "a sort"));
        return "0.0";
    }
    needsArraySort_ = true;
    const Expr* comparator = c.arguments.empty() ? nullptr : c.arguments.front().get();
    // An explicit `undefined` comparator is the no-comparator form (JS).
    const bool noComparator =
        comparator == nullptr ||
        comparator->kind == NodeKind::UndefinedLiteral;
    const auto* arrow = comparator && comparator->kind == NodeKind::ArrowFunction
                            ? static_cast<const ArrowFunction*>(comparator)
                            : nullptr;
    const auto ascending = arrow ? directSortOrder(*arrow) : std::nullopt;
    const bool parallel = m.property == "parallelSort" &&
                          (noComparator || ascending.has_value());
    needsArrayParallelSort_ |= parallel;
    // Only indistinguishable integer ties may use an unstable numeric backend.
    // A user predicate must still observe the original stable comparison path.
    const bool integerOrder = (ascending.has_value() || (noComparator && !sortsByText(elem))) &&
        isNativeInteger(elem) && (ec.cpp == "std::int32_t" || ec.cpp == "std::uint32_t" ||
                                  ec.cpp == "std::int64_t" || ec.cpp == "std::uint64_t");
    const char* name = parallel ? "arrayParallelSort" :
                       integerOrder ? (m.property == "toSorted" ? "arrayToSortedIntegers" : "arraySortIntegers") :
                       m.property == "toSorted" ? "arrayToSorted" : "arraySort";
    std::string out = "::cp3::runtime::" + std::string(name) + "<" + ec.cpp +
                      ">(" + familyReceiverText(*m.object, elem, c);
    if (ascending.has_value() && isNativeInteger(elem)) {
        if (!*ascending) out += ", std::greater<" + ec.cpp + ">{}";
    } else if (!noComparator) {
        out += ", ";
        out += arrow ? emitArrow(*arrow, {ec.cpp, ec.cpp}) : expr(*comparator);
    } else if (sortsByText(elem)) {
        // JS's comparator-less default stringifies the elements. The
        // predicate is spelled at the call site so `cp3_ts` resolves through
        // the generated unit's own formatting overloads (the per-class
        // overload for a class with `toString`, the Ref/object helper for
        // one without - "[object Object]" - and the array/typed-view
        // helpers), the same lookup `console.log(element)` uses. Ties keep
        // input order (the sort is stable). `arrayParallelSort` forwards
        // non-scalar element types to `arraySort` on the calling thread, so
        // the predicate never runs on a worker for these shapes.
        needsTypedArray_ = true;
        out += ", [](const " + ec.cpp + "& cp3_a, const " + ec.cpp +
               "& cp3_b) { return cp3_ts(cp3_a) < cp3_ts(cp3_b); }";
    }
    return out + ")";
}

// `arr.includes(value, from?)` (docs/language-spec/09-arrays-strings.md): the
// SameValueZero search over the elements. The regular-array emitter owns this
// method (including the optional fromIndex); this family hook keeps the
// element-type gate for a receiver that emitter did not lower.
std::string Generator::arrayIncludesCallText(const CallExpr& c,
                                             const MemberExpr& m,
                                             const Type& recv) {
    if (m.property != "includes" || recv.kind != TypeKind::Array) {
        return std::string();
    }
    if (c.arguments.empty() || c.arguments.size() > 2) {
        reportUnsupported(c, diagcode::kArityMismatch,
                          "arity mismatch: includes() expects 1 or 2 arguments, "
                          "got " +
                              std::to_string(c.arguments.size()));
        return "0.0";
    }
    if (!c.arguments.front()) {
        reportUnsupported(c, diagcode::kTypeMismatch,
                          "type mismatch: includes() needs a value to search "
                          "for");
        return "0.0";
    }
    CppInfo ec;
    if (!arrayElementInfo(arrayElemOf(recv), ec)) {
        reportTypeError(c, elementTypeMessage(arrayElemOf(recv), "an includes"));
        return "0.0";
    }
    needsTypedArray_ = true;
    std::string out = "::cp3::runtime::arrayIncludes<" + ec.cpp + ">(" +
                      familyReceiverText(*m.object, arrayElemOf(recv), c) +
                      ", " + expr(*c.arguments.front());
    if (c.arguments.size() > 1) {
        out += ", ";
        out += c.arguments[1] ? expr(*c.arguments[1]) : "0.0";
    }
    return out + ")";
}

// The typed-view method table; `set` dispatches on the source kind.
std::string Generator::typedMethodCallText(const CallExpr& c,
                                           const MemberExpr& m,
                                           const char* tag) {
    const std::string t = "::cp3::runtime::" + std::string(tag);
    const std::string recv = expr(*m.object);
    const std::string& prop = m.property;
    if (prop == "set") {
        if (c.arguments.empty() || !c.arguments.front()) return std::string();
        const Shape src = info(*c.arguments.front()).shape;
        const char* fn = src == Shape::TypedArray ? "typedArraySetFrom"
                         : src == Shape::Array  ? "typedArraySetFromArray"
                                                : nullptr;
        if (fn == nullptr) return std::string();
        needsTypedArray_ = true;
        std::string out = "::cp3::runtime::" + std::string(fn) + "<" + t + ">(" +
                          recv + ", " + expr(*c.arguments.front());
        for (std::size_t i = 1; i < c.arguments.size(); ++i) {
            out += ", ";
            out += c.arguments[i] ? expr(*c.arguments[i]) : "0.0";
        }
        return out + ")";
    }
    const char* fn = nullptr;
    if (prop == "subarray") fn = "typedArraySubarray";
    else if (prop == "slice") fn = "typedArraySlice";
    else if (prop == "copyWithin") fn = "typedArrayCopyWithin";
    else if (prop == "reverse") fn = "typedArrayReverse";
    else if (prop == "at") fn = "typedArrayAt";
    else if (prop == "indexOf") fn = "typedArrayIndexOf";
    else if (prop == "includes") fn = "typedArrayIncludes";
    else if (prop == "join") fn = "typedArrayJoin";
    if (fn == nullptr) return std::string();
    needsTypedArray_ = true;
    std::string out = "::cp3::runtime::" + std::string(fn) + "<" + t + ">(" +
                      recv;
    // Relative-index parameters keep the runtime's `double` JS semantics
    // (truncate/NaN/negative-from-end): a Rust/C++ project's signed-index
    // argument converts there; a TypeScript project's `number` already is
    // that `double`. No cast is emitted (a cast would lose the JS rules).
    for (const auto& arg : c.arguments) {
        out += ", ";
        out += arg ? expr(*arg) : "0.0";
    }
    out += ")";
    // `indexOf` returns the exact signed-index width; a TypeScript project
    // keeps `number`, so the read widens there.
    return out;
}

// The DataView `get*`/`set*` surface; the runtime keeps the big-endian
// default (only an explicit `true` flips it).
std::string Generator::dataViewCallText(const CallExpr& c, const MemberExpr& m) {
    const auto fastRead = fastDataViewReads_.find(c.nodeId);
    if (fastRead != fastDataViewReads_.end()) {
        const auto active = activeFastDataViews_.find(fastRead->second.receiver);
        if (active != activeFastDataViews_.end() &&
            m.property == (fastRead->second.float64 ? "getFloat64" : "getUint8") &&
            fastRead->second.offset) {
            const std::string address = active->second +
                " + static_cast<std::size_t>(" + expr(*fastRead->second.offset) + ")";
            if (!fastRead->second.float64) {
                return "*reinterpret_cast<const std::uint8_t*>(" + address + ")";
            }
            return "([&]() { double cp3_fast_value; std::memcpy(&cp3_fast_value, " +
                   address + ", sizeof(cp3_fast_value)); return cp3_fast_value; }())";
        }
    }
    static const char* const kWidths[] = {"Uint8", "Int8",  "Uint16", "Int16",
                                          "Uint32", "Int32", "Float32",
                                          "Float64"};
    const std::string& prop = m.property;
    const bool isGet = prop.compare(0, 3, "get") == 0;
    const bool isSet = prop.compare(0, 3, "set") == 0;
    if (!isGet && !isSet) return std::string();
    const std::string width = prop.substr(3);
    bool known = false;
    for (const char* w : kWidths) {
        if (width == w) known = true;
    }
    if (!known) return std::string();
    needsTypedArray_ = true;
    std::string out = "::cp3::runtime::dv" +
                      std::string(isGet ? "Get" : "Set") + width + "(" +
                      expr(*m.object);
    for (const auto& arg : c.arguments) {
        out += ", ";
        out += arg ? expr(*arg) : "0.0";
    }
    return out + ")";
}

// The family member-call dispatcher: `Array.of/from`, the array methods, the
// typed-view methods, the buffer `.slice` and the DataView surface.
std::string Generator::emitFamilyMemberCall(const CallExpr& c,
                                            const MemberExpr& m) {
    if (!m.object) return std::string();
    if (m.object->kind == NodeKind::Identifier &&
        static_cast<const Identifier&>(*m.object).name == "Array" &&
        !lookup("Array")) {
        return arrayStaticCallText(c, m.property);
    }
    const Type recvRaw = effectiveType(*m.object);
    const Type recv = stripNullish(recvRaw);
    if (m.property == "fill") return arrayFillCallText(c, m, recv);
    if (recv.kind == TypeKind::Array) {
        if (m.property == "join") return arrayJoinCallText(c, m, recv);
        if (m.property == "sort" || m.property == "parallelSort" || m.property == "toSorted")
            return arraySortCallText(c, m, recv);
        if (m.property == "includes") return arrayIncludesCallText(c, m, recv);
    }
    if (recv.kind == TypeKind::Class) {
        if (const char* tag = familyTag(recv.name)) {
            return typedMethodCallText(c, m, tag);
        }
        if (recv.name == "ArrayBuffer" || recv.name == "SharedArrayBuffer") {
            if (m.property != "slice") return std::string();
            needsTypedArray_ = true;
            std::string out =
                "::cp3::runtime::arrayBufferSlice(" + expr(*m.object);
            for (const auto& arg : c.arguments) {
                out += ", ";
                out += arg ? expr(*arg) : "0.0";
            }
            return out + ")";
        }
        if (recv.name == "DataView") return dataViewCallText(c, m);
    }
    return std::string();
}

// Property reads: `.length`, `.byteLength`, `.byteOffset`, `.buffer` and the
// static `X.BYTES_PER_ELEMENT`.
std::string Generator::emitFamilyMember(const MemberExpr& m) {
    if (!m.object) return std::string();
    if (m.object->kind == NodeKind::Identifier) {
        const std::string name = static_cast<const Identifier&>(*m.object).name;
        if (m.property == "BYTES_PER_ELEMENT" && !lookup(name)) {
            const FamilyClass* fc = familyClass(name);
            if (fc != nullptr && fc->bytes > 0) {
                needsTypedArray_ = true;
                // The std count width; a TypeScript project keeps `number`.
                return std::to_string(fc->bytes);
            }
        }
    }
    const Type recvRaw = effectiveType(*m.object);
    const Type recv = stripNullish(recvRaw);
    bool nullableStorage = recvRaw.isUnion() || recvRaw.isNullable();
    if (!nullableStorage && m.object->kind == NodeKind::Identifier) {
        const auto& idNode = static_cast<const Identifier&>(*m.object);
        if (const auto binding = lookup(idNode.name);
            binding && (binding->type.isNullable() || binding->type.isUnion())) {
            const CppInfo bi = classify(binding->type);
            nullableStorage =
                bi.shape == Shape::Optional || bi.shape == Shape::Maybe;
        }
    }
    const std::string recvText =
        nullableStorage ? "(" + expr(*m.object) + ").value()"
                        : expr(*m.object);
    if (m.property == "length") {
        if (isParallelRunType(recv)) {
            // A `$parallelRun` result is a fixed-extent `std::array` (the
            // runtime sized it from the callable count); `.length` is its
            // extent, exactly like an ordinary array's.
            needsTypedArray_ = true;
            return "static_cast<double>((" + expr(*m.object) + ").size())";
        }
        if (recv.kind == TypeKind::Array) {
            needsTypedArray_ = true;
            const std::string length = "(" + recvText + ")->size()";
            return true
                ? length : "static_cast<double>(" + length + ")";
        }
        if (recv.kind == TypeKind::Class && familyTag(recv.name) != nullptr) {
            needsTypedArray_ = true;
            // The exact std length width (`usize`/`size_t`); a TypeScript
            // project keeps `number`, so the read widens there. (The
            // regular-array and parallel-run branches above stay `double`:
            // their typing is not this family's.)
            const std::string read =
                "((" + expr(*m.object) + ")->length)";
            return read;
        }
        return std::string();
    }
    if (recv.kind != TypeKind::Class) return std::string();
    const bool isView = familyTag(recv.name) != nullptr;
    const bool isBuffer =
        recv.name == "ArrayBuffer" || recv.name == "SharedArrayBuffer";
    const bool isDataView = recv.name == "DataView";
    // The exact std length/index widths; a TypeScript project widens here.
    auto readWidth = [this](const std::string& read) {
        return read;
    };
    if (m.property == "byteLength") {
        if (isView || isBuffer) {
            needsTypedArray_ = true;
            return readWidth("((" + expr(*m.object) + ")->byteLength())");
        }
        if (isDataView) {
            needsTypedArray_ = true;
            return readWidth("((" + expr(*m.object) + ")->byteLength)");
        }
        return std::string();
    }
    if (m.property == "byteOffset") {
        if (isView || isDataView) {
            needsTypedArray_ = true;
            return readWidth("((" + expr(*m.object) + ")->byteOffset)");
        }
        return std::string();
    }
    if (m.property == "buffer") {
        if (isView || isDataView) {
            needsTypedArray_ = true;
            return "(" + expr(*m.object) + ")->buffer";
        }
    }
    return std::string();
}

// The index operand of a family read/write. A number-backed enum member is
// its underlying number (spec 04); a string-backed enum, or an enum whose
// declaration is missing from this unit, reports instead of emitting an
// operand C++ cannot convert.
std::string Generator::indexOperandText(const Expr& index) {
    const CppInfo ci = info(index);
    // The index operand is its own slot (a number; the string-key twin is
    // the Record/Map read in expr.cpp): the caller's `expected_` describes
    // the indexed value - e.g. the element union a declaration initializer
    // (`const v = values[3]`) or a union-typed call argument sets for the
    // whole read - never the index. `expected_` applies to the immediate
    // literal only, so clear it while emitting the operand (and restore it
    // for the read around it); otherwise a literal index wraps in the
    // element variant (`arrayAt<E>(values, E(in_place_type<...>, 3))`)
    // and no longer converts to the index parameter. Every index read and
    // write funnels through here, so this one clear covers them all.
    const std::optional<Type> savedExpected = expected_;
    expected_.reset();
    std::string text;
    if (ci.shape != Shape::Enum) {
        text = expr(index);
    } else {
        const auto found = enums_.find(ci.type.name);
        if (found == enums_.end()) {
            // The enum's declaration is not in this unit (a top-level enum, an
            // imported one and a function-local one are all collected), so the
            // member has no C++ spelling: the operand is a type error, not a
            // missing feature.
            reportTypeError(index, "type mismatch: the enum '" + ci.type.name +
                                       "' is not declared in this unit");
            text = "0.0";
        } else if (found->second.stringBacked) {
            // A string-backed enum member has no numeric value: its C++ spelling
            // is an ordinal, so it cannot be an index operand. The decision of
            // 2026-10-19 says the read reports instead of emitting a
            // non-convertible operand - and a report is a type error, not a
            // missing feature.
            reportTypeError(index,
                            "type mismatch: a string-backed enum member cannot be "
                            "used as an array index");
            text = "0.0";
        } else {
            text = "static_cast<double>(" + expr(index) + ")";
        }
    }
    expected_ = savedExpected;
    return text;
}

// `a[i]`: sema published `number` when the literal index was proved in range
// (checked read), `number | undefined` otherwise (`std::optional`).
std::string Generator::emitFamilyIndexRead(const IndexExpr& ix) {
    if (!ix.object || !ix.index) return std::string();
    Type ot = effectiveType(*ix.object);
    if (isNativePointerType(ot)) {
        return "(" + expr(*ix.object) + ").read(" + indexOperandText(*ix.index) + ")";
    }
    if (ot.isLiteral()) ot = ot.literalBaseType();
    const std::string idxText = indexOperandText(*ix.index);
    if (isParallelRunType(ot)) {
        // The `parallel.run` result: a fixed-extent `std::array` (the runtime
        // sized it from the callable count), so the index is a raw subscript.
        return "(" + expr(*ix.object) + ")[static_cast<std::size_t>(" + idxText +
               ")]";
    }
    // A tuple's constant index read (`p[1]` -> `std::get<1>(p)`); "" otherwise.
    if (std::string tuple = emitGenericIndexRead(ix); !tuple.empty()) {
        return tuple;
    }
    if (ot.kind == TypeKind::Class && ot.name == "Buffer") {
        // A std/data Buffer byte read (`buf[i]`): the byte value, or NaN out
        // of range (the runtime helper owns the rule).
        needsBuffer_ = true;
        return "::cp3::runtime::buffer::byteAt(" + expr(*ix.object) + ", " +
               idxText + ")";
    }
    if (ot.kind == TypeKind::Class) {
        const char* tag = familyTag(ot.name);
        if (tag == nullptr) return std::string();
        needsTypedArray_ = true;
        const std::string t = "::cp3::runtime::" + std::string(tag);
        const std::string recv = expr(*ix.object);
        if (info(ix).shape == Shape::Optional) {
            return "::cp3::runtime::typedArrayAtBracket<" + t + ">(" + recv + ", " +
                   idxText + ")";
        }
        return "::cp3::runtime::typedArrayAtChecked<" + t + ">(" + recv + ", " +
               idxText + ")";
    }
    if (ot.kind == TypeKind::Array) {
        CppInfo ec;
        if (!arrayElementInfo(arrayElemOf(ot), ec)) {
            reportTypeError(ix, elementTypeMessage(arrayElemOf(ot),
                                                   "an element read"));
            return "0.0";
        }
        needsTypedArray_ = true;
        if (isStackValueArray(*ix.object)) {
            // A stack value array snapshots like an ordinary array when a
            // proven entry exists (control.cpp, later lane): the raw slot
            // holds the VALUE element (valueArrayElementCpp), not the
            // `ec.cpp` handle spelling, so the gated arm casts to the
            // value type and falls back to today's deduced `arrayAt`.
            // No entry (today: the planner registers none for these
            // receivers) falls through to the byte-identical checked read.
            std::int64_t snapOffset = 0;
            const Expr* snapCounter = nullptr;
            if (const GeneratorState::ArraySnapshot* snap = snapshotForSite(
                    sema_, activeArraySnapshots_, *ix.object, *ix.index,
                    ix.optional, &snapOffset, &snapCounter)) {
                const auto binding = valueArrayBindingId(*ix.object);
                const std::string valueCpp =
                    binding ? valueArrayElementCpp(arrayElemOf(ot), *binding)
                            : std::string();
                if (!valueCpp.empty()) {
                    // Same counter-part spelling as the ordinary arm below:
                    // the snapshot pointer already includes any base.
                    std::string counterPart = expr(*snapCounter);
                    if (snapOffset > 0) {
                        counterPart = "(" + counterPart + " + " +
                                      std::to_string(snapOffset) + ")";
                    } else if (snapOffset < 0) {
                        counterPart = "(" + counterPart + " - " +
                                      std::to_string(-snapOffset) + ")";
                    }
                    const std::string raw = snap->data +
                        "[static_cast<std::size_t>(" + counterPart + ")]";
                    if (snap->gate.empty() || snap->versioned) return "(" + raw + ")";
                    return "(" + snap->gate + " ? static_cast<const " + valueCpp +
                           "&>(" + raw + ") : ::cp3::runtime::arrayAt(" +
                           expr(*ix.object) + ", " + idxText + "))";
                }
            }
            return "::cp3::runtime::arrayAt(" + expr(*ix.object) + ", " + idxText + ")";
        }
        // A proven private byte array (support/core/narrow_arrays.cpp):
        // storage is Array<std::uint8_t>, so the read widens back to the
        // cp3 element type. The loop-snapshot fast path below returns the
        // raw slot in the original element type and must not serve a
        // narrowed receiver (control.cpp must likewise skip it when
        // planning snapshots; see the report to the main agent).
        const bool narrowedRead =
            !intOn() && ix.object->kind == NodeKind::Identifier &&
            [&]() {
                const auto& id = static_cast<const Identifier&>(*ix.object);
                const auto binding = sema_.resolvedBindings.find(id.nodeId);
                return binding != sema_.resolvedBindings.end() &&
                       narrowU8ArrayDecls_.count(binding->second) != 0;
            }();
        if (narrowedRead) {
            return "static_cast<" + ec.cpp +
                   ">(::cp3::runtime::arrayAt<std::uint8_t>(" +
                   expr(*ix.object) + ", " + idxText + "))";
        }
        // DP rolling-rows dispatch (#30), BEFORE the snapshot check:
        // a classified nest/post site on a proven plan rewrites to
        // `((row & 1) * W + col)` through the checked accessor on the
        // shrunk buffer (outer proven >= 1, so `& 1` is the parity).
        if (!intOn()) {
            if (const auto site = rollingSiteFor(
                    sema_, rollingPlans_, activeRollingPlans_,
                    rollingShrunkBindings_, ix, intOn())) {
                const std::string outerText = expr(*site->plan->outerId);
                const std::string wText = expr(*site->plan->wId);
                const std::string colText =
                    indexOperandText(*site->col);
                const std::string parity =
                    site->rowKind == 0
                        ? "(static_cast<std::int64_t>(" + outerText +
                              ") & 1)"
                        : "((static_cast<std::int64_t>(" + outerText +
                              ") - 1) & 1)";
                const std::string rollingIdx =
                    "(" + parity + " * static_cast<std::int64_t>(" +
                    wText + ") + static_cast<std::int64_t>(" + colText +
                    "))";
                return "::cp3::runtime::arrayAt<" + ec.cpp + ">(" +
                       expr(*ix.object) + ", " + rollingIdx + ")";
            }
        }
        // A proven loop snapshot (control.cpp): the raw element pointer,
        // gated on the entry flag when the counter start was not proven in
        // the loop header, so a negative/fractional start keeps the checked
        // (D99) read bit-for-bit. Non-matching shapes keep `arrayAt`.
        {
            std::int64_t snapOffset = 0;
            const Expr* snapCounter = nullptr;
            if (const GeneratorState::ArraySnapshot* snap = snapshotForSite(
                    sema_, activeArraySnapshots_, *ix.object, *ix.index,
                    ix.optional, &snapOffset, &snapCounter)) {
                // The snapshot pointer already includes any invariant base
                // (control.cpp folds it in), so subscript the counter part
                // only: `counterText` ± proven offset.
                std::string counterPart = expr(*snapCounter);
                if (snapOffset > 0) {
                    counterPart = "(" + counterPart + " + " +
                                  std::to_string(snapOffset) + ")";
                } else if (snapOffset < 0) {
                    counterPart = "(" + counterPart + " - " +
                                  std::to_string(-snapOffset) + ")";
                }
                const std::string raw = snap->data +
                    "[static_cast<std::size_t>(" + counterPart + ")]";
                if (snap->gate.empty() || snap->versioned) return "(" + raw + ")";
                return "(" + snap->gate + " ? static_cast<const " + ec.cpp +
                       "&>(" + raw + ") : ::cp3::runtime::arrayAt<" + ec.cpp +
                       ">(" + expr(*ix.object) + ", " + idxText + "))";
            }
        }
        // Match the resolved builtin, not a user object's field named argv.
        // The const vector overload keeps the same negative-index and panic
        // rules without making a mutable copy of every command-line argument.
        auto receiver = expr(*ix.object);
        if (receiver == "::cp3::runtime::process::argv()") {
            receiver = "::cp3::runtime::process::argvForRead()";
        }
        return "::cp3::runtime::arrayAt<" + ec.cpp + ">(" + receiver +
               ", " + idxText + ")";
    }
    if (ot.kind == TypeKind::String) {
        // Bracket indexing presents a UTF-8 byte as a number in both modes.
        // Keep the widening here so numeric expressions use double arithmetic.
        needsString_ = true;
        // A proven string loop snapshot (control.cpp): the raw data read,
        // gated on the entry flag; a false gate keeps the checked `byteAt`
        // (D99 wrap-around included) bit-for-bit.
        if (const auto key = stringSnapshotKeyOfTyped(sema_, *ix.object)) {
            const auto snap = activeStringSnapshots_.find(*key);
            if (snap != activeStringSnapshots_.end()) {
                if (const auto decomposed = stringSnapPlainDecompose(
                        ix.index.get(), sema_, snap->second.counterBinding);
                    decomposed && decomposed->first >= snap->second.minOffset &&
                    decomposed->first <= snap->second.maxOffset) {
                    std::string counterPart = expr(*decomposed->second);
                    if (decomposed->first > 0) {
                        counterPart += " + " + std::to_string(decomposed->first);
                    } else if (decomposed->first < 0) {
                        counterPart += " - " + std::to_string(-decomposed->first);
                    }
                    const std::string raw =
                        "static_cast<double>(static_cast<unsigned char>(" +
                        snap->second.data +
                        "[static_cast<std::size_t>(" + counterPart + ")]))";
                    if (snap->second.gate.empty() || snap->second.versioned) return raw;
                    return "(" + snap->second.gate + " ? " + raw +
                           " : static_cast<double>(::cp3::runtime::strings::byteAt(" +
                           expr(*ix.object) + ", " + idxText + ")))";
                }
            }
        }
        const std::string read = "::cp3::runtime::strings::byteAt(" +
                                 expr(*ix.object) + ", " + idxText + ")";
        return "static_cast<double>(" + read + ")";
    }
    return std::string();
}

// The `IndexExpr` dispatch (expr.cpp): the family read when the receiver is
// one, otherwise the type error for a receiver with no index operation.
std::string Generator::emitIndexExpr(const IndexExpr& ix) {
    std::string value = emitFamilyIndexRead(ix);
    if (!value.empty()) return value;
    Type recv = ix.object ? effectiveType(*ix.object) : Type::unknown();
    if (recv.isLiteral()) recv = recv.literalBaseType();
    if (recv.isError()) {
        // Sema already reported the ill-typed receiver; a second diagnostic
        // for the same expression would only duplicate it.
        return "0.0";
    }
    if (recv.isUnknown()) {
        // Sema reports this form with CP3414 (an unknown receiver has no
        // index operation), so the codegen fallback carries the same code.
        reportUnsupported(ix, diagcode::kUnknownType,
                          "cannot index into type 'unknown'");
        return "0.0";
    }
    // The receiver carries no index operation at all (a class instance, a
    // `Map`/`Set`, a namespace object): the read is a program error, not a
    // missing feature, so it gets the not-indexable diagnostic.
    reportCodegenError(ix, diagcode::kNotIndexable,
                       "value of type '" + typeLabel(recv) +
                           "' is not indexable (an index read is defined on "
                           "arrays, strings and typed arrays)");
    return "0.0";
}

// `a[i] = v`: a typed write ignores an out-of-range index (JS); a cp3 array
// write is bounds-checked.
std::string Generator::emitFamilyIndexWrite(const AssignmentExpr& a) {
    if (!a.target || a.target->kind != NodeKind::IndexExpr ||
        a.op != AssignOp::Assign || !a.value) {
        return std::string();
    }
    const auto& ix = static_cast<const IndexExpr&>(*a.target);
    return familyIndexWriteText(ix, expr(*a.value));
}

// The element write of a family index target, with the assigned value
// already spelled (the `for...of` loop stores the element it bound).
std::string Generator::familyIndexWriteText(const IndexExpr& ix,
                                            const std::string& value) {
    if (!ix.object || !ix.index) return std::string();
    Type ot = effectiveType(*ix.object);
    if (isNativePointerType(ot)) {
        return "(" + expr(*ix.object) + ").write(" + indexOperandText(*ix.index) + ", " + value + ")";
    }
    if (ot.isLiteral()) ot = ot.literalBaseType();
    const std::string idxText = indexOperandText(*ix.index);
    if (isParallelRunType(ot)) {
        // A `parallel.run` result element write: `std::array` subscript.
        return "((" + expr(*ix.object) + ")[static_cast<std::size_t>(" + idxText +
               ")] = " + value + ")";
    }
    if (ot.kind == TypeKind::Class && ot.name == "Buffer") {
        // A std/data Buffer byte write (`buf[i] = v`): stores the truncated
        // byte in range, ignored out of range (Node-style).
        needsBuffer_ = true;
        return "::cp3::runtime::buffer::bufferIndexWrite(" + expr(*ix.object) +
               ", " + idxText + ", " + value + ")";
    }
    if (ot.kind == TypeKind::Class) {
        const char* tag = familyTag(ot.name);
        if (tag == nullptr) return std::string();
        needsTypedArray_ = true;
        const auto* receiver = ix.object->kind == NodeKind::Identifier
            ? &static_cast<const Identifier&>(*ix.object) : nullptr;
        const auto binding = receiver
            ? sema_.resolvedBindings.find(receiver->nodeId)
            : sema_.resolvedBindings.end();
        const auto fast = fastTypedArrayWriteSites_.find(ix.nodeId);
        if (receiver && binding != sema_.resolvedBindings.end() &&
            fast != fastTypedArrayWriteSites_.end() &&
            fast->second.receiverBinding == binding->second) {
            const auto active = activeFastTypedArrays_.find(binding->second);
            if (active != activeFastTypedArrays_.end() &&
                fast->second.width != 0 && fast->second.index) {
                return "([&]() { const auto cp3_idx = (" +
                       expr(*fast->second.index) +
                       "); const double cp3_rhs = static_cast<double>(" +
                       value +
                       "); const auto cp3_fast_stored = " +
                       "::cp3::runtime::" + fast->second.tag +
                       "::write(cp3_rhs); std::memcpy(" + active->second +
                       " + (static_cast<std::size_t>(cp3_idx) * " +
                       std::to_string(fast->second.width) +
                       "), &cp3_fast_stored, sizeof(cp3_fast_stored)); "
                       "return cp3_rhs; }())";
            }
        }
        // `typedArrayWriteAt` returns void; an assignment expression used
        // as a value needs the RHS number back (JS semantics), evaluated
        // exactly once.
        return "([&]() { const auto cp3_idx = (" + idxText +
               "); const double cp3_tv = static_cast<double>(" + value +
               "); ::cp3::runtime::typedArrayWriteAt<::cp3::runtime::" +
               std::string(tag) + ">(" + expr(*ix.object) + ", cp3_idx" +
               ", cp3_tv); return cp3_tv; }())";
    }
    if (ot.kind == TypeKind::Array) {
        CppInfo ec;
        if (!arrayElementInfo(arrayElemOf(ot), ec)) {
            reportTypeError(ix, elementTypeMessage(arrayElemOf(ot),
                                                   "an element write"));
            return "0.0";
        }
        needsTypedArray_ = true;
        // A proven private byte array (support/core/narrow_arrays.cpp):
        // the store narrows checked (traps, never truncates) and the
        // assignment expression yields the widened stored element, like
        // the checked `arrayWriteAtValue` form below. The loop-snapshot
        // fast path must not serve a narrowed receiver (see the read arm).
        if (!intOn() && ix.object->kind == NodeKind::Identifier) {
            const auto& recvId = static_cast<const Identifier&>(*ix.object);
            const auto binding = sema_.resolvedBindings.find(recvId.nodeId);
            if (binding != sema_.resolvedBindings.end() &&
                narrowU8ArrayDecls_.count(binding->second) != 0) {
                return "static_cast<" + ec.cpp +
                       ">(::cp3::runtime::arrayWriteAtValue<std::uint8_t>(" +
                       expr(*ix.object) + ", " + idxText +
                       ", ::cp3::runtime::checked::narrow<std::uint8_t>(" +
                       value + ", \"u8\")))";
            }
        }
        // DP rolling-rows dispatch (#30), BEFORE the snapshot check:
        // see the read twin in emitFamilyIndexRead.
        if (!intOn()) {
            if (const auto site = rollingSiteFor(
                    sema_, rollingPlans_, activeRollingPlans_,
                    rollingShrunkBindings_, ix, intOn())) {
                const std::string outerText = expr(*site->plan->outerId);
                const std::string wText = expr(*site->plan->wId);
                const std::string colText =
                    indexOperandText(*site->col);
                const std::string parity =
                    site->rowKind == 0
                        ? "(static_cast<std::int64_t>(" + outerText +
                              ") & 1)"
                        : "((static_cast<std::int64_t>(" + outerText +
                              ") - 1) & 1)";
                const std::string rollingIdx =
                    "(" + parity + " * static_cast<std::int64_t>(" +
                    wText + ") + static_cast<std::int64_t>(" + colText +
                    "))";
                return "::cp3::runtime::arrayWriteAtValue<" + ec.cpp +
                       ">(" + expr(*ix.object) + ", " + rollingIdx +
                       ", " + value + ")";
            }
        }
        // A proven loop snapshot (control.cpp): the raw element store. The
        // proof rejected every non-matching write to this receiver, so a
        // site that reaches the snapshot here is in range by construction;
        // the gated form keeps the checked write (and its panic) when the
        // while-loop entry flag says the counter start was not proven.
        // `arrayWriteAt` returns void, so the gated form must still yield
        // the assignment expression's value: both branches return
        // `const E&` - the just-stored element through the raw pointer, or
        // the checked `arrayAt` read after the checked write (the gate
        // branch's unchecked read would be UB exactly where the gate is
        // false).
        {
            std::int64_t snapOffset = 0;
            const Expr* snapCounter = nullptr;
            if (const GeneratorState::ArraySnapshot* snap = snapshotForSite(
                    sema_, activeArraySnapshots_, *ix.object, *ix.index,
                    ix.optional, &snapOffset, &snapCounter)) {
            std::string counterPart = expr(*snapCounter);
            if (snapOffset > 0) {
                counterPart = "(" + counterPart + " + " +
                              std::to_string(snapOffset) + ")";
            } else if (snapOffset < 0) {
                counterPart = "(" + counterPart + " - " +
                              std::to_string(-snapOffset) + ")";
            }
            const std::string raw = snap->data +
                "[static_cast<std::size_t>(" + counterPart + ")]";
            if (snap->gate.empty() || snap->versioned) return "(" + raw + " = " + value + ")";
            return "([&]() -> decltype(auto) { if (" + snap->gate +
                   ") { return static_cast<const " + ec.cpp + "&>(" + raw +
                   " = " + value +
                   "); } return static_cast<const " + ec.cpp + "&>(" +
                   "::cp3::runtime::arrayWriteAtValue<" + ec.cpp + ">(" +
                   expr(*ix.object) + ", " + idxText + ", " + value +
                   ")); }())";
            }
        }
        return "::cp3::runtime::arrayWriteAtValue<" + ec.cpp + ">(" +
               expr(*ix.object) + ", " + idxText + ", " + value + ")";
    }
    return std::string();
}

}  // namespace cp3
