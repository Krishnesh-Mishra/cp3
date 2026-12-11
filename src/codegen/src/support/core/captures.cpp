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
                if (captured && (f.assigned.count(name) != 0 || memberMutated)) {
                    info.frameCells[f.id].insert(name);
                }
            }
        }
        return info;
    }

protected:
    void readIdentifier(const Identifier& id) override { reference(id.name); }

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
        std::unordered_set<std::string> locals;    // cell candidates
        std::unordered_set<std::string> shadowed;  // params + loop bindings
        // Names declared by a plain identifier declarator of this frame.
        std::unordered_set<std::string> plainLocals;
        std::unordered_set<std::string> assigned;  // written in the frame subtree
        // Root of a member/index write in the frame subtree (`t[i] = v`).
        std::unordered_set<std::string> memberWritten;
        std::unordered_set<std::string> captured;  // observed from a nested frame
    };

    void finishFrame() {
        frames_.push_back(std::move(stack_.back()));
        stack_.pop_back();
    }

    // Finds the innermost frame owning `name` (`nullptr` for an unresolvable
    // global/imported name) and reports whether it is an outer frame.
    Frame* owner(const std::string& name, bool& fromNested) {
        for (std::size_t i = stack_.size(); i-- > 0;) {
            if (stack_[i].locals.count(name) != 0 ||
                stack_[i].shadowed.count(name) != 0) {
                fromNested = i + 1 != stack_.size();
                return &stack_[i];
            }
        }
        fromNested = false;
        return nullptr;
    }

    void reference(const std::string& name) {
        bool fromNested = false;
        Frame* f = owner(name, fromNested);
        if (f && fromNested) f->captured.insert(name);
    }

    void assign(const std::string& name) {
        bool fromNested = false;
        Frame* f = owner(name, fromNested);
        if (!f) return;
        f->assigned.insert(name);
        if (fromNested) f->captured.insert(name);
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
        bool fromNested = false;
        Frame* f = owner(name, fromNested);
        if (!f) return;
        f->memberWritten.insert(name);
        if (fromNested) f->captured.insert(name);
    }

    std::vector<Frame> stack_;
    std::vector<Frame> frames_;
    std::unordered_map<std::string, const ArrowFunction*> arrowOf_;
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
