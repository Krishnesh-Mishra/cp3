#pragma once

#include <algorithm>
#include <cstdint>
#include <unordered_set>

#include "cp3/host/native_bindings.hpp"

namespace cp3::detail {

// Follow the obligation attached to ONE returned registration. Declaration
// IDs distinguish aliases from unrelated shadowing declarations. A branch
// that releases or transfers ownership need not rejoin the live paths.
class CallbackFlow {
    using Aliases = std::unordered_set<std::uint32_t>;
    enum class State { Live, Settled, EscapedWithoutRelease };
    const SemaResult& sema_;

    std::uint32_t binding(const Expr* e) const {
        if (!e || e->kind != NodeKind::Identifier) return 0;
        const auto it = sema_.resolvedBindings.find(e->nodeId);
        return it == sema_.resolvedBindings.end() ? 0 : it->second;
    }

    State sequence(const StmtList& body, std::size_t start, Aliases& aliases) const {
        for (auto i = start; i < body.size(); ++i) {
            const auto state = step(body[i].get(), aliases);
            if (state != State::Live) return state;
        }
        return State::Live;
    }

    State branch(const Stmt* left, const Stmt* right, Aliases& aliases) const {
        auto other = aliases;
        const auto a = step(left, aliases);
        const auto b = step(right, other);
        if (a == State::EscapedWithoutRelease || b == State::EscapedWithoutRelease)
            return State::EscapedWithoutRelease;
        if (b == State::Settled) return a;
        if (a == State::Settled) aliases = std::move(other);
        else std::erase_if(aliases, [&](auto id) { return !other.contains(id); });
        return State::Live;
    }

    State step(const Stmt* stmt, Aliases& aliases) const {
        if (!stmt) return State::Live;
        switch (stmt->kind) {
            case NodeKind::BlockStatement:
                return sequence(static_cast<const BlockStatement&>(*stmt).body, 0, aliases);
            case NodeKind::VariableDeclaration:
                for (const auto& decl : static_cast<const VariableDeclaration&>(*stmt).declarations) {
                    if (decl && aliases.contains(binding(decl->init.get()))) aliases.insert(decl->nodeId);
                }
                break;
            case NodeKind::expressionstatement: {
                const auto* expr = static_cast<const expressionstatement&>(*stmt).expression.get();
                if (!expr) break;
                if (expr->kind == NodeKind::CallExpr) {
                    const auto& call = static_cast<const CallExpr&>(*expr);
                    if (!call.callee || call.callee->kind != NodeKind::MemberExpr) break;
                    const auto& access = static_cast<const MemberExpr&>(*call.callee);
                    if (access.property == "release" && call.arguments.empty() &&
                        aliases.contains(binding(access.object.get()))) return State::Settled;
                } else if (expr->kind == NodeKind::AssignmentExpr) {
                    const auto& assign = static_cast<const AssignmentExpr&>(*expr);
                    const bool fromAlias = aliases.contains(binding(assign.value.get()));
                    if (fromAlias && assign.target && (assign.target->kind == NodeKind::MemberExpr ||
                            assign.target->kind == NodeKind::IndexExpr)) return State::Settled;
                    const auto target = binding(assign.target.get());
                    if (fromAlias && target) aliases.insert(target);
                    else aliases.erase(target);
                }
                break;
            }
            case NodeKind::ReturnStatement:
                return aliases.contains(binding(static_cast<const ReturnStatement&>(*stmt).argument.get()))
                    ? State::Settled : State::EscapedWithoutRelease;
            case NodeKind::ThrowStatement:
            case NodeKind::ContinueStatement:
            case NodeKind::BreakStatement:
                return State::EscapedWithoutRelease;
            case NodeKind::IfStatement: {
                const auto& cond = static_cast<const IfStatement&>(*stmt);
                return branch(cond.thenBranch.get(), cond.elseBranch.get(), aliases);
            }
            case NodeKind::TryStatement: {
                const auto& attempt = static_cast<const TryStatement&>(*stmt);
                auto cleanup = aliases;
                if (step(attempt.finallyBlock.get(), cleanup) == State::Settled) return State::Settled;
                if (!attempt.handler) return step(attempt.tryBlock.get(), aliases);
                // A release can rethrow a listener error only after detaching
                // all bridges. A catch around that call owes no second release.
                if (attempt.tryBlock && attempt.tryBlock->kind == NodeKind::BlockStatement) {
                    const auto& body = static_cast<const BlockStatement&>(*attempt.tryBlock).body;
                    if (body.size() == 1 && body.front() &&
                        body.front()->kind == NodeKind::expressionstatement &&
                        step(body.front().get(), cleanup) == State::Settled) return State::Settled;
                }
                return branch(attempt.tryBlock.get(), attempt.handler->body.get(), aliases);
            }
            default: break;
        }
        return State::Live;
    }

public:
    explicit CallbackFlow(const SemaResult& sema) : sema_(sema) {}

    bool registered(const Expr* expr) const {
        if (!expr || expr->kind != NodeKind::CallExpr) return false;
        const auto* type = sema_.typeOf(expr->nodeId);
        return type && isNativeCallbackRegistrationType(*type);
    }

    bool settled(const StmtList& body, std::size_t index, std::uint32_t decl) const {
        Aliases aliases{decl};
        return sequence(body, index + 1, aliases) == State::Settled;
    }
};

}  // namespace cp3::detail
