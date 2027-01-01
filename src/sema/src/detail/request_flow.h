// Single-reply checking for an onRequest callback. A join takes the union
// of the states on incoming paths. Checking !req.settled narrows the set.
#pragma once

#include <functional>
#include <string>
#include <unordered_set>
#include "cp3/core/ast.hpp"

namespace cp3::parallel_detail {

class RequestFlow {
public:
    using Error = std::function<void(const Node&, const std::string&, const std::string&)>;
    RequestFlow(std::unordered_set<std::uint32_t>& safe, Error error)
        : safe_(safe), error_(std::move(error)) {}

    void check(const ArrowFunction& entry, const std::string& name, bool requests, bool close) {
        thread_ = name;
        walk(entry.body.get(), pending);
        if (requests && !hasRequest_) {
            error_(entry, "CP3942", "The protocol declares a request. Register thread.onRequest((request) => { ... }) in the worker entry to answer it.");
        } else if (close && !hasClose_) {
            error_(entry, "CP3942", "The protocol declares closeResult. Register thread.onClose(() => ...) to return that value.");
        }
    }

private:
    static constexpr int pending = 1, answered = 2, uncertain = 3;
    std::unordered_set<std::uint32_t>& safe_;
    Error error_;
    // A handle recovered from a queue is never known pending until a local
    // settled test proves it. Clear facts at suspension and reentrant calls.
    std::unordered_set<std::string> guarded_;
    std::string thread_;
    bool hasRequest_ = false, hasClose_ = false;
    std::unordered_set<std::string> aliases_;
    bool escaped_ = false;

    static std::string identifier(const Node* n) {
        return n && n->kind == NodeKind::Identifier ? static_cast<const Identifier&>(*n).name : "";
    }

    int call(const CallExpr& c, int state) {
        const auto* m = c.callee && c.callee->kind == NodeKind::MemberExpr
            ? &static_cast<const MemberExpr&>(*c.callee) : nullptr;
        const std::string name = m ? identifier(m->object.get()) : "";
        if (m && name == thread_ && (m->property == "onRequest" || m->property == "onClose")) {
            const bool request = m->property == "onRequest";
            bool& registered = request ? hasRequest_ : hasClose_;
            if (registered) error_(c, "CP3943", "Only one thread." + m->property +
                " handler is allowed. Route operations inside that callback using if or switch.");
            registered = true;
            if (request && c.arguments.size() == 1 && c.arguments[0] &&
                c.arguments[0]->kind == NodeKind::ArrowFunction) {
                const auto& callback = static_cast<const ArrowFunction&>(*c.arguments[0]);
                if (callback.params.size() == 1 && callback.params[0]) {
                    RequestFlow response(safe_, error_);
                    response.thread_ = thread_;
                    response.aliases_.insert(identifier(callback.params[0]->name.get()));
                    response.walk(callback.body.get(), pending);
                }
            }
            return state;
        }
        bool exposed = false;
        for (const auto& a : c.arguments) {
            state = walk(a.get(), state);
            if (aliases_.count(identifier(a.get()))) escaped_ = exposed = true;
        }
        if (m && (m->property == "return" || m->property == "reject")) {
            if (guarded_.count(name) || (aliases_.count(name) && state == pending))
                safe_.insert(c.nodeId);
            guarded_.clear();
            if (!aliases_.count(name)) return escaped_ ? uncertain : state;
            if (state != pending) {
                error_(c, "CP3944", "This request may already be settled. A request can only be answered once. Check if (!" +
                    name + ".settled) before calling " + name + "." + m->property +
                    "(...). Recheck after a suspension when another callback can respond.");
            }
            return answered;
        }
        // An unknown call accepting the request can settle it synchronously.
        // Storing it in an array keeps the caller's current turn intact.
        guarded_.clear();
        if (exposed && (!m || m->property != "push")) return uncertain;
        return state;
    }

    int walk(const Node* node, int state) {
        if (!node || !state) return state;
        switch (node->kind) {
            case NodeKind::BlockStatement:
                for (const auto& s : static_cast<const BlockStatement&>(*node).body)
                    state = walk(s.get(), state);
                break;
            case NodeKind::expressionstatement:
                return walk(static_cast<const expressionstatement&>(*node).expression.get(), state);
            case NodeKind::CallExpr:
                return call(static_cast<const CallExpr&>(*node), state);
            case NodeKind::VariableDeclaration:
                for (const auto& d : static_cast<const VariableDeclaration&>(*node).declarations) {
                    state = walk(d->init.get(), state);
                    const auto local = identifier(d->id.get());
                    if (aliases_.count(identifier(d->init.get()))) aliases_.insert(local);
                    else aliases_.erase(local);
                    if (guarded_.count(identifier(d->init.get()))) guarded_.insert(local);
                    else guarded_.erase(local);
                }
                break;
            case NodeKind::AwaitExpr:
                state = walk(static_cast<const AwaitExpr&>(*node).argument.get(), state);
                guarded_.clear();
                if (escaped_) state = uncertain;
                break;
            case NodeKind::ArrowFunction: {
                RequestFlow nested(*this);
                nested.guarded_.clear();
                nested.escaped_ = true;
                nested.walk(static_cast<const ArrowFunction&>(*node).body.get(), uncertain);
                escaped_ = true;
                break;
            }
            case NodeKind::WhileStatement:
            case NodeKind::DoWhileStatement:
            case NodeKind::ForStatement:
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement: {
                const Node* body = nullptr;
                if (node->kind == NodeKind::ForStatement)
                    body = static_cast<const ForStatement&>(*node).body.get();
                else if (node->kind == NodeKind::WhileStatement)
                    body = static_cast<const WhileStatement&>(*node).body.get();
                else if (node->kind == NodeKind::DoWhileStatement)
                    body = static_cast<const DoWhileStatement&>(*node).body.get();
                else if (node->kind == NodeKind::ForInStatement)
                    body = static_cast<const ForInStatement&>(*node).body.get();
                else body = static_cast<const ForOfStatement&>(*node).body.get();
                guarded_.clear();
                state |= walk(body, uncertain);
                guarded_.clear();
                break;
            }
            case NodeKind::AssignmentExpr: {
                const auto& assign = static_cast<const AssignmentExpr&>(*node);
                state = walk(assign.value.get(), state);
                const auto lhs = identifier(assign.target.get());
                aliases_.erase(lhs);
                guarded_.erase(lhs);
                if (aliases_.count(identifier(assign.value.get()))) escaped_ = true;
                if (assign.target && assign.target->kind == NodeKind::MemberExpr) {
                    const auto& member = static_cast<const MemberExpr&>(*assign.target);
                    if (member.property == "settled" && aliases_.count(identifier(member.object.get())))
                        error_(member, "CP3941", "request.settled is read-only. Respond with request.return(value) or request.reject(error).");
                }
                break;
            }
            case NodeKind::IfStatement: {
                const auto& i = static_cast<const IfStatement&>(*node);
                const Expr* test = i.condition.get();
                bool inverted = false;
                if (test && test->kind == NodeKind::UnaryExpr &&
                    static_cast<const UnaryExpr&>(*test).op == UnaryOp::Not) {
                    test = static_cast<const UnaryExpr&>(*test).operand.get();
                    inverted = true;
                }
                int yes = state, no = state;
                std::string checked;
                if (test && test->kind == NodeKind::MemberExpr) {
                    const auto& m = static_cast<const MemberExpr&>(*test);
                    if (m.property == "settled") checked = identifier(m.object.get());
                    if (!checked.empty() && aliases_.count(checked)) {
                        yes &= inverted ? pending : answered;
                        no &= inverted ? answered : pending;
                    }
                }
                const auto before = aliases_;
                const auto guards = guarded_;
                if (inverted && !checked.empty()) guarded_.insert(checked);
                yes = walk(i.thenBranch.get(), yes);
                const auto thenGuards = guarded_;
                aliases_ = before;
                guarded_ = guards;
                if (!inverted && !checked.empty()) guarded_.insert(checked);
                no = walk(i.elseBranch.get(), no);
                aliases_ = before;
                if (!no) guarded_ = thenGuards;
                else if (yes) {
                    for (auto it = guarded_.begin(); it != guarded_.end();) {
                        if (!thenGuards.count(*it)) it = guarded_.erase(it);
                        else ++it;
                    }
                }
                return yes | no;
            }
            case NodeKind::SwitchStatement: {
                int joined = 0, fallthrough = 0;
                bool complete = false;
                for (const auto& c : static_cast<const SwitchStatement&>(*node).cases) {
                    complete |= c->isDefault;
                    fallthrough |= state;
                    for (const auto& s : c->statements) {
                        if (s->kind == NodeKind::BreakStatement) {
                            joined |= fallthrough;
                            fallthrough = 0;
                            break;
                        }
                        fallthrough = walk(s.get(), fallthrough);
                    }
                }
                return joined | fallthrough | (complete ? 0 : state);
            }
            case NodeKind::TryStatement: {
                const auto& t = static_cast<const TryStatement&>(*node);
                int after = walk(t.tryBlock.get(), state);
                if (t.handler) after |= walk(t.handler->body.get(), state | after);
                return walk(t.finallyBlock.get(), after);
            }
            case NodeKind::ReturnStatement:
                walk(static_cast<const ReturnStatement&>(*node).argument.get(), state);
                return 0;
            case NodeKind::ThrowStatement:
                return 0;
            default:
                break;
        }
        return state;
    }
};

}  // namespace cp3::parallel_detail
