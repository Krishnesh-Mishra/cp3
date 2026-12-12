// cp3-lint: allow-file-size - the whole-unit proof walk and its consumer
// classification share the facts it collects.
// =============================================================================
// src/codegen/src/support/core/string_refs.cpp - slice results bound as
// borrowed string views.
//
// `const tail = s.substring(10)` used to lower to the owning
// `strings::substring`, which copies the range into a fresh `std::string`.
// The copy can be dropped by binding a `std::string_view` into the owner
// (`strings::substringView`/`sliceView`, the spellings the inline borrowed
// forms already emit) provided the view's bytes cannot change while the
// binding is alive: an owner mutation between the slice and the last use
// of the binding would change the bytes the view observes, where the copy
// would have kept the slice-point bytes.
//
// The proof is whole-unit and complete-or-nothing, keyed on sema binding
// ids (not spellings, so shadowing stays precise), and mirrors
// support/core/array_refs.cpp:
//
//   * the candidate is a `const` declarator whose initializer is a direct
//     `.slice(...)`/`.substring(...)` call (non-optional) on a plain
//     identifier receiver, with 1-2 non-spread arguments; its resolved
//     type (and any annotation) is exactly plain `string`;
//   * the OWNER binding is never written anywhere in the unit (no plain
//     or compound assignment, update, destructuring write, member/index
//     rooted write, `delete`, or for-target write - declaration init is
//     the only store), is never passed by reference (a `ref` parameter
//     anywhere it is a direct argument, any unresolvable callee, a
//     `new`/spread/native/unknown-member argument), is never exported,
//     is not itself a `ref` parameter (an alias the caller could mutate
//     through during a suspension), and is never captured: a non-global
//     owner is read only in its declaring frame, the candidate lives in
//     that same frame, and neither binding is read in a parameter
//     default. A module-global owner outlives every frame and may be
//     read anywhere - the never-written rule is still whole-unit, so a
//     write from any frame, or an `await` suspension with other code
//     running, cannot reach it. Passing the owner BY VALUE (return,
//     assignment, container element, template interpolation, a by-value
//     plain-`string` parameter, a known `const std::string&` runtime
//     method) copies at the point of use and cannot alias storage, so
//     those reads stay admissible;
//   * the RESULT binding is `const`, never written (including rooted
//     writes), and read only in its declaring frame. Every read must sit
//     in a consumer shape a `std::string_view` actually satisfies (see
//     `tailReadApproved`): the recorded env type stays `string`, so
//     classification is unchanged and each admitted shape was checked
//     against its emission - direct `==`/`===` against a string operand
//     (`std::string_view` comparisons), `.length` (`.size()`),
//     index reads and the owning string-method calls
//     (`const std::string&` parameters bind a converting temporary that
//     copies the view's bytes at the call), concatenation (the
//     `concatViews`/`appendPair`/`std::string(...)` spellings), by-value
//     plain-`string` parameters, template holes, and stores into
//     `string`/`optional<string>` slots. Shapes that would break -
//     equality against a primitive-union operand (the runtime's
//     `strictEq` type-matches the alternative exactly, so a view would
//     never match), generic callees (the view would deduce a template
//     parameter), and every unclassified context - reject the candidate
//     and keep the owning spelling;
//   * a chained slice over another admitted borrowed binding
//     (`const t2 = t1.slice(...)` with `t1` itself borrowed) is admitted
//     when the intermediate survives: its own whole-unit root-owner proof
//     is inherited transitively, and this candidate rechecks the
//     intermediate as its owner (never written, frame-local reads,
//     approved consumer shapes - a slice receiver is one). Chained
//     members are recognised by the fixpoint below but NOT published to
//     `stringRefDecls_` yet: the only `sliceView`/`substringView`
//     overloads take `const std::string&`, so a view over a view would
//     bind a converting temporary dead at declaration end (and the
//     emission guard in emit/decl/decl.cpp rejects borrowed receivers).
//     Publishing awaits `string_view` overloads in std/string.hpp plus
//     that guard's relaxation; see the publish site. (Composing offsets
//     into the root owner instead would be unsound: clamped/truncated
//     runtime indices do not compose.)
//
// A construct the structural walk does not descend into (a class body, an
// `as`/`!` assertion, an enum initializer, an object-literal method, a
// pattern default the walk cannot see) marks the unit incomplete and no
// candidate is accepted.
// =============================================================================
#include "detail/generator/generator.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "detail/class/structural_walk.h"
#include "detail/generator/family.h"

namespace cp3 {

using namespace detail;

namespace {

// The string-method surface `emitStringMethodCall` lowers onto
// `const std::string&` runtime helpers (src/std/string/codegen.cpp): a
// view receiver binds through the converting temporary and the call
// observes exactly the slice-point bytes. The search subset takes a
// `const std::string&` needle in argument 0.
bool isKnownStringMethod(const std::string& name) {
    static const std::unordered_set<std::string> kMethods = {
        "charAt",   "at",       "charCodeAt",    "codePointAt", "startsWith",
        "endsWith", "includes", "repeat",        "padStart",    "padEnd",
        "toUpperCase", "toLowerCase", "trim",    "trimStart",   "trimEnd",
        "indexOf",  "lastIndexOf", "slice",      "substring",   "replace",
        "replaceAll", "concat",   "substr",      "isWellFormed", "toWellFormed",
        "split",    "match",    "matchAll",      "search",      "toLocaleUpperCase",
        "toLocaleLowerCase"};
    return kMethods.count(name) != 0;
}

bool isStringSearchMethod(const std::string& name) {
    return name == "startsWith" || name == "endsWith" || name == "includes" ||
           name == "indexOf" || name == "lastIndexOf";
}

bool isConsoleLogMethod(const std::string& name) {
    return name == "log" || name == "warn" || name == "error" ||
           name == "info" || name == "debug";
}

// Read-context slots recorded by the walk's parent hooks. Slots 0/1 are
// the generic first/second operand; the rest name the parent position.
constexpr int kSlotFirst = 0;
constexpr int kSlotSecond = 1;
constexpr int kSlotReceiver = 2;
constexpr int kSlotArg = 3;
constexpr int kSlotTemplateHole = 4;
constexpr int kSlotValue = 5;
constexpr int kSlotInit = 6;
constexpr int kSlotElement = 7;
constexpr int kSlotDiscriminant = 8;
constexpr int kSlotOperand = 9;
constexpr int kSlotNewArg = 10;
constexpr int kSlotSpreadArg = 11;
constexpr int kSlotAwaitOperand = 12;
constexpr int kSlotCondition = 13;
constexpr int kSlotObjectValue = 16;
constexpr int kSlotObjectKey = 17;
constexpr int kSlotJumpArg = 18;
constexpr int kSlotIterSource = 19;
constexpr int kSlotCallee = 20;

// One identifier occurrence in a recorded parent position.
struct ReadCtx {
    const Node* parent = nullptr;
    const Identifier* id = nullptr;
    int slot = -1;
    std::size_t argIndex = 0;
};

struct FrameRange {
    int min = -1;
    int max = -1;
    void add(int depth) {
        if (min < 0 || depth < min) min = depth;
        if (depth > max) max = depth;
    }
};

struct Candidate {
    const VariableDeclarator* d = nullptr;
    const Identifier* receiver = nullptr;
    std::uint32_t ownerBinding = 0;
    std::string ownerName;
    std::string tailName;
    int depth = 0;
};

const Identifier* rootIdentifierOf(const Expr& e) {
    if (e.kind == NodeKind::Identifier) {
        return &static_cast<const Identifier&>(e);
    }
    if (e.kind == NodeKind::MemberExpr) {
        const auto& m = static_cast<const MemberExpr&>(e);
        return m.object ? rootIdentifierOf(*m.object) : nullptr;
    }
    if (e.kind == NodeKind::IndexExpr) {
        const auto& ix = static_cast<const IndexExpr&>(e);
        return ix.object ? rootIdentifierOf(*ix.object) : nullptr;
    }
    return nullptr;
}

// Whether a binding pattern carries a default expression. The structural
// walk visits pattern defaults in variable patterns but not in parameter
// patterns, so a parameter pattern with one makes the unit incomplete.
bool patternHasDefault(const Node& n) {
    switch (n.kind) {
        case NodeKind::AssignmentPattern:
            return true;
        case NodeKind::RestElement: {
            const auto& re = static_cast<const RestElement&>(n);
            return re.argument && patternHasDefault(*re.argument);
        }
        case NodeKind::ArrayPattern: {
            const auto& ap = static_cast<const ArrayPattern&>(n);
            for (const auto& el : ap.elements) {
                if (el && patternHasDefault(*el)) return true;
            }
            return ap.rest && patternHasDefault(*ap.rest);
        }
        case NodeKind::ObjectPattern: {
            const auto& op = static_cast<const ObjectPattern&>(n);
            for (const auto& prop : op.properties) {
                if (prop && prop->value && patternHasDefault(*prop->value)) {
                    return true;
                }
            }
            return op.rest && patternHasDefault(*op.rest);
        }
        default:
            return false;
    }
}

// The whole-unit fact walk. Parent hooks record one `ReadCtx` per direct
// identifier operand; identifier hooks record binding-resolved reads and
// writes. Type-dependent consumer classification runs after the walk, in
// `analyzeStringRefs`, where the generator's type tables are available.
class StringRefScan final : public StructuralWalk {
public:
    explicit StringRefScan(const SemaResult& sema) : sema_(sema) {}

    bool complete = true;
    int depth_ = 0;
    std::unordered_map<std::uint32_t, int> declFrame;
    std::unordered_map<std::uint32_t, FrameRange> reads;
    std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> readSites;
    std::unordered_set<std::uint32_t> written;
    std::unordered_set<std::uint32_t> rootWritten;
    std::unordered_set<std::uint32_t> refParams;
    std::unordered_set<std::string> unresolvedNames;
    std::vector<ReadCtx> contexts;
    std::unordered_set<std::uint32_t> receiverApprovedIds;
    std::vector<const Expr*> paramDefaults;
    std::unordered_map<std::uint32_t, const FunctionDeclaration*> funcByBinding;
    std::unordered_map<std::uint32_t, const ArrowFunction*> arrowByBinding;
    std::vector<Candidate> candidates;

    std::optional<std::uint32_t> bindingOf(std::uint32_t nodeId) const {
        const auto it = sema_.resolvedBindings.find(nodeId);
        if (it == sema_.resolvedBindings.end() || it->second == 0) {
            return std::nullopt;
        }
        return it->second;
    }

protected:
    void addCtx(const Node* parent, const Expr* expr, int slot,
                std::size_t argIndex = 0) {
        if (parent == nullptr || expr == nullptr ||
            expr->kind != NodeKind::Identifier) {
            return;
        }
        contexts.push_back({parent, &static_cast<const Identifier&>(*expr),
                            slot, argIndex});
    }

    void noteWrite(const Identifier& id) {
        if (const auto binding = bindingOf(id.nodeId)) {
            written.insert(*binding);
        } else {
            unresolvedNames.insert(id.name);
        }
    }

    void noteRootWrite(const Expr& target) {
        const Identifier* root = rootIdentifierOf(target);
        if (root == nullptr) return;
        if (const auto binding = bindingOf(root->nodeId)) {
            rootWritten.insert(*binding);
        } else {
            unresolvedNames.insert(root->name);
        }
    }

    bool onNode(const Node& n) override {
        switch (n.kind) {
            // Kinds the structural walk does not descend into: their
            // subtrees could read or write any binding unseen.
            case NodeKind::ClassDeclaration:
            case NodeKind::AsExpr:
            case NodeKind::NonNullExpr:
            case NodeKind::EnumDeclaration:
                complete = false;
                return false;
            case NodeKind::VariableDeclaration: {
                const auto& vd = static_cast<const VariableDeclaration&>(n);
                for (const auto& declPtr : vd.declarations) {
                    if (!declPtr) continue;
                    const VariableDeclarator& d = *declPtr;
                    if (d.init) addCtx(&d, d.init.get(), kSlotInit);
                    if (vd.kind != VarKind::Const || !d.id ||
                        d.id->kind != NodeKind::Identifier || !d.init ||
                        d.init->kind != NodeKind::CallExpr) {
                        continue;
                    }
                    const auto& call = static_cast<const CallExpr&>(*d.init);
                    if (call.optional || call.arguments.empty() ||
                        call.arguments.size() > 2 || !call.callee ||
                        call.callee->kind != NodeKind::MemberExpr) {
                        continue;
                    }
                    bool badArgs = false;
                    for (const auto& arg : call.arguments) {
                        if (!arg || arg->kind == NodeKind::SpreadElement) {
                            badArgs = true;
                        }
                    }
                    const auto& method =
                        static_cast<const MemberExpr&>(*call.callee);
                    if (badArgs || method.optional || !method.object ||
                        method.object->kind != NodeKind::Identifier ||
                        (method.property != "slice" &&
                         method.property != "substring")) {
                        continue;
                    }
                    const auto& recv =
                        static_cast<const Identifier&>(*method.object);
                    const auto owner = bindingOf(recv.nodeId);
                    if (!owner) continue;
                    Candidate cand;
                    cand.d = &d;
                    cand.receiver = &recv;
                    cand.ownerBinding = *owner;
                    cand.ownerName = recv.name;
                    cand.tailName =
                        static_cast<const Identifier&>(*d.id).name;
                    cand.depth = depth_;
                    candidates.push_back(std::move(cand));
                }
                return false;
            }
            case NodeKind::FunctionDeclaration: {
                const auto& fd = static_cast<const FunctionDeclaration&>(n);
                funcByBinding[fd.nodeId] = &fd;
                declFrame.emplace(fd.nodeId, depth_);
                return false;
            }
            case NodeKind::ArrowFunction: {
                const auto& af = static_cast<const ArrowFunction&>(n);
                if (af.body && af.body->kind == NodeKind::Identifier) {
                    addCtx(&af, static_cast<const Expr*>(af.body.get()), 23);
                }
                return false;
            }
            case NodeKind::BinaryExpr: {
                const auto& b = static_cast<const BinaryExpr&>(n);
                if (b.left) addCtx(&b, b.left.get(), kSlotFirst);
                if (b.right) addCtx(&b, b.right.get(), kSlotSecond);
                return false;
            }
            case NodeKind::LogicalExpr: {
                const auto& l = static_cast<const LogicalExpr&>(n);
                if (l.left) addCtx(&l, l.left.get(), kSlotFirst);
                if (l.right) addCtx(&l, l.right.get(), kSlotSecond);
                return false;
            }
            case NodeKind::MemberExpr: {
                const auto& m = static_cast<const MemberExpr&>(n);
                if (m.object) addCtx(&m, m.object.get(), kSlotFirst);
                return false;
            }
            case NodeKind::IndexExpr: {
                const auto& ix = static_cast<const IndexExpr&>(n);
                if (ix.object) addCtx(&ix, ix.object.get(), kSlotFirst);
                if (ix.index) addCtx(&ix, ix.index.get(), kSlotSecond);
                return false;
            }
            case NodeKind::CallExpr: {
                const auto& c = static_cast<const CallExpr&>(n);
                if (c.callee) {
                    addCtx(&c, c.callee.get(), kSlotCallee);
                    if (!c.optional &&
                        c.callee->kind == NodeKind::MemberExpr) {
                        const auto& m =
                            static_cast<const MemberExpr&>(*c.callee);
                        if (!m.optional && m.object &&
                            m.object->kind == NodeKind::Identifier &&
                            isKnownStringMethod(m.property)) {
                            const auto& recv = static_cast<const Identifier&>(
                                *m.object);
                            receiverApprovedIds.insert(recv.nodeId);
                            contexts.push_back({&c, &recv, kSlotReceiver, 0});
                        }
                    }
                }
                for (std::size_t i = 0; i < c.arguments.size(); ++i) {
                    if (c.arguments[i]) {
                        addCtx(&c, c.arguments[i].get(), kSlotArg, i);
                    }
                }
                return false;
            }
            case NodeKind::NewExpr: {
                const auto& ne = static_cast<const NewExpr&>(n);
                if (ne.callee) addCtx(&ne, ne.callee.get(), kSlotCallee);
                for (std::size_t i = 0; i < ne.arguments.size(); ++i) {
                    if (ne.arguments[i]) {
                        addCtx(&ne, ne.arguments[i].get(), kSlotNewArg, i);
                    }
                }
                return false;
            }
            case NodeKind::SpreadElement: {
                const auto& sp = static_cast<const SpreadElement&>(n);
                if (sp.argument) {
                    addCtx(&sp, sp.argument.get(), kSlotSpreadArg);
                }
                return false;
            }
            case NodeKind::TemplateLiteral: {
                const auto& tl = static_cast<const TemplateLiteral&>(n);
                for (std::size_t i = 0; i < tl.expressions.size(); ++i) {
                    if (tl.expressions[i]) {
                        addCtx(&tl, tl.expressions[i].get(),
                               kSlotTemplateHole, i);
                    }
                }
                return false;
            }
            case NodeKind::ArrayLiteral: {
                const auto& al = static_cast<const ArrayLiteral&>(n);
                for (std::size_t i = 0; i < al.elements.size(); ++i) {
                    if (al.elements[i]) {
                        addCtx(&al, al.elements[i].get(), kSlotElement, i);
                    }
                }
                return false;
            }
            case NodeKind::ObjectLiteral: {
                const auto& ol = static_cast<const ObjectLiteral&>(n);
                for (const auto& prop : ol.properties) {
                    if (!prop) continue;
                    if (prop->isMethod) complete = false;
                    if (prop->value) {
                        addCtx(&ol, prop->value.get(), kSlotObjectValue);
                    }
                    if (prop->computed && prop->key) {
                        addCtx(&ol, prop->key.get(), kSlotObjectKey);
                    }
                }
                return false;
            }
            case NodeKind::AssignmentExpr: {
                const auto& a = static_cast<const AssignmentExpr&>(n);
                if (a.value) addCtx(&a, a.value.get(), kSlotValue);
                if (a.target && a.target->kind != NodeKind::Identifier &&
                    a.target->kind != NodeKind::ArrayPattern &&
                    a.target->kind != NodeKind::ObjectPattern) {
                    noteRootWrite(*a.target);
                }
                return false;
            }
            case NodeKind::UpdateExpr: {
                const auto& u = static_cast<const UpdateExpr&>(n);
                if (u.operand && u.operand->kind != NodeKind::Identifier) {
                    noteRootWrite(*u.operand);
                }
                return false;
            }
            case NodeKind::UnaryExpr: {
                const auto& u = static_cast<const UnaryExpr&>(n);
                if (!u.operand) return false;
                if (u.op == UnaryOp::Delete) {
                    if (u.operand->kind == NodeKind::Identifier) {
                        noteWrite(static_cast<const Identifier&>(*u.operand));
                    } else {
                        noteRootWrite(*u.operand);
                    }
                } else {
                    addCtx(&u, u.operand.get(), kSlotOperand);
                }
                return false;
            }
            case NodeKind::AwaitExpr: {
                const auto& a = static_cast<const AwaitExpr&>(n);
                if (a.argument) addCtx(&a, a.argument.get(), kSlotAwaitOperand);
                return false;
            }
            case NodeKind::WeakExpr: {
                const auto& w = static_cast<const WeakExpr&>(n);
                if (w.value) addCtx(&w, w.value.get(), kSlotAwaitOperand);
                return false;
            }
            case NodeKind::ConditionalExpr: {
                const auto& ce = static_cast<const ConditionalExpr&>(n);
                if (ce.condition) {
                    addCtx(&ce, ce.condition.get(), kSlotCondition);
                }
                if (ce.whenTrue) addCtx(&ce, ce.whenTrue.get(), 14);
                if (ce.whenFalse) addCtx(&ce, ce.whenFalse.get(), 15);
                return false;
            }
            case NodeKind::SwitchStatement: {
                const auto& sw = static_cast<const SwitchStatement&>(n);
                if (sw.discriminant) {
                    addCtx(&sw, sw.discriminant.get(), kSlotDiscriminant);
                }
                return false;
            }
            case NodeKind::ReturnStatement: {
                const auto& r = static_cast<const ReturnStatement&>(n);
                if (r.argument) addCtx(&r, r.argument.get(), kSlotJumpArg);
                return false;
            }
            case NodeKind::ThrowStatement: {
                const auto& t = static_cast<const ThrowStatement&>(n);
                if (t.argument) addCtx(&t, t.argument.get(), kSlotJumpArg);
                return false;
            }
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement: {
                const Node* left = n.kind == NodeKind::ForOfStatement
                    ? static_cast<const ForOfStatement&>(n).left.get()
                    : static_cast<const ForInStatement&>(n).left.get();
                const Expr* right = n.kind == NodeKind::ForOfStatement
                    ? static_cast<const ForOfStatement&>(n).right.get()
                    : static_cast<const ForInStatement&>(n).right.get();
                if (left) {
                    if (left->kind == NodeKind::Identifier) {
                        noteWrite(static_cast<const Identifier&>(*left));
                    } else if (left->kind == NodeKind::MemberExpr ||
                               left->kind == NodeKind::IndexExpr) {
                        noteRootWrite(static_cast<const Expr&>(*left));
                    }
                }
                if (right) addCtx(&n, right, kSlotIterSource);
                return false;
            }
            case NodeKind::TryStatement: {
                const auto& ts = static_cast<const TryStatement&>(n);
                if (ts.handler && ts.handler->param &&
                    patternHasDefault(*ts.handler->param)) {
                    complete = false;
                }
                return false;
            }
            case NodeKind::expressionstatement: {
                const auto& es = static_cast<const expressionstatement&>(n);
                if (es.expression) {
                    addCtx(&es, es.expression.get(), 22);
                }
                return false;
            }
            default:
                return false;
        }
    }

    void readIdentifier(const Identifier& id) override {
        if (const auto binding = bindingOf(id.nodeId)) {
            reads[*binding].add(depth_);
            readSites[*binding].push_back(id.nodeId);
        } else {
            unresolvedNames.insert(id.name);
        }
    }

    void writeIdentifier(const Identifier& id) override { noteWrite(id); }

    void boundDeclarator(const VariableDeclarator& d) override {
        declFrame.emplace(d.nodeId, depth_);
        if (d.init && d.init->kind == NodeKind::ArrowFunction) {
            arrowByBinding[d.nodeId] =
                &static_cast<const ArrowFunction&>(*d.init);
        }
    }

    void enterFrame(const Node&, const ParamList* params) override {
        ++depth_;
        if (params == nullptr) return;
        for (const auto& p : *params) {
            if (!p) {
                complete = false;
                continue;
            }
            declFrame.emplace(p->nodeId, depth_);
            if (p->isRef) refParams.insert(p->nodeId);
            if (p->defaultValue) paramDefaults.push_back(p->defaultValue.get());
            if (p->name && patternHasDefault(*p->name)) complete = false;
        }
    }

    void leaveFrame() override { --depth_; }

private:
    const SemaResult& sema_;
};

// Targeted scan of every parameter default: the structural walk evaluates
// a default in the enclosing frame, but the default runs at call time, so
// a candidate-binding read there is treated as a capture (fail closed).
class DefaultScan final : public StructuralWalk {
public:
    DefaultScan(const SemaResult& sema, std::uint32_t seek)
        : sema_(sema), seek_(seek) {}
    bool found = false;

protected:
    bool onNode(const Node& n) override {
        if (n.kind == NodeKind::AsExpr || n.kind == NodeKind::NonNullExpr ||
            n.kind == NodeKind::ClassDeclaration) {
            found = true;
            return true;
        }
        return false;
    }
    void check(const Identifier& id) {
        const auto it = sema_.resolvedBindings.find(id.nodeId);
        if (it != sema_.resolvedBindings.end() && it->second == seek_) {
            found = true;
        }
    }
    void readIdentifier(const Identifier& id) override { check(id); }
    void writeIdentifier(const Identifier& id) override { check(id); }

private:
    const SemaResult& sema_;
    std::uint32_t seek_;
};

}  // namespace

void Generator::analyzeStringRefs(const Program& program) {
    stringRefDecls_.clear();

    // Module-global declarators (storage outlives every frame) and the
    // exported subset (another module could mutate or ref-pass those).
    std::unordered_set<std::uint32_t> topGlobals;
    std::unordered_set<std::uint32_t> exportedBindings;
    std::unordered_map<std::string, std::uint32_t> topByName;
    const auto noteVarDecl = [&](const VariableDeclaration& vd,
                                 bool exported) {
        for (const auto& d : vd.declarations) {
            if (!d) continue;
            topGlobals.insert(d->nodeId);
            if (exported) exportedBindings.insert(d->nodeId);
            if (d->id && d->id->kind == NodeKind::Identifier) {
                const std::string& name =
                    static_cast<const Identifier&>(*d->id).name;
                topByName.emplace(name, d->nodeId);
            }
        }
    };
    for (const auto& stmtPtr : program.body) {
        if (!stmtPtr) continue;
        if (stmtPtr->kind == NodeKind::VariableDeclaration) {
            noteVarDecl(static_cast<const VariableDeclaration&>(*stmtPtr),
                        false);
        } else if (stmtPtr->kind == NodeKind::ExportDeclaration) {
            const auto& ed = static_cast<const ExportDeclaration&>(*stmtPtr);
            if (ed.declaration &&
                ed.declaration->kind == NodeKind::VariableDeclaration) {
                noteVarDecl(
                    static_cast<const VariableDeclaration&>(*ed.declaration),
                    true);
            }
        }
    }
    for (const auto& stmtPtr : program.body) {
        if (!stmtPtr || stmtPtr->kind != NodeKind::ExportDeclaration) {
            continue;
        }
        const auto& ed = static_cast<const ExportDeclaration&>(*stmtPtr);
        for (const auto& spec : ed.specifiers) {
            if (!spec || spec->local.empty()) continue;
            const auto it = topByName.find(spec->local);
            if (it != topByName.end()) exportedBindings.insert(it->second);
        }
        if (ed.defaultExpr &&
            ed.defaultExpr->kind == NodeKind::Identifier) {
            const auto& id = static_cast<const Identifier&>(*ed.defaultExpr);
            const auto it = topByName.find(id.name);
            if (it != topByName.end()) exportedBindings.insert(it->second);
        }
    }

    StringRefScan scan(sema_);
    for (const auto& stmtPtr : program.body) {
        if (stmtPtr) scan.walk(*stmtPtr);
    }
    // Complete-or-nothing: a construct the walk does not model may mutate
    // or alias any owner, so no candidate is safe.
    if (!scan.complete) return;

    std::unordered_map<std::uint32_t, std::vector<const ReadCtx*>>
        contextsById;
    for (const ReadCtx& ctx : scan.contexts) {
        contextsById[ctx.id->nodeId].push_back(&ctx);
    }
    const auto bindingOfId = [this](const Identifier& id)
        -> std::optional<std::uint32_t> {
        const auto it = sema_.resolvedBindings.find(id.nodeId);
        if (it == sema_.resolvedBindings.end() || it->second == 0) {
            return std::nullopt;
        }
        return it->second;
    };
    const auto plainString = [](const Type& t) {
        const Type base = t.isLiteral() ? t.literalBaseType() : t;
        return base.kind == TypeKind::String && base.name.empty();
    };
    const auto stringStorageType = [&](const Type& t) {
        return plainString(t) ||
               (t.kind == TypeKind::Nullable && t.parts.size() == 1 &&
                plainString(t.parts.front()));
    };
    const auto operandStringOk = [](const CppInfo& ci) {
        return ci.representable &&
               (ci.shape == Shape::String ||
                ci.cpp == "std::optional<std::string>" ||
                ci.cpp == "cp3::runtime::Maybe<std::string>" ||
                ci.shape == Shape::Null || ci.shape == Shape::Undefined);
    };
    // A direct call argument is value-safe only toward a callee whose
    // parameter at that position is a by-value plain-`string` (or
    // nullable-string) parameter of a known in-unit function/arrow, or a
    // known runtime/member shape taking `const std::string&` (needle,
    // separator, collection key/value - all copy at the call), or the
    // console formatting family. Everything else - a `ref` parameter, a
    // generic or untyped parameter, an imported or member-value callee -
    // could retain or mutate through the argument.
    const auto argContextSafe = [&](const CallExpr& c, std::size_t idx,
                                    const Expr& arg) -> bool {
        if (c.optional || !c.callee) return false;
        if (info(arg).shape != Shape::String) return false;
        const auto paramPlainString = [&](const ParamList& params,
                                          std::uint32_t declNodeId) -> bool {
            if (idx >= params.size()) return false;
            const Parameter* p = params[idx].get();
            if (p == nullptr || p->isRef || p->isRest || !p->name ||
                p->name->kind != NodeKind::Identifier) {
                return false;
            }
            std::optional<Type> pt;
            if (p->type) pt = typeOfNode(*p->type);
            if (!pt) {
                const auto fit = sema_.functions.find(declNodeId);
                if (fit != sema_.functions.end() &&
                    idx < fit->second.paramTypes.size()) {
                    pt = fit->second.paramTypes[idx];
                }
            }
            return pt && stringStorageType(*pt);
        };
        if (c.callee->kind == NodeKind::Identifier) {
            const auto& calleeId =
                static_cast<const Identifier&>(*c.callee);
            const auto binding = bindingOfId(calleeId);
            if (!binding) return false;
            const auto fit = scan.funcByBinding.find(*binding);
            if (fit != scan.funcByBinding.end()) {
                return fit->second->typeParams.empty() &&
                       paramPlainString(fit->second->params,
                                        fit->second->nodeId);
            }
            const auto ait = scan.arrowByBinding.find(*binding);
            if (ait != scan.arrowByBinding.end()) {
                return ait->second->typeParams.empty() &&
                       paramPlainString(ait->second->params,
                                        ait->second->nodeId);
            }
            return false;
        }
        if (c.callee->kind != NodeKind::MemberExpr) return false;
        const auto& m = static_cast<const MemberExpr&>(*c.callee);
        if (m.optional || !m.object) return false;
        if (m.object->kind == NodeKind::Identifier) {
            const auto& recvId = static_cast<const Identifier&>(*m.object);
            if (recvId.name == "console" &&
                sema_.resolvedBindings.count(recvId.nodeId) == 0 &&
                isConsoleLogMethod(m.property)) {
                return true;
            }
        }
        const CppInfo recvInfo = info(*m.object);
        if (recvInfo.shape == Shape::String) {
            if (isStringSearchMethod(m.property)) return idx == 0;
            if (m.property == "replace" || m.property == "replaceAll") {
                return idx <= 1;
            }
            if (m.property == "concat") return true;
            if (m.property == "split") return idx == 0;
            return false;
        }
        if (recvInfo.shape == Shape::Array) {
            Type recvType = effectiveType(*m.object);
            if (recvType.isLiteral()) recvType = recvType.literalBaseType();
            if (recvType.kind != TypeKind::Array || recvType.parts.empty() ||
                classify(arrayElemOf(recvType)).shape != Shape::String) {
                return false;
            }
            return idx == 0 &&
                   (m.property == "includes" ||
                    m.property == "indexOf" || m.property == "lastIndexOf");
        }
        if (recvInfo.shape == Shape::Collections) {
            return m.property == "get" || m.property == "has" ||
                   m.property == "set" || m.property == "add";
        }
        return false;
    };

    // A read of the borrowed binding is admissible only in a consumer
    // shape verified against its emission (see the file header).
    const auto tailReadApproved = [&](const ReadCtx& ctx) -> bool {
        const Node& parent = *ctx.parent;
        switch (parent.kind) {
            case NodeKind::BinaryExpr: {
                const auto& b = static_cast<const BinaryExpr&>(parent);
                const Expr* other = ctx.slot == kSlotFirst
                    ? b.right.get()
                    : (ctx.slot == kSlotSecond ? b.left.get() : nullptr);
                if (other == nullptr) return false;
                const CppInfo oi = info(*other);
                switch (b.op) {
                    case BinaryOp::Equal:
                    case BinaryOp::NotEqual:
                    case BinaryOp::StrictEqual:
                    case BinaryOp::StrictNotEqual:
                        return operandStringOk(oi);
                    case BinaryOp::LessThan:
                    case BinaryOp::GreaterThan:
                    case BinaryOp::LessThanEqual:
                    case BinaryOp::GreaterThanEqual:
                        return oi.representable &&
                               oi.shape == Shape::String;
                    case BinaryOp::Add:
                        return oi.representable &&
                               oi.shape == Shape::String;
                    case BinaryOp::In:
                        return ctx.slot == kSlotFirst &&
                               classify(effectiveType(*b.right.get()))
                                       .shape == Shape::Collections;
                    default:
                        return false;
                }
            }
            case NodeKind::MemberExpr: {
                const auto& m = static_cast<const MemberExpr&>(parent);
                return ctx.slot == kSlotFirst && m.property == "length" &&
                       !m.optional;
            }
            case NodeKind::IndexExpr: {
                const auto& ix = static_cast<const IndexExpr&>(parent);
                return ctx.slot == kSlotFirst && !ix.optional;
            }
            case NodeKind::CallExpr: {
                const auto& c = static_cast<const CallExpr&>(parent);
                if (ctx.slot == kSlotReceiver) {
                    return c.callee &&
                           c.callee->kind == NodeKind::MemberExpr &&
                           isKnownStringMethod(
                               static_cast<const MemberExpr&>(*c.callee)
                                   .property);
                }
                if (ctx.slot == kSlotArg) {
                    return argContextSafe(c, ctx.argIndex, *ctx.id);
                }
                return false;
            }
            case NodeKind::TemplateLiteral:
                return ctx.slot == kSlotTemplateHole;
            case NodeKind::AssignmentExpr: {
                const auto& a = static_cast<const AssignmentExpr&>(parent);
                if (ctx.slot != kSlotValue || !a.target ||
                    (a.op != AssignOp::Assign && a.op != AssignOp::Add)) {
                    return false;
                }
                const CppInfo ti = classify(effectiveType(*a.target));
                return ti.shape == Shape::String ||
                       ti.cpp == "std::optional<std::string>";
            }
            case NodeKind::VariableDeclarator: {
                if (ctx.slot != kSlotInit) return false;
                const auto& d =
                    static_cast<const VariableDeclarator&>(parent);
                const auto declared = resolvedBindingType(d);
                return declared && stringStorageType(*declared);
            }
            case NodeKind::ArrayLiteral:
                return ctx.slot == kSlotElement;
            case NodeKind::SwitchStatement: {
                if (ctx.slot != kSlotDiscriminant ||
                    info(*ctx.id).shape != Shape::String) {
                    return false;
                }
                const auto& sw = static_cast<const SwitchStatement&>(parent);
                for (const auto& kase : sw.cases) {
                    if (kase && kase->test &&
                        classify(effectiveType(*kase->test)).shape ==
                            Shape::Union) {
                        return false;
                    }
                }
                return true;
            }
            default:
                return false;
        }
    };

    // A read of the owner is fatal only in a position that could mutate or
    // alias its storage; every ordinary value read of a real `std::string`
    // (return, store, interpolation, by-value argument) copies.
    const auto ownerCtxBad = [&](const ReadCtx& ctx) -> bool {
        switch (ctx.parent->kind) {
            case NodeKind::CallExpr: {
                const auto& c =
                    static_cast<const CallExpr&>(*ctx.parent);
                if (ctx.slot == kSlotArg) {
                    return !argContextSafe(c, ctx.argIndex, *ctx.id);
                }
                return ctx.slot == kSlotCallee;
            }
            case NodeKind::NewExpr:
            case NodeKind::SpreadElement:
            case NodeKind::AwaitExpr:
            case NodeKind::WeakExpr:
                return true;
            case NodeKind::IndexExpr:
                return ctx.slot == kSlotSecond;
            case NodeKind::MemberExpr: {
                if (ctx.slot != kSlotFirst) return false;
                const auto& m =
                    static_cast<const MemberExpr&>(*ctx.parent);
                if (m.property == "length") return false;
                return scan.receiverApprovedIds.count(ctx.id->nodeId) == 0;
            }
            default:
                return false;
        }
    };

    const auto readsInDefaults = [&](std::uint32_t binding) {
        for (const Expr* def : scan.paramDefaults) {
            DefaultScan ds(sema_, binding);
            ds.walk(*def);
            if (ds.found) return true;
        }
        return false;
    };

    struct Survivor {
        std::uint32_t tail = 0;
        // Receiver binding: the root owner at chain depth 1, an
        // intermediate borrowed tail deeper in a chain.
        std::uint32_t owner = 0;
        bool chained = false;  // receiver is itself a survivor tail
    };
    std::vector<Survivor> survivors;
    for (const Candidate& cand : scan.candidates) {
        const VariableDeclarator& d = *cand.d;
        const std::uint32_t tailBinding = d.nodeId;
        const std::uint32_t ownerBinding = cand.ownerBinding;
        if (tailBinding == ownerBinding) continue;
        if (scan.written.count(tailBinding) != 0 ||
            scan.rootWritten.count(tailBinding) != 0 ||
            scan.written.count(ownerBinding) != 0 ||
            scan.rootWritten.count(ownerBinding) != 0) {
            continue;
        }
        if (exportedBindings.count(tailBinding) != 0 ||
            exportedBindings.count(ownerBinding) != 0) {
            continue;
        }
        if (scan.refParams.count(ownerBinding) != 0) continue;
        if (scan.unresolvedNames.count(cand.tailName) != 0 ||
            scan.unresolvedNames.count(cand.ownerName) != 0) {
            continue;
        }
        const auto tailFrame = scan.declFrame.find(tailBinding);
        const auto ownerFrame = scan.declFrame.find(ownerBinding);
        if (tailFrame == scan.declFrame.end() ||
            ownerFrame == scan.declFrame.end()) {
            continue;
        }
        if (cand.depth != tailFrame->second) continue;
        const bool ownerGlobal = topGlobals.count(ownerBinding) != 0;
        if (!ownerGlobal && ownerFrame->second != cand.depth) continue;
        // The result binding is read only in its declaring frame, and
        // only in an approved consumer shape.
        const auto tailReads = scan.reads.find(tailBinding);
        if (tailReads != scan.reads.end() &&
            (tailReads->second.min != tailFrame->second ||
             tailReads->second.max != tailFrame->second)) {
            continue;
        }
        bool tailOk = true;
        const auto tailSites = scan.readSites.find(tailBinding);
        if (tailSites != scan.readSites.end()) {
            for (const std::uint32_t site : tailSites->second) {
                bool approved = false;
                const auto cit = contextsById.find(site);
                if (cit != contextsById.end()) {
                    for (const ReadCtx* ctx : cit->second) {
                        if (tailReadApproved(*ctx)) {
                            approved = true;
                            break;
                        }
                    }
                }
                if (!approved) {
                    tailOk = false;
                    break;
                }
            }
        }
        if (!tailOk) continue;
        // The owner is read only in its own frame (globals excepted) and
        // never in a mutating/aliasing position.
        if (!ownerGlobal) {
            const auto ownerReads = scan.reads.find(ownerBinding);
            if (ownerReads == scan.reads.end() ||
                ownerReads->second.min != ownerFrame->second ||
                ownerReads->second.max != ownerFrame->second) {
                continue;
            }
        }
        bool ownerBad = false;
        for (const ReadCtx& ctx : scan.contexts) {
            if (bindingOfId(*ctx.id) == ownerBinding && ownerCtxBad(ctx)) {
                ownerBad = true;
                break;
            }
        }
        if (ownerBad) continue;
        if (readsInDefaults(ownerBinding) || readsInDefaults(tailBinding)) {
            continue;
        }
        if (!plainString(effectiveType(*cand.receiver))) continue;
        // The result type is exactly plain `string` (annotation or
        // inferred), mirroring the array-ref declared-type gate.
        std::optional<Type> tailType;
        if (d.type) {
            tailType = typeOfNode(*d.type);
            if (!tailType) tailType = resolvedBindingType(d);
        } else {
            tailType = resolvedBindingType(d);
        }
        if (!tailType || tailType->kind != TypeKind::String ||
            tailType->isLiteral() || !tailType->name.empty() ||
            !tailType->parts.empty()) {
            continue;
        }
        survivors.push_back({tailBinding, ownerBinding});
    }

    // Chained borrows: a survivor may receive from another survivor.
    // Seed survivors whose receiver is not a survivor tail - that
    // receiver spells as an owning string at emission (a plain owner, or
    // a slice declarator this proof rejected), so a direct view into it
    // is exactly the depth-1 proof above. Propagate acceptance along
    // receiver links: each intermediate is itself a survivor, so the
    // root owner's whole-unit proof is inherited transitively (and the
    // candidate loop already rechecked the intermediate as an owner:
    // never written, frame-local reads, approved shapes). Cycles are
    // never seeded and drop entirely.
    {
        std::unordered_set<std::uint32_t> survivorTails;
        for (const Survivor& s : survivors) survivorTails.insert(s.tail);
        std::unordered_set<std::uint32_t> accepted;
        bool changed = true;
        while (changed) {
            changed = false;
            for (Survivor& s : survivors) {
                if (accepted.count(s.tail) != 0) continue;
                if (survivorTails.count(s.owner) == 0) {
                    accepted.insert(s.tail);
                    changed = true;
                } else if (accepted.count(s.owner) != 0) {
                    s.chained = true;
                    accepted.insert(s.tail);
                    changed = true;
                }
            }
        }
        survivors.erase(
            std::remove_if(survivors.begin(), survivors.end(),
                           [&](const Survivor& s) {
                               return accepted.count(s.tail) == 0;
                           }),
            survivors.end());
    }
    for (const Survivor& s : survivors) {
        // Gate (see the file header): chained members stay unpublished
        // until `string_view` sliceView/substringView overloads exist in
        // std/string.hpp and stringRefDeclText (emit/decl/decl.cpp)
        // admits a borrowed receiver; then lift this one line. The
        // decl.cpp guard is a second belt, not the gate to rely on.
        if (s.chained) continue;
        stringRefDecls_.insert(s.tail);
    }
}

}  // namespace cp3
