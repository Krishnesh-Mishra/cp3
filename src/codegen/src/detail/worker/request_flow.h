// Single-reply checking for an onRequest callback. A join takes the union
// of the states on incoming paths. Checking !req.settled narrows the set.
#pragma once

#include <functional>
#include <string>
#include <unordered_set>
#include "cp3/core/ast.hpp"

namespace cp3::detail {

class RequestFlow {
public:
    using Error = std::function<void(const Node&, const std::string&, const std::string&)>;
    explicit RequestFlow(Error error) : error_(std::move(error)) {}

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
    Error error_;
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
            if (request && c.arguments.size() == 1 && c.arguments[0]->kind == NodeKind::ArrowFunction) {
                const auto& callback = static_cast<const ArrowFunction&>(*c.arguments[0]);
                if (callback.params.size() == 1) {
                    RequestFlow response(error_);
                    response.thread_ = thread_;
                    response.aliases_.insert(identifier(callback.params[0]->name.get()));
                    response.walk(callback.body.get(), pending);
                }
            }
            return state;
        }
        if (aliases_.empty()) return state;
        for (const auto& a : c.arguments) {
            state = walk(a.get(), state);
            if (aliases_.count(identifier(a.get()))) escaped_ = true;
        }
        if (m && aliases_.count(name) && (m->property == "return" || m->property == "reject")) {
            if (state != pending) {
                error_(c, "CP3944", "This request may already be settled. A request can only be answered once. Check if (!" +
                    name + ".settled) before calling " + name + "." + m->property +
                    "(...). Recheck after a suspension when another callback can respond.");
            }
            return answered;
        }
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
                    if (aliases_.count(identifier(d->init.get()))) aliases_.insert(identifier(d->id.get()));
                }
                break;
            case NodeKind::AwaitExpr:
                state = walk(static_cast<const AwaitExpr&>(*node).argument.get(), state);
                if (escaped_) state = uncertain;
                break;
            case NodeKind::ArrowFunction:
                if (!aliases_.empty()) {
                    RequestFlow nested(*this);
                    nested.escaped_ = true;
                    nested.walk(static_cast<const ArrowFunction&>(*node).body.get(), uncertain);
                    escaped_ = true;
                }
                break;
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
                if (test && test->kind == NodeKind::MemberExpr) {
                    const auto& m = static_cast<const MemberExpr&>(*test);
                    if (m.property == "settled" && aliases_.count(identifier(m.object.get()))) {
                        yes &= inverted ? pending : answered;
                        no &= inverted ? answered : pending;
                    }
                }
                const auto before = aliases_;
                yes = walk(i.thenBranch.get(), yes);
                aliases_ = before;
                no = walk(i.elseBranch.get(), no);
                aliases_ = before;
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

}  // namespace cp3::detail
