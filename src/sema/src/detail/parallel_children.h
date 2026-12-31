// Value-level syntax shared by the alias, closure and task-flow passes.
// Type annotations and non-computed field names cannot load a binding.
#pragma once

#include "cp3/core/ast.hpp"
#include <functional>

namespace cp3::parallel_detail {
inline void children(Node& node, const std::function<void(Node*)>& visit) {
    auto one = [&](auto& child) { if (child) visit(child.get()); };
    auto many = [&](auto& list) { for (auto& item : list) one(item); };
    switch (node.kind) {
        case NodeKind::Program: {
            auto& value = static_cast<Program&>(node);
            many(value.body);
            break;
        }
        case NodeKind::BlockStatement: {
            auto& value = static_cast<BlockStatement&>(node);
            many(value.body);
            break;
        }
        case NodeKind::VariableDeclaration: {
            auto& value = static_cast<VariableDeclaration&>(node);
            many(value.declarations);
            break;
        }
        case NodeKind::VariableDeclarator: {
            auto& value = static_cast<VariableDeclarator&>(node);
            one(value.id);
            one(value.init);
            break;
        }
        case NodeKind::expressionstatement: {
            auto& value = static_cast<expressionstatement&>(node);
            one(value.expression);
            break;
        }
        case NodeKind::ExportDeclaration: {
            auto& value = static_cast<ExportDeclaration&>(node);
            one(value.declaration);
            one(value.defaultExpr);
            break;
        }
        case NodeKind::ReturnStatement: {
            auto& value = static_cast<ReturnStatement&>(node);
            one(value.argument);
            break;
        }
        case NodeKind::ThrowStatement: {
            auto& value = static_cast<ThrowStatement&>(node);
            one(value.argument);
            break;
        }
        case NodeKind::LabeledStatement: {
            auto& value = static_cast<LabeledStatement&>(node);
            one(value.body);
            break;
        }
        case NodeKind::IfStatement: {
            auto& value = static_cast<IfStatement&>(node);
            one(value.condition);
            one(value.thenBranch);
            one(value.elseBranch);
            break;
        }
        case NodeKind::SwitchStatement: {
            auto& value = static_cast<SwitchStatement&>(node);
            one(value.discriminant);
            many(value.cases);
            break;
        }
        case NodeKind::SwitchCase: {
            auto& value = static_cast<SwitchCase&>(node);
            one(value.test);
            many(value.statements);
            break;
        }
        case NodeKind::TryStatement: {
            auto& value = static_cast<TryStatement&>(node);
            one(value.tryBlock);
            one(value.handler);
            one(value.finallyBlock);
            break;
        }
        case NodeKind::CatchClause: {
            auto& value = static_cast<CatchClause&>(node);
            one(value.param);
            one(value.body);
            break;
        }
        case NodeKind::WhileStatement: {
            auto& value = static_cast<WhileStatement&>(node);
            one(value.condition);
            one(value.body);
            break;
        }
        case NodeKind::DoWhileStatement: {
            auto& value = static_cast<DoWhileStatement&>(node);
            one(value.body);
            one(value.condition);
            break;
        }
        case NodeKind::ForStatement: {
            auto& value = static_cast<ForStatement&>(node);
            one(value.init);
            one(value.condition);
            one(value.body);
            one(value.update);
            break;
        }
        case NodeKind::ForOfStatement: {
            auto& value = static_cast<ForOfStatement&>(node);
            one(value.right);
            one(value.left);
            one(value.body);
            break;
        }
        case NodeKind::ForInStatement: {
            auto& value = static_cast<ForInStatement&>(node);
            one(value.right);
            one(value.left);
            one(value.body);
            break;
        }
        case NodeKind::ClassDeclaration: {
            auto& value = static_cast<ClassDeclaration&>(node);
            many(value.members);
            break;
        }
        case NodeKind::MethodDeclaration: {
            auto& value = static_cast<MethodDeclaration&>(node);
            many(value.params);
            one(value.body);
            break;
        }
        case NodeKind::ConstructorDeclaration: {
            auto& value = static_cast<ConstructorDeclaration&>(node);
            many(value.params);
            one(value.body);
            break;
        }
        case NodeKind::AccessorDeclaration: {
            auto& value = static_cast<AccessorDeclaration&>(node);
            many(value.params);
            one(value.body);
            break;
        }
        case NodeKind::PropertyDeclaration: {
            auto& value = static_cast<PropertyDeclaration&>(node);
            one(value.initializer);
            break;
        }
        case NodeKind::StaticBlock: {
            auto& value = static_cast<StaticBlock&>(node);
            one(value.body);
            break;
        }
        case NodeKind::FunctionDeclaration: {
            auto& value = static_cast<FunctionDeclaration&>(node);
            many(value.params);
            one(value.body);
            break;
        }
        case NodeKind::ArrowFunction: {
            auto& value = static_cast<ArrowFunction&>(node);
            many(value.params);
            one(value.body);
            break;
        }
        case NodeKind::Parameter: {
            auto& value = static_cast<Parameter&>(node);
            one(value.name);
            one(value.defaultValue);
            break;
        }
        case NodeKind::ArrayPattern: {
            auto& value = static_cast<ArrayPattern&>(node);
            many(value.elements);
            one(value.rest);
            break;
        }
        case NodeKind::ObjectPattern: {
            auto& value = static_cast<ObjectPattern&>(node);
            many(value.properties);
            one(value.rest);
            break;
        }
        case NodeKind::ObjectPatternProperty: {
            auto& value = static_cast<ObjectPatternProperty&>(node);
            if (value.computed) one(value.key);
            one(value.value);
            break;
        }
        case NodeKind::RestElement: {
            auto& value = static_cast<RestElement&>(node);
            one(value.argument);
            break;
        }
        case NodeKind::AssignmentPattern: {
            auto& value = static_cast<AssignmentPattern&>(node);
            one(value.left);
            one(value.right);
            break;
        }
        case NodeKind::ObjectLiteral: {
            auto& value = static_cast<ObjectLiteral&>(node);
            many(value.properties);
            break;
        }
        case NodeKind::ObjectProperty: {
            auto& value = static_cast<ObjectProperty&>(node);
            if (value.computed) one(value.key);
            one(value.value);
            break;
        }
        case NodeKind::ArrayLiteral: {
            auto& value = static_cast<ArrayLiteral&>(node);
            many(value.elements);
            break;
        }
        case NodeKind::TemplateLiteral: {
            auto& value = static_cast<TemplateLiteral&>(node);
            many(value.expressions);
            break;
        }
        case NodeKind::MemberExpr: {
            auto& value = static_cast<MemberExpr&>(node);
            one(value.object);
            break;
        }
        case NodeKind::IndexExpr: {
            auto& value = static_cast<IndexExpr&>(node);
            one(value.object);
            one(value.index);
            break;
        }
        case NodeKind::CallExpr: {
            auto& value = static_cast<CallExpr&>(node);
            one(value.callee);
            many(value.arguments);
            break;
        }
        case NodeKind::NewExpr: {
            auto& value = static_cast<NewExpr&>(node);
            one(value.callee);
            many(value.arguments);
            break;
        }
        case NodeKind::UnaryExpr: {
            auto& value = static_cast<UnaryExpr&>(node);
            one(value.operand);
            break;
        }
        case NodeKind::UpdateExpr: {
            auto& value = static_cast<UpdateExpr&>(node);
            one(value.operand);
            break;
        }
        case NodeKind::BinaryExpr: {
            auto& value = static_cast<BinaryExpr&>(node);
            one(value.left);
            one(value.right);
            break;
        }
        case NodeKind::LogicalExpr: {
            auto& value = static_cast<LogicalExpr&>(node);
            one(value.left);
            one(value.right);
            break;
        }
        case NodeKind::ConditionalExpr: {
            auto& value = static_cast<ConditionalExpr&>(node);
            one(value.condition);
            one(value.whenTrue);
            one(value.whenFalse);
            break;
        }
        case NodeKind::AssignmentExpr: {
            auto& value = static_cast<AssignmentExpr&>(node);
            one(value.target);
            one(value.value);
            break;
        }
        case NodeKind::AwaitExpr: {
            auto& value = static_cast<AwaitExpr&>(node);
            one(value.argument);
            break;
        }
        case NodeKind::RangeExpr: {
            auto& value = static_cast<RangeExpr&>(node);
            one(value.start);
            one(value.end);
            break;
        }
        case NodeKind::AsExpr: {
            auto& value = static_cast<AsExpr&>(node);
            one(value.expression);
            break;
        }
        case NodeKind::NonNullExpr: {
            auto& value = static_cast<NonNullExpr&>(node);
            one(value.expression);
            break;
        }
        case NodeKind::WeakExpr: {
            auto& value = static_cast<WeakExpr&>(node);
            one(value.value);
            break;
        }
        case NodeKind::SpreadElement: {
            auto& value = static_cast<SpreadElement&>(node);
            one(value.argument);
            break;
        }
        default: break;
    }
}
}  // namespace cp3::parallel_detail
