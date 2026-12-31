// =============================================================================
// src/sema/src/checks/stmt_check.cpp - statement checking, control flow, return
// analysis.
//
// Owns the statement passes: block/scope walk (`checkStmts`), the statement
// dispatch (`visitStmt` + `visitExecStmt` / `visitDeclStmt`), condition
// checking, loop/switch/return/try analysis, `typeof` narrowing, and
// `analyzeFunctionBody` return analysis. The `allPathsReturn` /
// `switchCannotFallThrough` flow helpers live in flow_check.cpp; declarations
// are built in declarations.cpp (STYLE.md §8).
// =============================================================================
#include "detail/analyzer.h"
#include "detail/parallel_children.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_types.hpp"
#include "native_callback_flow.h"

namespace cp3 {

// =============================================================================
// Block walk + statement dispatch
// =============================================================================
void Analyzer::checkStmts(StmtList& body) {
    // Type declarations are hoisted first so that function signatures and
    // other annotations can refer to types declared later in the block. The
    // placeholder pass runs ahead of that: bodies resolve in source order,
    // so every sibling's *name* must be registered before the first body.
    for (auto& s : body) {
        if (s) placeholderTypeDecl(*s);
    }
    for (auto& s : body) {
        if (s && s->kind == NodeKind::ImportDeclaration) {
            registerSharedMemoryImportTypes(static_cast<const ImportDeclaration&>(*s));
            registerMessagingImportTypes(static_cast<const ImportDeclaration&>(*s));
        }
    }
    for (auto& s : body) {
        if (s) hoistType(*s);
    }
    for (auto& s : body) {
        if (!s) continue;
        if (s->kind == NodeKind::ExportDeclaration) {
            auto& e = static_cast<ExportDeclaration&>(*s);
            if (e.declaration && e.declaration->kind == NodeKind::FunctionDeclaration) {
                hoistFunction(static_cast<FunctionDeclaration&>(*e.declaration));
            }
            continue;
        }
        if (s->kind == NodeKind::FunctionDeclaration) {
            hoistFunction(static_cast<FunctionDeclaration&>(*s));
        }
    }
    // Class member tables resolve before bodies run so `this`, member access
    // and `new` see the full surface (class_check.cpp).
    resolveClasses(body);
    // `var` names are visible (as `undefined`) before their declaration.
    hoistVars(body);
    for (auto& s : body) {
        if (s) visitStmt(*s);
    }
    if (options_.nativeBindings.empty()) return;
    const detail::CallbackFlow ownership(out_);
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (!body[i] || body[i]->kind != NodeKind::VariableDeclaration) continue;
        for (const auto& decl : static_cast<const VariableDeclaration&>(*body[i]).declarations) {
            if (!decl || !ownership.registered(decl->init.get())) continue;
            if (!ownership.settled(body, i, decl->nodeId)) {
                report(diagcode::kNativeArgumentType, decl->span,
                       "native callback lifetime is unknown: call .release() after C stops using it "
                       "on every path, or return the registration to transfer ownership");
            }
        }
    }
}

void Analyzer::visitStmt(Stmt& s) {
    switch (s.kind) {
        case NodeKind::EmptyStatement:
        case NodeKind::expressionstatement:
        case NodeKind::BlockStatement:
        case NodeKind::VariableDeclaration:
        case NodeKind::FunctionDeclaration:
        case NodeKind::IfStatement:
        case NodeKind::WhileStatement:
        case NodeKind::DoWhileStatement:
        case NodeKind::ForStatement:
        case NodeKind::ForOfStatement:
        case NodeKind::ForInStatement:
        case NodeKind::SwitchStatement:
        case NodeKind::BreakStatement:
        case NodeKind::ContinueStatement:
        case NodeKind::ReturnStatement:
        case NodeKind::ThrowStatement:
        case NodeKind::TryStatement:
        case NodeKind::LabeledStatement:
            visitExecStmt(s);
            return;
        case NodeKind::ClassDeclaration:
        case NodeKind::EnumDeclaration:
        case NodeKind::TypeAliasDeclaration:
        case NodeKind::InterfaceDeclaration:
        case NodeKind::ImportDeclaration:
        case NodeKind::ExportDeclaration:
            visitDeclStmt(s);
            return;
        default:
            return;
    }
}

void Analyzer::visitExecStmt(Stmt& s) {
    switch (s.kind) {
        case NodeKind::EmptyStatement:
            return;
        case NodeKind::expressionstatement: {
            auto& es = static_cast<expressionstatement&>(s);
            if (es.expression) inferExpr(*es.expression);
            if (detail::CallbackFlow(out_).registered(es.expression.get())) {
                report(diagcode::kNativeArgumentType, es.span,
                       "discarded native callback registration: save the result and call .release() "
                       "after the library stops using the callback");
            }
            return;
        }
        case NodeKind::BlockStatement: {
            auto& bs = static_cast<BlockStatement&>(s);
            pushScope();
            checkStmts(bs.body);
            popScope();
            return;
        }
        case NodeKind::VariableDeclaration:
            declareVariableDeclaration(static_cast<VariableDeclaration&>(s));
            return;
        case NodeKind::FunctionDeclaration: {
            auto& fn = static_cast<FunctionDeclaration&>(s);
            if (declaredFns_.count(fn.nodeId) == 0) hoistFunction(fn);
            analyzeFunctionBody(fn);
            return;
        }
        case NodeKind::IfStatement:
            analyzeIf(static_cast<IfStatement&>(s));
            return;
        case NodeKind::WhileStatement:
            analyzeWhile(static_cast<WhileStatement&>(s));
            return;
        case NodeKind::DoWhileStatement:
            analyzeDoWhile(static_cast<DoWhileStatement&>(s));
            return;
        case NodeKind::ForStatement:
            analyzeFor(static_cast<ForStatement&>(s));
            return;
        case NodeKind::ForOfStatement:
            analyzeForOf(static_cast<ForOfStatement&>(s));
            return;
        case NodeKind::ForInStatement:
            analyzeForIn(static_cast<ForInStatement&>(s));
            return;
        case NodeKind::SwitchStatement:
            analyzeSwitch(static_cast<SwitchStatement&>(s));
            return;
        case NodeKind::BreakStatement:
            visitBreak(static_cast<BreakStatement&>(s));
            return;
        case NodeKind::ContinueStatement:
            visitContinue(static_cast<ContinueStatement&>(s));
            return;
        case NodeKind::ReturnStatement:
            analyzeReturn(static_cast<ReturnStatement&>(s));
            return;
        case NodeKind::ThrowStatement: {
            auto& t = static_cast<ThrowStatement&>(s);
            if (t.argument) {
                const Type thrown = inferExpr(*t.argument);
                if (!thrown.isError() && !isErrorType(thrown)) {
                    report(
                        diagcode::kThrowNonError, t.span,
                        "TypeScript allows throwing any value, but CP3 only "
                        "allows Error objects (Error or a subclass). CP3 "
                        "rejects throwing '" +
                            pretty(thrown) +
                            "' because a catch binds one static Error handle: "
                            "there is no runtime metadata or hidden boxing in "
                            "the native output. Construct an Error (or a "
                            "subclass) and throw that instead.");
                }
            }
            return;
        }
        case NodeKind::TryStatement:
            analyzeTry(static_cast<TryStatement&>(s));
            return;
        case NodeKind::LabeledStatement:
            visitLabeled(static_cast<LabeledStatement&>(s));
            return;
        default:
            return;
    }
}

// =============================================================================
// Control-flow statement helpers (the declaration statements - visitDeclStmt
// and its handlers - live in declarations.cpp).
// =============================================================================

// The control-flow context a function body starts in (see analyzer.h): the
// body sees no loop, no switch and no label of the enclosing function, so a
// `break`/`continue` inside it is judged against its own function only.
Analyzer::FunctionContext Analyzer::enterFunctionBody() {
    FunctionContext saved;
    saved.loop = loopDepth_;
    saved.switchCount = switchDepth_;
    saved.labels = labels_;
    saved.iterationLabels = iterationLabels_;
    loopDepth_ = 0;
    switchDepth_ = 0;
    labels_.clear();
    iterationLabels_.clear();
    // Slice A: record this body's own scope index (callers push the
    // parameter scope before entering). Lookups resolving below it are
    // captures of outer bindings (scopes.cpp); paired pop is in
    // leaveFunctionBody below. Every function-body walk (declarations,
    // arrows, class methods/ctors/accessors) enters through here.
    funcScopeBases_.push_back(scopes_.empty() ? 0 : scopes_.size() - 1);
    return saved;
}

void Analyzer::leaveFunctionBody(const FunctionContext& saved) {
    if (!funcScopeBases_.empty()) funcScopeBases_.pop_back();
    loopDepth_ = saved.loop;
    switchDepth_ = saved.switchCount;
    labels_ = saved.labels;
    iterationLabels_ = saved.iterationLabels;
}

// A statement a `continue` may target: the iteration statements (the loops).
// A label on a block or a switch may only be broken out of.
static bool isIterationStatement(const Stmt* s) {
    if (s == nullptr) return false;
    switch (s->kind) {
        case NodeKind::WhileStatement:
        case NodeKind::DoWhileStatement:
        case NodeKind::ForStatement:
        case NodeKind::ForOfStatement:
        case NodeKind::ForInStatement:
            return true;
        default:
            return false;
    }
}

void Analyzer::visitBreak(BreakStatement& b) {
    if (b.hasLabel) {
        if (!hasLabel(b.label)) {
            report(diagcode::kUndefinedLabel, b.span,
                   "undefined label '" + b.label + "'");
        }
    } else if (loopDepth_ == 0 && switchDepth_ == 0) {
        report(diagcode::kBreakOutsideLoop, b.span,
               "break outside of a loop or switch");
    }
}

void Analyzer::visitContinue(ContinueStatement& c) {
    if (c.hasLabel) {
        if (!hasLabel(c.label)) {
            report(diagcode::kUndefinedLabel, c.span,
                   "undefined label '" + c.label + "'");
        } else if (!hasIterationLabel(c.label)) {
            // JS: a `continue` needs an iteration statement; a label on a
            // block or a switch may only be broken out of.
            report(diagcode::kContinueNonIterationLabel, c.span,
                   "continue label '" + c.label +
                       "' does not denote an iteration statement");
        }
    } else if (loopDepth_ == 0) {
        report(diagcode::kContinueOutsideLoop, c.span,
               "continue outside of a loop");
    }
}

void Analyzer::visitLabeled(LabeledStatement& l) {
    labels_.push_back(l.label);
    const bool iteration = isIterationStatement(l.body.get());
    if (iteration) iterationLabels_.push_back(l.label);
    if (l.body) visitStmt(*l.body);
    if (iteration) iterationLabels_.pop_back();
    labels_.pop_back();
}

// =============================================================================
// Conditions + labels
// =============================================================================
// v0.3.0 §3.4: a condition must be a boolean in BOTH modes. A void condition
// keeps CP3415; a numeric (or any other non-boolean, non-nullish) condition is
// CP3809, the banned-JavaScript-syntax diagnostic. `!`, `&&` and `||` operands
// keep JS truthiness and never reach here.
void Analyzer::checkCondition(const Type& t, const SourceSpan& span) {
    if (t.isVoid()) {
        report(diagcode::kInvalidCondition, span,
               "invalid condition: a void expression is not a valid condition");
        return;
    }
    if (t.isBoolean()) return;
    if (t.isError() || t.isUnknown() || isAmbientType(t) ||
        t.kind == TypeKind::TypeParam) {
        return;  // not concrete: no second, cascading error
    }
    if (t.isNullish()) return;  // `if (x)` where x may be null: not numeric
    if (t.isNullable() || t.isUnion()) {
        // A union condition is a boolean only when every non-nullish member
        // is boolean; a numeric member makes it a numeric condition. A union
        // with a nullish member keeps JS truthiness (`if (x)` where x may be
        // null is the nullable guard, not a numeric condition).
        bool hasNullish = false;
        for (const Type& part : t.parts) {
            if (part.isNullish()) hasNullish = true;
        }
        if (hasNullish) return;
        for (const Type& part : t.parts) {
            if (part.isBoolean()) continue;
            if (isNumberish(part) || isNativeType(part)) {
                report(diagcode::kNumericConditionBanned, span,
                       "a condition must be a boolean; a numeric condition is "
                       "banned JavaScript syntax - write `if (x > 0)` instead "
                       "of `if (x)`.");
                return;
            }
        }
        return;
    }
    if (isNumberish(t) || isNativeType(t)) {
        report(diagcode::kNumericConditionBanned, span,
               "a condition must be a boolean; a numeric condition is banned "
               "JavaScript syntax - write `if (x > 0)` instead of `if (x)`.");
    }
}

bool Analyzer::hasLabel(const std::string& label) const {
    for (const std::string& l : labels_) {
        if (l == label) return true;
    }
    return false;
}

// A label that names an iteration statement: the only labels a `continue` may
// target.
bool Analyzer::hasIterationLabel(const std::string& label) const {
    for (const std::string& l : iterationLabels_) {
        if (l == label) return true;
    }
    return false;
}

// =============================================================================
// Control flow
// =============================================================================
static Type stripNullishType(const Type& t) {
    if (t.isNullable() && !t.parts.empty()) return t.parts.front();
    if (t.isUnion()) {
        std::vector<Type> nn;
        for (const Type& m : t.parts) if (!m.isNullish()) nn.push_back(m);
        if (!nn.empty())
            return nn.size() == 1 ? nn.front() : Type::unionOf(nn);
    }
    return t;
}

// The member set a `typeof` guard partitions: a Union contributes its
// parts, a Nullable its inner type plus both nullish flavors (the same
// expansion `selectUnionByTypeof` applies). Recursing lets a nested
// Union/Nullable member contribute its own members.
static void appendTypeofUnionMembers(const Type& t,
                                     std::vector<Type>& out) {
    if (t.isUnion()) {
        for (const Type& part : t.parts) {
            appendTypeofUnionMembers(part, out);
        }
    } else if (t.isNullable()) {
        if (!t.parts.empty()) appendTypeofUnionMembers(t.parts.front(), out);
        out.push_back(Type::nullType());
        out.push_back(Type::undefined());
    } else {
        out.push_back(t);
    }
}

// True when every member of the narrowed view `view` is a member of the
// declared type: a single view equals a declared part, a union view's
// parts are all declared parts, and a Nullable view's inner type and
// nullish flavors are all declared parts.
static bool typeofViewIsSubsetOfDeclared(const Type& view,
                                         const Type& declared) {
    std::vector<Type> declaredMembers;
    appendTypeofUnionMembers(declared, declaredMembers);
    std::vector<Type> viewMembers;
    appendTypeofUnionMembers(view, viewMembers);
    if (viewMembers.empty()) return false;
    for (const Type& m : viewMembers) {
        bool found = false;
        for (const Type& dm : declaredMembers) {
            if (m == dm) {
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    return true;
}

void Analyzer::collectCondNarrowings(Expr& cond, bool condTrue,
                                     std::vector<ConditionNarrowing>& out) {
    if (cond.kind == NodeKind::LogicalExpr) {
        auto& le = static_cast<LogicalExpr&>(cond);
        if (le.op == LogicalOp::And) {
            if (condTrue) {
                if (le.left) collectCondNarrowings(*le.left, true, out);
                if (le.right) collectCondNarrowings(*le.right, true, out);
            }
            return;
        }
        if (le.op == LogicalOp::Or) {
            if (!condTrue) {
                if (le.left) collectCondNarrowings(*le.left, false, out);
                if (le.right) collectCondNarrowings(*le.right, false, out);
            }
            return;
        }
        return;
    }
    // `if (!n)`: `!` flips truthiness, so a guard on an optional value narrows
    // both branches. Equivalent to recursing on the operand with `condTrue`
    // flipped.
    if (cond.kind == NodeKind::UnaryExpr) {
        auto& ue = static_cast<UnaryExpr&>(cond);
        if (ue.op == UnaryOp::Not && ue.operand) {
            collectCondNarrowings(*ue.operand, !condTrue, out);
            return;
        }
    }
    // Truthiness: `if (n)` / `if (n.next)` narrows to non-null.
    if (cond.kind == NodeKind::Identifier ||
        cond.kind == NodeKind::MemberExpr) {
        Type nonNull = stripNullishType(typeOfExpr(cond));
        if (!nonNull.isUnknown() && !nonNull.isError() && !nonNull.isNullish()) {
            ConditionNarrowing cn;
            cn.type = nonNull;
            cn.nullish = Type::nullType();
            cn.negated = true;
            if (cond.kind == NodeKind::Identifier) {
                cn.isMember = false;
                cn.name = static_cast<Identifier&>(cond).name;
            } else {
                cn.isMember = true;
                cn.memberKey = memberKeyFor(cond);
            }
            // Truthiness false-branch sees the nullish flavor.
            if (!condTrue) cn.type = cn.nullish;
            out.push_back(cn);
        }
        return;
    }
    // `if (bus.isValidEventName(x))` — the checked identifier narrows to the
    // union of the map's declared event keys in the true branch (v0.2.4).
    if (cond.kind == NodeKind::CallExpr) {
        if (const auto narrow = detectEventNameNarrowing(cond)) {
            ConditionNarrowing cn;
            cn.isMember = false;
            cn.name = narrow->name;
            cn.type = narrow->type;
            cn.nullish = Type::string();
            cn.negated = false;
            // The false branch keeps the plain string.
            if (!condTrue) cn.type = Type::string();
            out.push_back(cn);
            return;
        }
    }
    std::string name;
    Type type;
    bool negated = false;
    std::string kind;
    if (detectTypeofNarrowing(cond, name, type, negated, kind)) {
        ConditionNarrowing cn;
        cn.isMember = false;
        cn.name = name;
        cn.type = type;
        cn.nullish = type;
        cn.negated = negated;
        if (kind.empty()) {
            // `x === null` / `x === undefined` (and their negations): union
            // member subtraction, exactly as the typeof family worked before.
            const bool branchIsNull = (negated == condTrue) ? false : true;
            Binding orig;
            if (branchIsNull) {
                cn.type = type;
            } else if (lookup(name, orig)) {
                cn.type = withoutMember(orig.type, type);
                cn.nullish = type;
            } else {
                cn.type = type;
            }
            cn.negated = !branchIsNull;
            out.push_back(cn);
            return;
        }
        // The branch where the guard is satisfied: `typeof === "x"` in the
        // `===`/`==` arm, `typeof !== "x"` in the `!==`/`!=` arm.
        const bool branchMatches = negated != condTrue;
        Binding orig;
        if (lookup(name, orig)) {
            // Partition the declared union into the members the tag selects
            // and the members it does not; this is what makes
            // `typeof x === "object"` drop the nullish flavor instead of
            // erasing the reading to `object`.
            // Slice A: partition the DECLARED type, not the narrowed view,
            // when the view is a subset of it (assignment/guard narrowing
            // only ever shrinks the view). Filtering the view would keep a
            // dead arm's single type (`let a: i32 | string = 10` stays
            // `i32` under `typeof a === "string"`), so the unreachable arm
            // could not use the tested member. The complement arm then
            // keeps declared-minus-tested, a sound superset of
            // view-minus-tested. A non-union declared type, or a view that
            // is not a subset (defensive), keeps the view filtering.
            const Type declared = orig.declaredType.isUnknown()
                                      ? orig.type
                                      : orig.declaredType;
            const Type& partitionSource =
                ((declared.isUnion() || declared.isNullable()) &&
                 typeofViewIsSubsetOfDeclared(orig.type, declared))
                    ? declared
                    : orig.type;
            cn.type =
                selectUnionByTypeof(partitionSource, kind, branchMatches);
            cn.nullish =
                selectUnionByTypeof(partitionSource, kind, !branchMatches);
        } else {
            cn.type = type;
            cn.nullish = type;
        }
        cn.negated = !branchMatches;
        out.push_back(cn);
        return;
    }
    std::uint32_t id = 0;
    Type mt;
    bool mneg = false;
    if (detectNullNarrowing(cond, id, mt, mneg)) {
        ConditionNarrowing cn;
        cn.isMember = true;
        cn.memberKey = memberKey_;
        cn.type = mt;
        cn.nullish = Type::nullType();
        cn.negated = mneg;
        if (!condTrue) {
            // False branch of `!== null` sees the nullish flavor.
            if (mneg) cn.type = cn.nullish;
            cn.negated = mneg;
        }
        out.push_back(cn);
    }
}

void Analyzer::collectNullNarrowings(Expr& cond,
                                     std::vector<ConditionNarrowing>& out) {
    collectCondNarrowings(cond, true, out);
}

std::string Analyzer::memberKeyFor(Expr& e) {
    if (e.kind != NodeKind::MemberExpr) return {};
    auto& mem = static_cast<MemberExpr&>(e);
    if (!mem.object) return {};
    if (mem.object->kind == NodeKind::Identifier) {
        return static_cast<Identifier&>(*mem.object).name + ":" + mem.property;
    }
    if (mem.object->kind == NodeKind::ThisExpr) {
        return "this:" + mem.property;
    }
    // A nested receiver (`a.b.c`): unwrap one level for a `this`-anchored
    // or plain-identifier base (`this.a.b` -> `this:a.b`, `x.y.z` -> `x:y.z`).
    if (mem.object->kind == NodeKind::MemberExpr) {
        const std::string base = memberKeyFor(*mem.object);
        if (base.empty()) return {};
        return base + "." + mem.property;
    }
    return {};
}

void Analyzer::applyConditionNarrowings(
    const std::vector<ConditionNarrowing>& in, bool inverted) {
    // Entries from collectCondNarrowings already carry the branch type in
    // `type`; `inverted` is kept for call-site symmetry and ignored.
    (void)inverted;
    for (const auto& cn : in) {
        if (!cn.isMember) {
            overrideBinding(cn.name, cn.type, SourceSpan{});
        } else {
            narrowedMembersByKey_[cn.memberKey] = cn.type;
        }
    }
}

static bool stmtExits(Stmt* s) {
    if (!s) return false;
    if (s->kind == NodeKind::ReturnStatement ||
        s->kind == NodeKind::ThrowStatement ||
        s->kind == NodeKind::BreakStatement ||
        s->kind == NodeKind::ContinueStatement) return true;
    if (s->kind == NodeKind::BlockStatement) {
        auto& b = static_cast<BlockStatement&>(*s);
        if (!b.body.empty() && b.body.back()) return stmtExits(b.body.back().get());
    }
    return false;
}



void Analyzer::analyzeIf(IfStatement& stmt) {
    std::vector<ConditionNarrowing> thenNarrows, elseNarrows;
    if (stmt.condition) {
        inferExpr(*stmt.condition);
        checkCondition(typeOfExpr(*stmt.condition), stmt.condition->span);
        collectCondNarrowings(*stmt.condition, true, thenNarrows);
        collectCondNarrowings(*stmt.condition, false, elseNarrows);
    }
    // The view one arm concludes for each name the condition narrowed: the
    // live binding type after the arm (an assignment inside the arm narrows
    // it further), falling back to the condition's own branch type.
    auto armView = [this](const std::vector<ConditionNarrowing>& narrows,
                          bool live) {
        std::unordered_map<std::string, Type> out;
        for (const auto& cn : narrows) {
            if (cn.isMember) continue;
            if (live) {
                Binding b;
                if (lookup(cn.name, b)) {
                    out[cn.name] = b.type;
                    continue;
                }
            }
            out[cn.name] = cn.type;
        }
        return out;
    };
    // The live view of a binding by declaration id (the binding's own
    // type with any narrowedBindingsByKey_ entry applied, as in lookup):
    // keys the union join below by identity, so an arm-local shadow of the
    // same name (a different declarator) is never mistaken for the outer
    // binding.
    auto liveViewByDeclId = [this](std::uint32_t declNodeId,
                                   const Type& fallback) {
        Binding* b = findBindingByDeclId(declNodeId);
        if (b == nullptr) return fallback;
        Type view = b->type;
        const auto narrowed = narrowedBindingsByKey_.find(declNodeId);
        if (narrowed != narrowedBindingsByKey_.end() &&
            !narrowed->second.isError()) {
            view = narrowed->second;
        }
        return view;
    };
    // Slice A (identifier only): snapshot every visible union-declared
    // binding and its pre-if view. A binding an arm assigns but the
    // condition never narrowed has no entry in thenView/elseView, so the
    // merges below never re-join it and popScope(restoreFlow) would
    // restore this pre-if view over the arm's assignment.
    struct UnionJoinCandidate {
        std::string name;
        std::uint32_t declNodeId = 0;
        Type preView;
        Type declaredType;
    };
    std::vector<UnionJoinCandidate> unionCandidates;
    {
        std::unordered_set<std::string> seenNames;
        for (auto scopeIt = scopes_.rbegin(); scopeIt != scopes_.rend();
             ++scopeIt) {
            for (const auto& [name, binding] : *scopeIt) {
                if (!seenNames.insert(name).second) continue;
                const Type declared = binding.declaredType.isUnknown()
                                          ? binding.type
                                          : binding.declaredType;
                if (!declared.isUnion() || binding.declNodeId == 0) continue;
                unionCandidates.push_back(
                    {name, binding.declNodeId,
                     liveViewByDeclId(binding.declNodeId, binding.type),
                     declared});
            }
        }
    }
    std::unordered_map<std::string, const UnionJoinCandidate*> candidateByName;
    for (const auto& cand : unionCandidates) candidateByName[cand.name] = &cand;
    // Bug C: the fallthrough survivor is the FALSE-branch narrowed view of
    // the pre-if view, not the raw pre-if view. The collectCondNarrowings
    // false map already partitions union views correctly, but its helpers
    // return a singleton view unchanged (`withoutMember` /
    // `selectUnionByTypeof` never split a non-union), so a binding already
    // narrowed to `undefined` keeps `undefined` in the false map of
    // `v === undefined` instead of never. Recompute the false partition
    // for a top-level typeof/nullish guard (kind-aware); every other shape
    // takes the false map as-is. nullopt = never (exclude the survivor).
    std::string detectName, detectKind;
    Type detectType;
    bool detectNegated = false;
    const bool hasDetect =
        stmt.condition &&
        detectTypeofNarrowing(*stmt.condition, detectName, detectType,
                              detectNegated, detectKind);
    auto elseNarrowFor = [&elseNarrows](const std::string& name) {
        const ConditionNarrowing* found = nullptr;
        for (const auto& cn : elseNarrows) {
            if (!cn.isMember && cn.name == name) found = &cn;
        }
        return found;
    };
    auto properFalseView = [this, &hasDetect, &detectName, &detectKind,
                            &detectType, &detectNegated, &elseNarrowFor](
                               const UnionJoinCandidate& cand)
        -> std::optional<Type> {
        const ConditionNarrowing* cn = elseNarrowFor(cand.name);
        if (cn == nullptr) return cand.preView;
        const Type& pre = cand.preView;
        if (hasDetect && detectName == cand.name) {
            if (detectKind.empty()) {
                // `x === R` false excludes R; `x !== R` false is R.
                if (detectNegated) {
                    const bool canBeR =
                        pre == detectType || pre.isNullable() ||
                        (pre.isUnion() &&
                         std::any_of(pre.parts.begin(), pre.parts.end(),
                                     [&](const Type& m) {
                                         return m == detectType;
                                     }));
                    return canBeR ? std::optional<Type>(detectType)
                                  : std::nullopt;
                }
                if (pre == detectType) return std::nullopt;
                if (pre.isUnion() || pre.isNullable()) {
                    Type sub = withoutMember(pre, detectType);
                    return sub.isUnknown() ? std::nullopt
                                           : std::optional<Type>(sub);
                }
                return pre;
            }
            // typeof guard: the false branch keeps the complement partition
            // for `===`, the matching partition for `!==`.
            const bool branchMatches = detectNegated;
            if (pre.isUnion() || pre.isNullable()) {
                return cn->type.isUnknown()
                           ? std::nullopt
                           : std::optional<Type>(cn->type);
            }
            if (pre.isNullish() || pre.isVoid()) {
                const bool matches =
                    (pre.isNull() && detectKind == "null") ||
                    ((pre.isUndefined() || pre.isVoid()) &&
                     detectKind == "undefined");
                return matches == branchMatches
                           ? std::optional<Type>(pre)
                           : std::nullopt;
            }
            const Type sel = selectByTypeof(pre, detectKind, !branchMatches);
            return sel.isUnknown() ? std::nullopt : std::optional<Type>(pre);
        }
        return cn->type.isUnknown() ? std::nullopt
                                     : std::optional<Type>(cn->type);
    };
    pushScope(/*restoreFlow*/ true);
    applyConditionNarrowings(thenNarrows, false);
    if (stmt.thenBranch) visitStmt(*stmt.thenBranch);
    const auto thenView = armView(thenNarrows, /*live*/ true);
    // The then arm's live views for the union candidates, captured while
    // the arm scope still stands (popScope would restore the pre-if views).
    std::unordered_map<std::uint32_t, Type> thenLiveByDecl;
    for (const auto& cand : unionCandidates) {
        thenLiveByDecl[cand.declNodeId] =
            liveViewByDeclId(cand.declNodeId, cand.preView);
    }
    const bool thenExits =
        stmt.thenBranch && stmtExits(stmt.thenBranch.get());
    popScope();
    std::unordered_map<std::string, Type> elseView;
    std::unordered_map<std::uint32_t, Type> elseLiveByDecl;
    bool elseExits = false;
    if (stmt.elseBranch) {
        pushScope(/*restoreFlow*/ true);
        applyConditionNarrowings(elseNarrows, false);
        visitStmt(*stmt.elseBranch);
        elseView = armView(elseNarrows, /*live*/ true);
        for (const auto& cand : unionCandidates) {
            elseLiveByDecl[cand.declNodeId] =
                liveViewByDeclId(cand.declNodeId, cand.preView);
        }
        elseExits = stmtExits(stmt.elseBranch.get());
        popScope();
    } else {
        elseView = armView(elseNarrows, /*live*/ false);
        // The fall-through after an `if` without an `else` sees the
        // negated-condition narrowing (the view the else arm would have).
        applyConditionNarrowings(elseNarrows, false);
    }
    if (std::getenv("CP3_DEBUG_JOIN")) {
        for (const auto& cn : thenNarrows) {
            std::fprintf(stderr, "[then-narrow] name=%s member=%d kind=%d\n",
                         cn.name.c_str(), cn.isMember ? 1 : 0,
                         static_cast<int>(cn.type.kind));
        }
        for (const auto& cn : elseNarrows) {
            std::fprintf(stderr, "[else-narrow] name=%s member=%d kind=%d\n",
                         cn.name.c_str(), cn.isMember ? 1 : 0,
                         static_cast<int>(cn.type.kind));
        }
    }
    // Merge the two arms (the TypeScript control-flow join): the code after
    // the `if` sees the union of what the arms concluded, so a guard
    // followed by a use of the guarded value keeps type-checking
    // (`if (b) { ... } else { ... }` then `b ? b.a : -1`). An arm that
    // exits never reaches the merge point, so only the other arm's view
    // survives there.
    for (const auto& [name, thenType] : thenView) {
        const auto it = elseView.find(name);
        if (it == elseView.end()) continue;
        // Slice A: a binding declared as a union joins by unioning the
        // survivor arms' views (error/unknown views skipped), never by
        // the f64-widening unify lattice.
        Binding declaredBinding;
        const bool haveBinding = lookup(name, declaredBinding, false);
        const Type declared =
            haveBinding
                ? (declaredBinding.declaredType.isUnknown()
                       ? declaredBinding.type
                       : declaredBinding.declaredType)
                : Type::unknown();
        Type merged;
        if (declared.isUnion()) {
            std::vector<Type> survivors;
            // Bug C fallthrough: without an else arm the else survivor is
            // the proper false-branch view; with one, the live else view
            // stands unless the arm left the binding at its false-map
            // entry while the proper false view is never.
            std::optional<Type> elseSurvivor = it->second;
            const auto candIt = candidateByName.find(name);
            if (candIt != candidateByName.end()) {
                if (auto fv = properFalseView(*candIt->second)) {
                    if (!stmt.elseBranch) elseSurvivor = fv;
                } else if (!stmt.elseBranch) {
                    elseSurvivor = std::nullopt;
                } else if (const ConditionNarrowing* ecn =
                               elseNarrowFor(name)) {
                    if (it->second == ecn->type) elseSurvivor = std::nullopt;
                }
            }
            const auto pushElse = [&]() {
                if (elseSurvivor) survivors.push_back(*elseSurvivor);
            };
            if (thenExits && !elseExits) {
                pushElse();
            } else if (elseExits && !thenExits) {
                survivors.push_back(thenType);
            } else {
                survivors.push_back(thenType);
                pushElse();
            }
            std::vector<Type> kept;
            for (const Type& view : survivors) {
                if (!view.isError() && !view.isUnknown()) {
                    kept.push_back(view);
                }
            }
            if (kept.empty()) continue;
            merged = kept.size() == 1 ? kept.front()
                                      : Type::unionOf(std::move(kept));
            // Bug A: arm views are non-union Types (perfAcked=false), so
            // unionOf loses the declared acknowledgement; OR it back on.
            merged.perfAcked = merged.perfAcked || declared.perfAcked;
        } else if (thenExits && !elseExits) {
            merged = it->second;
        } else if (elseExits && !thenExits) {
            merged = thenType;
        } else {
            merged = unify(thenType, it->second);
        }
        if (merged.isError()) continue;
        overrideBinding(name, merged, SourceSpan{});
    }
    // A name only the else arm narrowed: the then path reaches the merge
    // point with the declared view, so the merged view is the union of the
    // two.
    for (const auto& [name, elseType] : elseView) {
        if (thenView.find(name) != thenView.end()) continue;
        if (elseExits) continue;  // the else path does not reach the merge
        if (thenExits) {
            overrideBinding(name, elseType, SourceSpan{});
            continue;
        }
        Binding b;
        if (!lookup(name, b)) continue;
        const Type declared =
            b.declaredType.isUnknown() ? b.type : b.declaredType;
        // Slice A union join, as in the main merge loop above.
        Type merged;
        if (declared.isUnion()) {
            if (elseType.isError() || elseType.isUnknown()) continue;
            // Bug C: the else survivor is the proper false-branch view on
            // the no-else fallthrough; with an else arm the live else view
            // stands unless the arm left the binding at its false-map
            // entry while the proper false view is never.
            std::vector<Type> survivors;
            survivors.push_back(declared);
            const auto candIt = candidateByName.find(name);
            if (candIt != candidateByName.end()) {
                if (auto fv = properFalseView(*candIt->second)) {
                    survivors.push_back(stmt.elseBranch ? elseType : *fv);
                } else if (stmt.elseBranch) {
                    const ConditionNarrowing* ecn = elseNarrowFor(name);
                    if (!(ecn && elseType == ecn->type)) {
                        survivors.push_back(elseType);
                    }
                }
            } else {
                survivors.push_back(elseType);
            }
            std::vector<Type> kept;
            for (const Type& view : survivors) {
                if (!view.isError() && !view.isUnknown()) {
                    kept.push_back(view);
                }
            }
            if (kept.empty()) continue;
            merged = kept.size() == 1 ? kept.front()
                                      : Type::unionOf(std::move(kept));
            // Bug A: OR the declared acknowledgement back on (see above).
            merged.perfAcked = merged.perfAcked || declared.perfAcked;
        } else {
            merged = unify(declared, elseType);
        }
        if (merged.isError()) continue;
        overrideBinding(name, merged, SourceSpan{});
    }
    // Slice A (identifier only; member narrowings keep the fall-through
    // re-apply above): union-declared bindings an arm assigned without
    // the condition narrowing them. The no-else fall-through sees
    // unionOf(then-arm view, false-branch view); with an else, unionOf of
    // the surviving arm views. Only survivors join, error/unknown skipped,
    // and a candidate no surviving arm changed is left alone.
    for (const auto& cand : unionCandidates) {
        if (thenView.find(cand.name) != thenView.end()) continue;
        if (elseView.find(cand.name) != elseView.end()) continue;
        std::vector<Type> survivors;
        bool changed = false;
        const auto consider = [&](bool survives, const Type& view) {
            if (!survives) return;
            if (!(view == cand.preView)) changed = true;
            survivors.push_back(view);
        };
        const auto thenIt = thenLiveByDecl.find(cand.declNodeId);
        if (thenIt != thenLiveByDecl.end()) {
            consider(!thenExits, thenIt->second);
        }
        if (stmt.elseBranch) {
            const auto elseIt = elseLiveByDecl.find(cand.declNodeId);
            if (elseIt != elseLiveByDecl.end()) {
                consider(!elseExits, elseIt->second);
            }
        } else {
            // Bug C: the fallthrough survivor is the proper false-branch
            // view, not the raw pre-if view (equal when the condition
            // never mentions this binding).
            if (auto fv = properFalseView(cand)) {
                consider(true, *fv);
            }
        }
        if (!changed) continue;
        std::vector<Type> kept;
        for (const Type& view : survivors) {
            if (!view.isError() && !view.isUnknown()) {
                kept.push_back(view);
            }
        }
        if (kept.empty()) continue;
        Type merged = kept.size() == 1 ? kept.front()
                                       : Type::unionOf(std::move(kept));
        // Bug A: arm views are non-union Types (perfAcked=false), so
        // unionOf loses the declared acknowledgement; OR it back on.
        merged.perfAcked = merged.perfAcked || cand.declaredType.perfAcked;
        if (merged.isError() || merged == cand.preView) continue;
        overrideBinding(cand.name, merged, SourceSpan{});
    }
}

bool Analyzer::detectTypeofNarrowing(Expr& cond, std::string& name, Type& type,
                                     bool& negated, std::string& kind) {
    kind.clear();
    if (cond.kind != NodeKind::BinaryExpr) return false;
    auto& be = static_cast<BinaryExpr&>(cond);
    if (be.op != BinaryOp::StrictEqual && be.op != BinaryOp::Equal &&
        be.op != BinaryOp::StrictNotEqual && be.op != BinaryOp::NotEqual) {
        return false;
    }
    negated = be.op == BinaryOp::StrictNotEqual || be.op == BinaryOp::NotEqual;
    // `x === undefined` / `x === null` narrows the same way as a `typeof`
    // guard: the equal branch sees the nullish member, the other branch the
    // remaining (non-nullish) shape.
    Expr* idSide = be.left.get();
    Expr* nullSide = be.right.get();
    const auto nullish = [](const Expr* e) {
        return e && (e->kind == NodeKind::NullLiteral ||
                     e->kind == NodeKind::UndefinedLiteral);
    };
    if (!nullish(nullSide)) std::swap(idSide, nullSide);
    if (idSide && idSide->kind == NodeKind::Identifier && nullish(nullSide)) {
        name = static_cast<Identifier&>(*idSide).name;
        type = nullSide->kind == NodeKind::NullLiteral ? Type::nullType()
                                                       : Type::undefined();
        return true;
    }
    Expr* typeofSide = be.left.get();
    Expr* strSide = be.right.get();
    if (strSide && strSide->kind != NodeKind::StringLiteral) {
        std::swap(typeofSide, strSide);
    }
    if (!typeofSide || !strSide) return false;
    if (typeofSide->kind != NodeKind::UnaryExpr ||
        strSide->kind != NodeKind::StringLiteral) {
        return false;
    }
    auto& ue = static_cast<UnaryExpr&>(*typeofSide);
    if (ue.op != UnaryOp::Typeof || !ue.operand ||
        ue.operand->kind != NodeKind::Identifier) {
        return false;
    }
    const std::string& lit = static_cast<StringLiteral&>(*strSide).value;
    // Slice A: recognized typeof tags are the exact kind names only;
    // "number"/"boolean" (and anything else) never narrow.
    Type prim;
    if (lit == "f64") prim = Type::f64();
    else if (lit == "string") prim = Type::string();
    else if (lit == "bool") prim = Type::boolean();
    else if (lit == "undefined") prim = Type::undefined();
    else if (lit == "null") prim = Type::nullType();
    else if (lit == "object") prim = Type::unknown();
    else if (lit == "function") prim = Type::unknown();
    else if (lit == "i8" || lit == "i16" || lit == "i32" || lit == "i64" ||
             lit == "i128" || lit == "isize" || lit == "u8" ||
             lit == "u16" || lit == "u32" || lit == "u64" ||
             lit == "u128" || lit == "usize" || lit == "f32" || lit == "f128") {
        prim = Type::native(lit);
    }
    else return false;
    name = static_cast<Identifier&>(*ue.operand).name;
    type = prim;
    kind = lit;
    return true;
}

// `member !== null` / `member != null` for member expressions
// (`n.next !== null`): narrowed by node ID. Only the non-null branch is
// narrowed (the null branch keeps the declared type).
bool Analyzer::detectNullNarrowing(Expr& cond, std::uint32_t& /*memberId*/,
                                   Type& memberType, bool& negated) {
    if (cond.kind != NodeKind::BinaryExpr) return false;
    auto& be = static_cast<BinaryExpr&>(cond);
    if (be.op != BinaryOp::StrictEqual && be.op != BinaryOp::Equal &&
        be.op != BinaryOp::StrictNotEqual && be.op != BinaryOp::NotEqual) {
        return false;
    }
    negated = be.op == BinaryOp::StrictNotEqual || be.op == BinaryOp::NotEqual;
    Expr* lhs = be.left.get();
    Expr* rhs = be.right.get();
    const auto isNullish = [](const Expr* e) {
        return e && (e->kind == NodeKind::NullLiteral ||
                     e->kind == NodeKind::UndefinedLiteral);
    };
    if (!isNullish(rhs)) std::swap(lhs, rhs);
    if (!lhs || lhs->kind != NodeKind::MemberExpr || !isNullish(rhs)) return false;
    // Key by base identifier name + property so a second read of the same
    // member (`n.next` in the body vs `n.next` in the condition) hits the
    // narrowing (different AST nodes, same path).
    auto& mem = static_cast<MemberExpr&>(*lhs);
    if (!mem.object) return false;
    const std::string key = memberKeyFor(*lhs);
    if (key.empty()) return false;
    memberKey_ = key;
    Type t = typeOfExpr(*lhs);
    if (t.isNullable() && !t.parts.empty()) {
        t = t.parts.front();
    } else if (t.isUnion()) {
        std::vector<Type> nonNull;
        for (const Type& m : t.parts) {
            if (!m.isNullish()) nonNull.push_back(m);
        }
        if (!nonNull.empty()) {
            t = nonNull.size() == 1 ? nonNull.front()
                                    : Type::unionOf(std::move(nonNull));
        }
    }
    memberType = t;
    return true;
}

// Slice A loop-head widening. Mechanism (chosen over the scope-stack
// flow helpers, whose restore only triggers for restoreFlow scopes):
// snapshot the whole narrowed-bindings/member maps plus every live
// scope binding's current view type, reset every mutable binding's
// view to its declared type (const bindings keep theirs - a const
// snapshot cannot be rewritten by the loop), analyze the body once as
// today, then restore the snapshot wholesale. Restoring drops
// body-local narrowings and body assignments' leaked views alike (the
// zero-trip/single-pass approximation the pin prescribes); scope
// shadows in the snapshot's top scope created by the body are erased.
Analyzer::LoopWidenState Analyzer::beginLoopWidening() {
    LoopWidenState state;
    state.savedByKey = narrowedBindingsByKey_;
    state.savedMembers = narrowedMembersByKey_;
    state.scopeDepth = scopes_.size();
    for (const auto& scope : scopes_) {
        std::unordered_map<std::string, Type> types;
        for (const auto& [name, binding] : scope) {
            types.emplace(name, binding.type);
        }
        state.savedScopeTypes.push_back(std::move(types));
    }
    for (auto& [declId, view] : narrowedBindingsByKey_) {
        Binding* binding = findBindingByDeclId(declId);
        if (binding == nullptr || binding->isConst) continue;
        const Type declared = binding->declaredType.isUnknown()
                                  ? binding->type
                                  : binding->declaredType;
        view = declared;
        binding->type = declared;
    }
    // Shadows recorded without a map entry (declNodeId 0 narrowings).
    for (auto& scope : scopes_) {
        for (auto& [name, binding] : scope) {
            (void)name;
            if (binding.isConst || binding.declaredType.isUnknown()) {
                continue;
            }
            if (!(binding.type == binding.declaredType)) {
                binding.type = binding.declaredType;
            }
        }
    }
    return state;
}

void Analyzer::endLoopWidening(LoopWidenState& state) {
    narrowedBindingsByKey_ = state.savedByKey;
    narrowedMembersByKey_ = state.savedMembers;
    const std::size_t depth = std::min(state.scopeDepth, scopes_.size());
    for (std::size_t i = 0; i < depth; ++i) {
        const auto& saved = state.savedScopeTypes[i];
        auto& scope = scopes_[i];
        const bool isTop = i + 1 == depth && depth == state.scopeDepth;
        for (auto it = scope.begin(); it != scope.end();) {
            const auto found = saved.find(it->first);
            if (found != saved.end()) {
                it->second.type = found->second;
                ++it;
            } else if (isTop) {
                it = scope.erase(it);
            } else {
                ++it;
            }
        }
    }
}

void Analyzer::analyzeWhile(WhileStatement& w) {
    std::vector<ConditionNarrowing> narrows;
    if (w.condition) {
        checkCondition(inferExpr(*w.condition), w.condition->span);
        collectCondNarrowings(*w.condition, true, narrows);
    }
    LoopWidenState widened = beginLoopWidening();
    ++loopDepth_;
    pushScope();
    applyConditionNarrowings(narrows, false);
    if (w.body) visitStmt(*w.body);
    popScope();
    --loopDepth_;
    endLoopWidening(widened);
}

void Analyzer::analyzeDoWhile(DoWhileStatement& d) {
    LoopWidenState widened = beginLoopWidening();
    ++loopDepth_;
    if (d.body) visitStmt(*d.body);
    --loopDepth_;
    if (d.condition) checkCondition(inferExpr(*d.condition), d.condition->span);
    endLoopWidening(widened);
}

void Analyzer::analyzeFor(ForStatement& stmt) {
    pushScope();
    if (stmt.init) {
        if (stmt.init->kind == NodeKind::VariableDeclaration) {
            declareVariableDeclaration(
                static_cast<VariableDeclaration&>(*stmt.init));
        } else if (stmt.init->kind == NodeKind::expressionstatement) {
            auto& es = static_cast<expressionstatement&>(*stmt.init);
            if (es.expression) inferExpr(*es.expression);
        } else {
            // init may be a bare expression node.
            if (auto* e = dynamicExpr(*stmt.init)) inferExpr(*e);
        }
    }
    if (stmt.condition) {
        inferExpr(*stmt.condition);
        checkCondition(typeOfExpr(*stmt.condition), stmt.condition->span);
    }
    if (stmt.update) inferExpr(*stmt.update);
    // The for-loop range: if the header matches the recognized pattern,
    // remember the bound for `typedIndexRead` while the body is checked.
    std::optional<Analyzer::IndexRangeFact> range = forLoopRange(stmt);
    if (range) indexRanges_.push_back(*range);
    LoopWidenState widened = beginLoopWidening();
    ++loopDepth_;
    if (stmt.body) visitStmt(*stmt.body);
    --loopDepth_;
    endLoopWidening(widened);
    if (range) indexRanges_.pop_back();
    popScope();
}

void Analyzer::analyzeForOf(ForOfStatement& stmt) {
    pushScope();
    Type rt = stmt.right ? inferExpr(*stmt.right) : Type::unknown();
    Type elem = Type::unknown();
    if (rt.kind == TypeKind::Array) {
        elem = elemOf(rt);
    } else if (rt.kind == TypeKind::String) {
        // `for (const ch of s)`: the string's code points, in order (the JS
        // for-of order; docs 09: cp3 strings are UTF-8, so the element is a
        // whole character).
        elem = Type::string();
    } else if (isTupleType(rt)) {
        if (Shape* sh = shapeOf(rt)) {
            std::vector<Type> es = sh->tupleElems;
            elem = es.empty() ? Type::unknown() : Type::unionOf(std::move(es));
        }
    } else if (rt.isUnknown() || isAmbientType(rt)) {
        elem = ambient();
    }
    // `for await` binds the AWAITED value: a promise resolves to its value
    // (D41), anything else is its own value.
    if (stmt.isAwait && isPromiseType(elem)) {
        elem = promiseValue(elem);
        // Awaiting a `Promise<void>` yields `undefined` in JS; binding a
        // variable to `void` has no C++ representation, so surface it as
        // the value (the codegen and the runtime agree on the spelling).
        if (elem.isVoid()) elem = Type::undefined();
    }
    declareForBinding(stmt.left.get(), elem);
    LoopWidenState widened = beginLoopWidening();
    ++loopDepth_;
    if (stmt.body) visitStmt(*stmt.body);
    --loopDepth_;
    endLoopWidening(widened);
    popScope();
}

void Analyzer::analyzeForIn(ForInStatement& stmt) {
    pushScope();
    Type rt = stmt.right ? inferExpr(*stmt.right) : Type::unknown();
    checkBannedForIn(rt, stmt.right ? stmt.right->span : stmt.span);
    // The key type: the indices of an ordered collection (an array, a Set)
    // are numbers, a `Map` iterates its own key type, and anything else has
    // no key set the compiler knows (the codegen reports it).
    Type key = Type::string();
    if (rt.kind == TypeKind::Array) {
        key = Type::f64();
    } else if (rt.kind == TypeKind::Class && rt.name == "Map" &&
               !rt.parts.empty()) {
        key = rt.parts.front();
    } else if (rt.kind == TypeKind::Class && rt.name == "Set") {
        key = Type::f64();
    }
    declareForBinding(stmt.left.get(), key);
    LoopWidenState widened = beginLoopWidening();
    ++loopDepth_;
    if (stmt.body) visitStmt(*stmt.body);
    --loopDepth_;
    endLoopWidening(widened);
    popScope();
}

void Analyzer::analyzeSwitch(SwitchStatement& stmt) {
    if (stmt.discriminant) inferExpr(*stmt.discriminant);
    ++switchDepth_;
    for (auto& c : stmt.cases) {
        if (!c) continue;
        if (c->test) inferExpr(*c->test);
        pushScope();
        checkStmts(c->statements);
        popScope();
    }
    --switchDepth_;
}

void Analyzer::analyzeReturn(ReturnStatement& stmt) {
    Type argType = Type::unknown();
    bool hasArg = false;
    // Slice B (contextual array literals): an annotated function returning
    // an array/tuple checks a literal argument single-pass against the
    // return type, so hetero-union elements keep their literal types
    // (fit + CP3411 ambiguity) instead of the widened inference the
    // pre-pass below produced. The peek mirrors the annotated branch
    // further down; every other shape keeps the infer-first path.
    bool arrayChecked = false;
    if (stmt.argument && stmt.argument->kind == NodeKind::ArrayLiteral &&
        !funcStack_.empty() && funcStack_.back().annotated &&
        (isTupleType(funcStack_.back().ret) ||
         funcStack_.back().ret.kind == TypeKind::Array)) {
        checkArrayLiteral(static_cast<ArrayLiteral&>(*stmt.argument),
                          funcStack_.back().ret);
        argType = funcStack_.back().ret;
        hasArg = true;
        arrayChecked = true;
    } else if (stmt.argument) {
        argType = !funcStack_.empty() && funcStack_.back().annotated
            ? inferForTarget(*stmt.argument, funcStack_.back().ret)
            : inferExpr(*stmt.argument);
        hasArg = true;
    }
    if (funcStack_.empty()) {
        report(diagcode::kReturnOutsideFunction, stmt.span,
               "return outside of a function");
        return;
    }
    FuncCtx& ctx = funcStack_.back();
    if (hasArg && finallyDepth_ > 0) {
        reportWarning(diagcode::kFinallyReturnIgnored, stmt.span,
                      "in TS/JS, `return` inside `finally` overrides a pending "
                      "return/catch completion; in cp3 the value is ignored -- "
                      "the `finally` block runs on exit, then the pending "
                      "completion proceeds");
    }
    if (ctx.annotated) {
        if (ctx.ret.isVoid()) {
            if (hasArg) {
                report(diagcode::kNotAssignable, stmt.span,
                       "a void function cannot return a value");
            }
        } else if (hasArg) {
            // A tuple return type takes its element types from the literal
            // positionally; the inferred array type cannot webserver that, so
            // the tuple path checks the literal element by element. A plain
            // Array return takes the literal the same way, which is what makes
            // `return [];` legal in a `string[]`-returning function.
            if (arrayChecked) {
                // Already checked single-pass against ctx.ret above.
            } else if ((isTupleType(ctx.ret) ||
                        ctx.ret.kind == TypeKind::Array) &&
                       stmt.argument->kind == NodeKind::ArrayLiteral) {
                checkArrayLiteral(static_cast<ArrayLiteral&>(*stmt.argument),
                                  ctx.ret);
            // An async function adopting a returned promise (spec §14 JS
            // semantics): `return promise` in `async f(): Promise<T>` acts like
            // `return await promise`; the value type is the promise's element.
            } else if (isPromiseType(argType) &&
                       wouldAccept(promiseValue(argType), ctx.ret, false)) {
                // adopted, no diagnostic
            } else {
                checkAssign(argType, ctx.ret, stmt.span, false);
            }
        } else if (!ctx.ret.isVoid() && !ctx.ret.isUndefined() &&
                   !ctx.ret.isUnknown()) {
            checkAssign(Type::undefined(), ctx.ret, stmt.span, false);
        }
        ctx.sawReturn = true;
    } else {
        ctx.sawReturn = true;
        if (hasArg) ctx.returnTypes.push_back(widen(argType));
    }
}

void Analyzer::analyzeTry(TryStatement& stmt) {
    if (stmt.tryBlock) {
        ++tryDepth_;
        visitStmt(*stmt.tryBlock);
        --tryDepth_;
    }
    if (stmt.handler) {
        pushScope();
        if (stmt.handler->param) {
            // v0.2: every thrown value is an Error handle, so a catch binds
            // `Error` directly (no narrowing / `instanceof` required).
            Type error = Type::named(TypeKind::Class, "Error");
            // Preserve the positional result types when the protected block
            // contains one unambiguous parallel.run shape. Do not descend
            // into functions (their errors belong to a different scope).
            Type slots;
            bool ambiguous = false;
            std::function<void(Node*)> findRun = [&](Node* n) {
                if (!n || ambiguous || n->kind == NodeKind::ArrowFunction ||
                    n->kind == NodeKind::FunctionDeclaration) return;
                if (n->kind == NodeKind::AwaitExpr) {
                    auto& a = static_cast<AwaitExpr&>(*n);
                    if (a.argument && a.argument->kind == NodeKind::Identifier) {
                        const auto type = typeOfExpr(*a.argument);
                        if (isPromiseType(type) && isTupleType(promiseValue(type))) {
                            const auto result = promiseValue(type);
                            if (!slots.isUnknown() && slots != result) ambiguous = true;
                            slots = result;
                        }
                    }
                }
                if (n->kind == NodeKind::CallExpr) {
                    auto& call = static_cast<CallExpr&>(*n);
                    if (call.callee && call.callee->kind == NodeKind::MemberExpr) {
                        auto& m = static_cast<MemberExpr&>(*call.callee);
                        auto* root = asIdentifier(m.object.get());
                        if (root && (root->name == "parallel" || root->name == "syncParallel") &&
                            m.property == "run") {
                            auto type = typeOfExpr(call);
                            if (isPromiseType(type)) type = promiseValue(type);
                            if (isTupleType(type)) {
                                if (!slots.isUnknown() && slots != type) ambiguous = true;
                                slots = type;
                            }
                        }
                    }
                }
                parallel_detail::children(*n, findRun);
            };
            if (!parallelChecked_.empty()) findRun(stmt.tryBlock.get());
            if (!ambiguous && isTupleType(slots)) error.parts.push_back(slots);
            declarePattern(stmt.handler->param.get(), error, false, 0);
        }
        if (stmt.handler->body) visitStmt(*stmt.handler->body);
        popScope();
    }
    if (stmt.finallyBlock) {
        ++finallyDepth_;
        visitStmt(*stmt.finallyBlock);
        --finallyDepth_;
    }
}

// =============================================================================
// Functions + return analysis
// =============================================================================
void Analyzer::analyzeFunctionBody(FunctionDeclaration& fn) {
    const FuncSig sig = sigs_.count(fn.nodeId) ? sigs_[fn.nodeId] : FuncSig{};
    // A generic function's body resolves its own type parameters (with their
    // constraints), even though every function in the block was hoisted first.
    if (!fn.typeParams.empty()) registerTypeParams(fn.typeParams);
    pushScope();
    for (std::size_t i = 0; i < fn.params.size() && i < sig.params.size(); ++i) {
        Parameter* p = fn.params[i].get();
        if (!p) continue;
        Type t = sig.params[i];
        if (p->isRest) {
            t = Type::array(sig.params[i]);
            declarePattern(p->name.get(), t, false, p->nodeId);
        } else {
            // A default value makes the parameter optional at the call site,
            // but inside the body it is always bound to the declared
            // (non-nullish) type. Only an explicit `?` adds nullish.
            t = nullableIf(p->optional, t);
            declarePattern(p->name.get(), t, false, p->nodeId);
        }
    }
    FuncCtx ctx;
    ctx.annotated = sig.annotatedReturn;
    // An async function's `return` yields the Promise's value type (spec §14).
    ctx.ret = sig.isAsync ? sig.asyncValueRet : sig.ret;
    // Only an async function may await inside its body.
    ctx.isAsync = sig.isAsync;
    funcStack_.push_back(ctx);
    // The body is a function of its own: a `break`/`continue` inside it binds
    // to its own loops, never to a loop of the enclosing function.
    const FunctionContext outer = enterFunctionBody();
    if (fn.body) visitStmt(*fn.body);
    leaveFunctionBody(outer);
    FuncCtx finalCtx = funcStack_.back();
    funcStack_.pop_back();
    popScope();

    Type inferredRet = finalCtx.ret;
    if (!sig.annotatedReturn) {
        inferredRet = finalCtx.returnTypes.empty()
                          ? Type::undefined()
                          : Type::unionOf(finalCtx.returnTypes);
    }
    updateFunctionReturnType(fn.nodeId,
                             sig.isAsync ? promiseOf(inferredRet) : inferredRet);
    // A local helper can hand a registration to its caller. Publish the
    // inferred type on the hoisted binding too, so the caller inherits the
    // obligation to release it even without a return annotation.
    if (!sig.annotatedReturn && !sig.isAsync && isNativeCallbackRegistrationType(inferredRet)) {
        if (auto* binding = findBindingByDeclId(fn.nodeId)) {
            binding->sig.ret = inferredRet;
            sigs_[fn.nodeId].ret = inferredRet;
            binding->type = Type::function(sig.params, inferredRet);
            setType(fn, binding->type);
        }
    }
    if (sig.annotatedReturn && !inferredRet.isVoid() && !inferredRet.isUndefined() &&
        inferredRet.kind != TypeKind::Unknown) {
        if (fn.body && !allPathsReturn(fn.body.get())) {
            report(diagcode::kMissingReturn, fn.span,
                   "function '" + fn.name +
                       "' is declared to return a value but may fall off "
                       "the end of its body");
        }
    }
}

}  // namespace cp3
