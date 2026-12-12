// =============================================================================
// src/codegen/src/support/captures.cpp - closure-capture analysis
// (STYLE.md §8).
//
// Implements detail/captures.h on top of the structural walk
// (detail/structural_walk.h):
//
//   * `CaptureWalker` keeps one Frame per Program / function / arrow. A name
//     reference resolves to the innermost frame that declares or shadows it; a
//     reference from a deeper frame marks the owner as captured, and a write
//     marks it assigned. A member/index-rooted write (`t[i] = v`, `o.f = v`,
//     `t[i]++`) marks `memberWritten` instead: the structural walk reports
//     only the root identifier read for those targets, but through a
//     by-value capture the mutation must still reach the arrow, so a plain
//     declarator local that is both member-written and captured is a shared
//     cell exactly like a rebound one.
//   * `PatternScan` is the int64 fast path's bail predicate: the first
//     construct the fast path does not model stops the walk.
//
// Demotion (item #24): a candidate above is NOT cellified when every
// arrow capturing it is provably snapshot-equivalent to its `[=]`
// emission (emit/expr/expr.cpp's by-value arrow value): either the arrow
// is immediately invoked (direct callee, no write to the binding in its
// arguments), or it is bound by a declarator that is a direct statement
// of a block, every use of the binding is a direct call from the same
// frame inside that block after the declarator, and no same-frame write
// to the binding follows the creation in walk order. Any nested write,
// member write, by-reference-shaped pass (direct argument or receiver
// root), parameter-default reference, unmodelled construct (`as`/`!`,
// class/enum, destructuring parameters, value-less object shorthand),
// async or function-declaration capturer, or capture from depth > 1
// keeps the cell. See detail/class/captures.h.
// =============================================================================
#include "detail/class/captures.h"

#include <cstddef>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "detail/class/structural_walk.h"

namespace cp3 {
namespace detail {

namespace {

// ----- demotion classification helpers (see the file header) -----

// The root identifier of an expression: through member/index chains and
// the transparent wrappers (`as`, `!`, spread). False when the expression
// is rooted at anything else (a call result, `this`, a literal, ...).
bool rootIdentifierName(const Expr* expr, std::string& out) {
    const Expr* cur = expr;
    while (cur) {
        switch (cur->kind) {
            case NodeKind::Identifier:
                out = static_cast<const Identifier*>(cur)->name;
                return true;
            case NodeKind::MemberExpr:
                cur = static_cast<const MemberExpr*>(cur)->object.get();
                break;
            case NodeKind::IndexExpr:
                cur = static_cast<const IndexExpr*>(cur)->object.get();
                break;
            case NodeKind::AsExpr:
                cur = static_cast<const AsExpr*>(cur)->expression.get();
                break;
            case NodeKind::NonNullExpr:
                cur = static_cast<const NonNullExpr*>(cur)->expression.get();
                break;
            case NodeKind::SpreadElement:
                cur = static_cast<const SpreadElement*>(cur)->argument.get();
                break;
            default:
                return false;
        }
    }
    return false;
}

// A parameter name a name-collecting scan fully accounts for: a plain
// identifier, or a rest element wrapping one. A destructuring pattern can
// carry default expressions the structural walk never visits (the same
// fail-closed test as emit/decl/stmt.cpp's CatchBindingUseScan).
bool plainParamName(const Parameter* p) {
    if (!p || !p->name) return false;
    if (p->name->kind == NodeKind::Identifier) return true;
    if (p->name->kind == NodeKind::RestElement) {
        const auto& rest = static_cast<const RestElement&>(*p->name);
        return rest.argument &&
               rest.argument->kind == NodeKind::Identifier;
    }
    return false;
}

const ParamList* frameParams(const Node& n) {
    if (n.kind == NodeKind::ArrowFunction) {
        return &static_cast<const ArrowFunction&>(n).params;
    }
    if (n.kind == NodeKind::FunctionDeclaration) {
        return &static_cast<const FunctionDeclaration&>(n).params;
    }
    return nullptr;
}

bool paramsPlain(const ParamList& params) {
    for (const auto& p : params) {
        if (!plainParamName(p.get())) return false;
    }
    return true;
}

// True when a name-collecting demotion scan must fail closed at this
// node: the structural walk does not descend into it (or descends past a
// construct that can reference a binding unseen), so a reference inside
// could stay unclassified.
bool scanStuckAt(const Node& n) {
    switch (n.kind) {
        case NodeKind::AsExpr:
        case NodeKind::NonNullExpr:
        case NodeKind::ClassDeclaration:
        case NodeKind::EnumDeclaration:
            return true;
        case NodeKind::ArrowFunction:
        case NodeKind::FunctionDeclaration: {
            const ParamList* params = frameParams(n);
            return !params || !paramsPlain(*params);
        }
        case NodeKind::TryStatement: {
            const auto& ts = static_cast<const TryStatement&>(n);
            return ts.handler && ts.handler->param &&
                   ts.handler->param->kind != NodeKind::Identifier;
        }
        case NodeKind::ObjectLiteral: {
            // A shorthand/method property with no value node could read
            // its key as the binding; the walk would not see it.
            for (const auto& prop :
                 static_cast<const ObjectLiteral&>(n).properties) {
                if (!prop || !prop->value) return true;
            }
            return false;
        }
        default:
            return false;
    }
}

// The names referenced by a subtree (reads, writes and binding-pattern
// names), fail-closed on the constructs above.
class NameScan final : public StructuralWalk {
public:
    std::unordered_set<std::string> names;
    bool unscannable = false;

protected:
    bool onNode(const Node& n) override {
        if (scanStuckAt(n)) {
            unscannable = true;
            return true;
        }
        return false;
    }
    void readIdentifier(const Identifier& id) override {
        names.insert(id.name);
    }
    void writeIdentifier(const Identifier& id) override {
        names.insert(id.name);
    }
    void bindNames(const std::vector<std::string>& ns, bool) override {
        names.insert(ns.begin(), ns.end());
    }
};

// The write channels of a call-argument subtree: identifier writes,
// direct-argument roots (a `ref` parameter could bind an identifier, or
// an element/field of a rooted container, and write through it) and
// member/index receiver roots (a value receiver's method mutation would
// not reach a by-value capture copy). Fail-closed like NameScan.
class ArgScan final : public StructuralWalk {
public:
    bool unscannable = false;
    std::unordered_set<std::string> writes;
    std::unordered_set<std::string> argRoots;
    std::unordered_set<std::string> receivers;

protected:
    bool onNode(const Node& n) override {
        std::string root;
        if (n.kind == NodeKind::CallExpr || n.kind == NodeKind::NewExpr) {
            const bool isCall = n.kind == NodeKind::CallExpr;
            const ExprList& args =
                isCall ? static_cast<const CallExpr&>(n).arguments
                       : static_cast<const NewExpr&>(n).arguments;
            const Expr* callee =
                isCall ? static_cast<const CallExpr&>(n).callee.get()
                       : static_cast<const NewExpr&>(n).callee.get();
            if (callee && rootIdentifierName(callee, root) &&
                (callee->kind == NodeKind::MemberExpr ||
                 callee->kind == NodeKind::IndexExpr)) {
                receivers.insert(root);
            }
            for (const auto& a : args) {
                if (a && rootIdentifierName(a.get(), root)) {
                    argRoots.insert(root);
                }
            }
        }
        if (scanStuckAt(n)) {
            unscannable = true;
            return true;
        }
        return false;
    }
    void writeIdentifier(const Identifier& id) override {
        writes.insert(id.name);
    }
    void bindNames(const std::vector<std::string>& ns, bool) override {
        writes.insert(ns.begin(), ns.end());
    }
};

// The identifier nodeIds read or written in a subtree (block-membership
// test for a bound arrow's uses).
class IdentIdScan final : public StructuralWalk {
public:
    std::unordered_set<std::uint32_t> ids;

protected:
    void readIdentifier(const Identifier& id) override {
        ids.insert(id.nodeId);
    }
    void writeIdentifier(const Identifier& id) override {
        ids.insert(id.nodeId);
    }
};

class CaptureWalker final : public StructuralWalk {
public:
    CaptureInfo analyze(const Program& program) {
        Frame frame;
        frame.id = program.nodeId;
        stack_.push_back(std::move(frame));
        for (const auto& s : program.body) {
            if (s) walk(*s);
        }
        finishFrame();

        CaptureInfo info;
        info.arrowOf = std::move(arrowOf_);
        std::unordered_map<std::uint32_t, const Frame*> byId;
        for (const Frame& f : frames_) byId[f.id] = &f;
        for (const Frame& f : frames_) {
            if (f.id == program.nodeId) continue;  // globals are never cells
            for (const std::string& name : f.locals) {
                const bool captured = f.captured.count(name) != 0;
                // The member/index path is restricted to plain identifier
                // declarators (`plainLocals`): pattern-declared locals keep
                // the rebinding-only rule, and parameters / `for` bindings
                // are never in `locals` either (they are `shadowed`), so
                // they stay plain values as before.
                const bool memberMutated = f.plainLocals.count(name) != 0 &&
                                           f.memberWritten.count(name) != 0;
                if (captured && (f.assigned.count(name) != 0 || memberMutated) &&
                    !demotable(f, name, byId)) {
                    info.frameCells[f.id].insert(name);
                }
            }
        }
        return info;
    }

protected:
    void readIdentifier(const Identifier& id) override { reference(id); }

    void writeIdentifier(const Identifier& id) override { assign(id.name); }

    // A member/index write target reaches this walker only as a read of its
    // root identifier (structural_walk.cpp's assignment/update descenders
    // special-case identifier targets only), so the write is classified
    // here, before the descent: `t[i] = v`, `o.f = v`, `o.f += v` and
    // `t[i]++` mark the root local member-written, exactly as an identifier
    // rebinding marks it assigned. The descent still runs (returning false),
    // so the root and any index expressions keep their ordinary read marks.
    // Roots that are not a plain member/index chain over one identifier
    // (a call result, `this`, an optional chain, a destructuring pattern)
    // are left to the read classification: fail closed, current behaviour.
    bool onNode(const Node& n) override {
        ++seq_;
        switch (n.kind) {
            case NodeKind::AssignmentExpr: {
                const auto& a = static_cast<const AssignmentExpr&>(n);
                if (a.target) memberWrite(*a.target);
                break;
            }
            case NodeKind::UpdateExpr: {
                const auto& u = static_cast<const UpdateExpr&>(n);
                if (u.operand) memberWrite(*u.operand);
                break;
            }
            case NodeKind::CallExpr: {
                const auto& c = static_cast<const CallExpr&>(n);
                noteCallSite(c.callee.get(), c.arguments, /*isCall=*/true);
                break;
            }
            case NodeKind::NewExpr: {
                const auto& c = static_cast<const NewExpr&>(n);
                noteCallSite(c.callee.get(), c.arguments, /*isCall=*/false);
                break;
            }
            case NodeKind::ArrowFunction:
                arrowSeq_[n.nodeId] = seq_;
                noteFrameDefaults(n);
                break;
            case NodeKind::FunctionDeclaration:
                noteFrameDefaults(n);
                break;
            case NodeKind::AsExpr:
                noteUnmodelledExpr(
                    static_cast<const AsExpr&>(n).expression.get());
                break;
            case NodeKind::NonNullExpr:
                noteUnmodelledExpr(
                    static_cast<const NonNullExpr&>(n).expression.get());
                break;
            case NodeKind::ClassDeclaration:
            case NodeKind::EnumDeclaration:
                poisonAllFrames();
                break;
            case NodeKind::ObjectLiteral: {
                for (const auto& prop :
                     static_cast<const ObjectLiteral&>(n).properties) {
                    if (!prop || !prop->value) {
                        poisonAllFrames();
                        break;
                    }
                }
                break;
            }
            case NodeKind::BlockStatement:
                noteBlock(static_cast<const BlockStatement&>(n));
                break;
            default:
                break;
        }
        return false;
    }

    void bindNames(const std::vector<std::string>& names, bool declaresLocals) override {
        for (const std::string& name : names) {
            if (declaresLocals) {
                stack_.back().locals.insert(name);
            } else {
                stack_.back().shadowed.insert(name);
            }
        }
    }

    // `let f = (...) => ...`: the arrow's parameter list carries the defaults
    // a C++ lambda cannot (call.cpp passes them at every call through `f`).
    // A plain identifier declarator also records the name as a plain local
    // of the current frame (the gate for the member/index cell rule above);
    // a pattern declarator records nothing, so its names keep the
    // rebinding-only rule. A `for`-header declarator lands here too, but its
    // name binds as `shadowed`, never `locals`, so it cannot cellify.
    void boundDeclarator(const VariableDeclarator& d) override {
        if (!d.id || d.id->kind != NodeKind::Identifier) return;
        const std::string& name = static_cast<const Identifier&>(*d.id).name;
        if (!stack_.empty()) stack_.back().plainLocals.insert(name);
        if (!d.init || d.init->kind != NodeKind::ArrowFunction) return;
        arrowOf_[name] = static_cast<const ArrowFunction*>(d.init.get());
    }

    void enterFrame(const Node& node, const ParamList* params) override {
        Frame frame;
        frame.id = node.nodeId;
        frame.kind = node.kind;
        frame.isAsync =
            node.kind == NodeKind::ArrowFunction
                ? static_cast<const ArrowFunction&>(node).isAsync
                : node.kind == NodeKind::FunctionDeclaration
                      ? static_cast<const FunctionDeclaration&>(node).isAsync
                      : false;
        if (params) {
            for (const auto& p : *params) {
                if (!p || !p->name) continue;
                std::vector<std::string> names;
                collectPatternNames(*p->name, names);
                for (const std::string& name : names) frame.shadowed.insert(name);
            }
        }
        stack_.push_back(std::move(frame));
    }

    void leaveFrame() override { finishFrame(); }

private:
    struct Frame {
        std::uint32_t id = 0;
        NodeKind kind = NodeKind::Program;
        bool isAsync = false;
        // A construct the walk cannot see into (class/enum body, a
        // value-less object shorthand, an unscannable default or `as`
        // operand) appears in this frame's subtree: no candidate of the
        // frame may be demoted.
        bool poisonFrame = false;
        std::unordered_set<std::string> locals;    // cell candidates
        std::unordered_set<std::string> shadowed;  // params + loop bindings
        // Names declared by a plain identifier declarator of this frame.
        std::unordered_set<std::string> plainLocals;
        std::unordered_set<std::string> assigned;  // written in the frame subtree
        // Root of a member/index write in the frame subtree (`t[i] = v`).
        std::unordered_set<std::string> memberWritten;
        std::unordered_set<std::string> captured;  // observed from a nested frame
    };

    // One resolved read, for the bound-arrow use classification.
    struct ReadRec {
        std::uint32_t nodeId = 0;
        std::uint32_t seq = 0;
        bool fromNested = false;
    };
    // One nested observation of an outer binding, attributed to the
    // innermost frame that made it (the capturing arrow/function).
    struct CaptureRec {
        std::uint32_t arrowId = 0;
        std::uint32_t frameId = 0;
        std::string name;
    };
    // A `let f = (...) => ...` declarator that is a direct statement of
    // a block: the only bound shape demotion admits.
    struct BoundArrow {
        std::string name;
        std::uint32_t blockId = 0;
    };
    struct ArgScanResult {
        bool unscannable = false;
        std::unordered_set<std::string> writes;
        std::unordered_set<std::string> argRoots;
        std::unordered_set<std::string> receivers;
    };
    using NameSetByFrame =
        std::unordered_map<std::uint32_t, std::unordered_set<std::string>>;
    using SeqByName = std::unordered_map<std::string, std::vector<std::uint32_t>>;
    using ReadsByName =
        std::unordered_map<std::string, std::vector<ReadRec>>;

    void finishFrame() {
        frames_.push_back(std::move(stack_.back()));
        stack_.pop_back();
    }

    void poisonAllFrames() {
        for (Frame& f : stack_) f.poisonFrame = true;
    }

    // Finds the innermost frame owning `name` (`nullptr` for an
    // unresolvable global/imported name) and reports the frame distance
    // (0 = the innermost frame itself, 1 = its immediate parent, ...).
    Frame* owner(const std::string& name, int& distance) {
        for (std::size_t i = stack_.size(); i-- > 0;) {
            if (stack_[i].locals.count(name) != 0 ||
                stack_[i].shadowed.count(name) != 0) {
                distance = static_cast<int>(stack_.size() - 1 - i);
                return &stack_[i];
            }
        }
        distance = 0;
        return nullptr;
    }

    // Records a by-reference-shaped use of `name` (direct call argument,
    // member/index receiver, parameter default, unmodelled operand)
    // against its owning frame. Resolution is by name at the current
    // walk position, exactly like every other mark in this walker: a
    // shadowed same-name binding over-poisons, never under-poisons.
    void recordRoot(const std::string& name, NameSetByFrame& sink) {
        int distance = 0;
        Frame* f = owner(name, distance);
        if (f) sink[f->id].insert(name);
    }

    void noteCapture(const std::string& name, Frame* f, int distance) {
        captures_.push_back(CaptureRec{stack_.back().id, f->id, name});
        if (distance > 1) deepCaptures_[f->id].insert(name);
    }

    void reference(const Identifier& id) {
        int distance = 0;
        Frame* f = owner(id.name, distance);
        if (!f) return;
        reads_[f->id][id.name].push_back(
            ReadRec{id.nodeId, seq_, distance > 0});
        if (distance > 0) {
            f->captured.insert(id.name);
            noteCapture(id.name, f, distance);
        }
    }

    void assign(const std::string& name) {
        int distance = 0;
        Frame* f = owner(name, distance);
        if (!f) return;
        f->assigned.insert(name);
        writeSeqs_[f->id][name].push_back(seq_);
        if (distance > 0) {
            f->captured.insert(name);
            nestedWrites_[f->id].insert(name);
            noteCapture(name, f, distance);
        }
    }

    // The root identifier of a member/index write target, followed through
    // the object chain (`a.b[i].c` roots at `a`); no root for any other
    // shape, and an optional link is never a writable target root here.
    void memberWrite(const Expr& target) {
        const Expr* cur = &target;
        bool rooted = false;
        while (cur->kind == NodeKind::MemberExpr || cur->kind == NodeKind::IndexExpr) {
            const Expr* object = nullptr;
            bool optional = false;
            if (cur->kind == NodeKind::MemberExpr) {
                const auto& m = static_cast<const MemberExpr&>(*cur);
                object = m.object.get();
                optional = m.optional;
            } else {
                const auto& ix = static_cast<const IndexExpr&>(*cur);
                object = ix.object.get();
                optional = ix.optional;
            }
            if (!object || optional) return;
            cur = object;
            rooted = true;
        }
        if (!rooted || cur->kind != NodeKind::Identifier) return;
        const std::string& name = static_cast<const Identifier&>(*cur).name;
        int distance = 0;
        Frame* f = owner(name, distance);
        if (!f) return;
        f->memberWritten.insert(name);
        if (distance > 0) {
            f->captured.insert(name);
            noteCapture(name, f, distance);
        }
    }

    // A call/new site: direct-argument roots and member/index receiver
    // roots are write channels for the rooted binding (a `ref` parameter
    // binds the identifier or a rooted element/field; a value receiver's
    // method may mutate it) and poison demotion of that binding. An
    // immediately invoked arrow (the callee is the arrow itself) is
    // recorded with its argument write channels: the lambda's by-value
    // capture copy is taken before the arguments are evaluated, so any
    // argument write to a captured binding must keep that binding a
    // cell. A plain call through an identifier records the callee node
    // as a direct use of the binding.
    void noteCallSite(const Expr* callee, const ExprList& args, bool isCall) {
        std::string root;
        if (callee && rootIdentifierName(callee, root) &&
            (callee->kind == NodeKind::MemberExpr ||
             callee->kind == NodeKind::IndexExpr)) {
            recordRoot(root, receiverPassed_);
        }
        for (const auto& a : args) {
            if (a && rootIdentifierName(a.get(), root)) {
                recordRoot(root, argPassed_);
            }
        }
        if (!callee) return;
        if (callee->kind == NodeKind::Identifier) {
            if (isCall) directCalleeIds_.insert(callee->nodeId);
            return;
        }
        if (!isCall || callee->kind != NodeKind::ArrowFunction) return;
        const std::uint32_t arrowId = callee->nodeId;
        iifeArrows_.insert(arrowId);
        ArgScan scan;
        for (const auto& a : args) {
            if (a) scan.walk(*a);
        }
        ArgScanResult result;
        result.unscannable = scan.unscannable;
        result.writes = std::move(scan.writes);
        result.argRoots = std::move(scan.argRoots);
        result.receivers = std::move(scan.receivers);
        iifeArgs_[arrowId] = std::move(result);
    }

    // A frame's parameter defaults belong to the enclosing frame (the
    // walk visits them before entering the frame). A captured binding
    // read there is evaluated outside the snapshot discipline this
    // demotion proves, so it poisons; a destructuring-pattern parameter
    // or an unscannable default poisons every enclosing frame.
    void noteFrameDefaults(const Node& frameNode) {
        const ParamList* params = frameParams(frameNode);
        if (!params || !paramsPlain(*params)) {
            poisonAllFrames();
            return;
        }
        for (const auto& p : *params) {
            if (!p || !p->defaultValue) continue;
            NameScan scan;
            scan.walk(*p->defaultValue);
            if (scan.unscannable) {
                poisonAllFrames();
                continue;
            }
            for (const std::string& name : scan.names) {
                recordRoot(name, defaultRefs_);
            }
        }
    }

    // An `as`/`!` operand: the walk does not descend into it, so reads
    // the existing analysis misses are collected here and poison the
    // named bindings (an unscannable operand poisons every frame).
    void noteUnmodelledExpr(const Expr* expr) {
        if (!expr) {
            poisonAllFrames();
            return;
        }
        NameScan scan;
        scan.walk(*expr);
        if (scan.unscannable) {
            poisonAllFrames();
            return;
        }
        for (const std::string& name : scan.names) {
            recordRoot(name, unmodelledRefs_);
        }
    }

    // Bound-arrow creations: a declarator whose initializer is an arrow
    // and which is a direct statement of this block. The block's
    // identifier nodeIds are collected once, for the use-membership
    // test in boundArrowOk.
    void noteBlock(const BlockStatement& block) {
        bool needIds = false;
        for (const auto& stmt : block.body) {
            if (!stmt || stmt->kind != NodeKind::VariableDeclaration) {
                continue;
            }
            const auto& decl =
                static_cast<const VariableDeclaration&>(*stmt);
            for (const auto& d : decl.declarations) {
                if (!d || !d->id || d->id->kind != NodeKind::Identifier ||
                    !d->init ||
                    d->init->kind != NodeKind::ArrowFunction) {
                    continue;
                }
                const std::string& name =
                    static_cast<const Identifier&>(*d->id).name;
                boundArrows_[d->init->nodeId] = BoundArrow{name, block.nodeId};
                needIds = true;
            }
        }
        if (!needIds) return;
        IdentIdScan scan;
        scan.walk(block);
        blockIdentIds_[block.nodeId] = std::move(scan.ids);
    }

    static bool nameIn(const NameSetByFrame& m, std::uint32_t frameId,
                       const std::string& name) {
        const auto it = m.find(frameId);
        return it != m.end() && it->second.count(name) != 0;
    }

    // The bound-arrow half of demotable(): every read of the binding in
    // its owning frame must be a direct call after the creation, inside
    // the creation block, and no same-frame write to the captured
    // binding may follow the creation in walk order. Walk order is
    // source order for statements, with loop headers visited before
    // their bodies: a header write therefore precedes a creation in
    // the body (and re-executes before every fresh creation), while a
    // write in a condition/update paired with a use outside the body
    // is either after the creation in walk order or a use whose
    // sequence precedes the creation -- both rejected. A short-circuit
    // or branch write after the creation is likewise rejected, as is
    // any use in a catch/finally whose block does not contain the
    // declarator.
    bool boundArrowOk(std::uint32_t frameId, std::uint32_t arrowId,
                      const std::string& name, const BoundArrow& bound) {
        const std::string& fname = bound.name;
        if (nameIn(unmodelledRefs_, frameId, fname) ||
            nameIn(defaultRefs_, frameId, fname) ||
            nameIn(nestedWrites_, frameId, fname)) {
            return false;
        }
        const auto wit = writeSeqs_.find(frameId);
        if (wit != writeSeqs_.end() && wit->second.count(fname) != 0) {
            return false;
        }
        const auto ait = arrowSeq_.find(arrowId);
        if (ait == arrowSeq_.end()) return false;
        const std::uint32_t creationSeq = ait->second;
        const auto bit = blockIdentIds_.find(bound.blockId);
        if (bit == blockIdentIds_.end()) return false;
        const auto rit = reads_.find(frameId);
        if (rit != reads_.end()) {
            const auto nit = rit->second.find(fname);
            if (nit != rit->second.end()) {
                for (const ReadRec& rec : nit->second) {
                    if (rec.fromNested || rec.seq <= creationSeq ||
                        directCalleeIds_.count(rec.nodeId) == 0 ||
                        bit->second.count(rec.nodeId) == 0) {
                        return false;
                    }
                }
            }
        }
        if (wit != writeSeqs_.end()) {
            const auto nit = wit->second.find(name);
            if (nit != wit->second.end()) {
                for (const std::uint32_t writeSeq : nit->second) {
                    if (writeSeq > creationSeq) return false;
                }
            }
        }
        return true;
    }

    // The demotion predicate (item #24): a cell candidate stays a plain
    // local when no observer can distinguish the plain binding from the
    // cell. The plain binding's arrows capture it by value (a snapshot
    // at creation) on every emission path that stores or passes the
    // arrow, so equivalence needs, for every capturing frame: a
    // synchronous arrow at distance 1 that never writes the binding
    // (nestedWrites_), never member-writes it (memberWritten), and is
    // either immediately invoked with write-free arguments or bound
    // as in boundArrowOk. The binding itself must never reach a
    // by-reference-shaped position (argPassed_/receiverPassed_), a
    // parameter default or an unmodelled operand. Same-frame reads in
    // try/catch/finally observe the plain local directly -- it is the
    // storage -- so exception paths need no write-back.
    bool demotable(const Frame& f, const std::string& name,
                   const std::unordered_map<std::uint32_t, const Frame*>& byId) {
        if (f.poisonFrame || f.memberWritten.count(name) != 0) return false;
        const std::uint32_t fid = f.id;
        if (nameIn(nestedWrites_, fid, name) ||
            nameIn(deepCaptures_, fid, name) ||
            nameIn(argPassed_, fid, name) ||
            nameIn(receiverPassed_, fid, name) ||
            nameIn(defaultRefs_, fid, name) ||
            nameIn(unmodelledRefs_, fid, name)) {
            return false;
        }
        std::unordered_set<std::uint32_t> arrows;
        for (const CaptureRec& c : captures_) {
            if (c.frameId == fid && c.name == name) {
                arrows.insert(c.arrowId);
            }
        }
        if (arrows.empty()) return false;
        for (const std::uint32_t arrowId : arrows) {
            const auto fit = byId.find(arrowId);
            if (fit == byId.end() ||
                fit->second->kind != NodeKind::ArrowFunction ||
                fit->second->isAsync) {
                return false;
            }
            if (iifeArrows_.count(arrowId) != 0) {
                const auto ait = iifeArgs_.find(arrowId);
                if (ait == iifeArgs_.end() || ait->second.unscannable ||
                    ait->second.writes.count(name) != 0 ||
                    ait->second.argRoots.count(name) != 0 ||
                    ait->second.receivers.count(name) != 0) {
                    return false;
                }
                continue;
            }
            const auto bit = boundArrows_.find(arrowId);
            if (bit == boundArrows_.end() ||
                !boundArrowOk(fid, arrowId, name, bit->second)) {
                return false;
            }
        }
        return true;
    }

    std::vector<Frame> stack_;
    std::vector<Frame> frames_;
    std::unordered_map<std::string, const ArrowFunction*> arrowOf_;

    // Demotion classification state (see demotable/boundArrowOk).
    std::uint32_t seq_ = 0;
    std::unordered_set<std::uint32_t> directCalleeIds_;
    std::unordered_map<std::uint32_t, std::uint32_t> arrowSeq_;
    std::unordered_map<std::uint32_t, BoundArrow> boundArrows_;
    std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>>
        blockIdentIds_;
    std::unordered_set<std::uint32_t> iifeArrows_;
    std::unordered_map<std::uint32_t, ArgScanResult> iifeArgs_;
    std::vector<CaptureRec> captures_;
    std::unordered_map<std::uint32_t, ReadsByName> reads_;
    std::unordered_map<std::uint32_t, SeqByName> writeSeqs_;
    NameSetByFrame nestedWrites_;
    NameSetByFrame deepCaptures_;
    NameSetByFrame argPassed_;
    NameSetByFrame receiverPassed_;
    NameSetByFrame defaultRefs_;
    NameSetByFrame unmodelledRefs_;
};

class PatternScan final : public StructuralWalk {
public:
    bool found(const Stmt& body) {
        walk(body);
        return stopped();
    }

protected:
    bool onNode(const Node& n) override {
        switch (n.kind) {
            case NodeKind::ArrowFunction:
            case NodeKind::FunctionDeclaration:
            case NodeKind::ClassDeclaration:
            case NodeKind::ObjectLiteral:
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement:
            case NodeKind::ArrayPattern:
            case NodeKind::ObjectPattern:
                return true;
            default:
                return false;
        }
    }
};

}  // namespace

CaptureInfo analyzeCaptures(const Program& program) {
    CaptureWalker walker;
    return walker.analyze(program);
}

bool bodyHasClosureOrPattern(const Stmt& body) {
    PatternScan scan;
    return scan.found(body);
}

}  // namespace detail
}  // namespace cp3
