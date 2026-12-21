// A recursive field type need not produce a cycle. If all object edges are
// installed only by a constructor copying older arguments, each edge strictly
// decreases allocation age. Sharing (including the same child in many slots)
// is fine. Strong reference counting is sufficient for such a DAG.
#include "detail/class/construction_dag.h"
#include "detail/class/structural_walk.h"
#include "emit/class/auto_weak.h"

#include <algorithm>
#include <unordered_set>

namespace cp3::detail {
namespace {

bool scalar(const Type& t) {
    return t.kind == TypeKind::Native || t.kind == TypeKind::F64 ||
           t.kind == TypeKind::String || t.kind == TypeKind::Boolean ||
           t.kind == TypeKind::Enum ||
           (t.kind == TypeKind::Literal && (t.literalBase == TypeKind::F64 ||
            t.literalBase == TypeKind::Boolean || t.literalBase == TypeKind::String));
}

bool recordField(const Type& t, const std::string& self) {
    if (scalar(t) || t.kind == TypeKind::Undefined || t.kind == TypeKind::Null) return true;
    if (t.kind == TypeKind::Class) return t.name == self && t.parts.empty();
    if (t.kind != TypeKind::Union && t.kind != TypeKind::Nullable) return false;
    return !t.parts.empty() && std::all_of(t.parts.begin(), t.parts.end(),
        [&](const Type& v) { return recordField(v, self); });
}

bool simpleParams(const ParamList& params) {
    return std::all_of(params.begin(), params.end(), [](const auto& p) {
        return p && p->name && p->name->kind == NodeKind::Identifier && !p->isRef &&
               !p->optional && !p->isRest && !p->defaultValue &&
               p->access == AccessModifier::None && !p->isReadonly;
    });
}

bool constructionOnly(const ClassModel& model, const SemaResult& sema) {
    // The local representation adds a type stamp and an edge visitor.
    const auto conflicts = [](const std::string& name) {
        return name == "cp3_dag_release" || name == "cp3_type_id";
    };
    if (conflicts(model.structName)) return false;
    if (!model.decl || !model.membersCollected || model.decl->isAbstract ||
        model.local || model.builtin || model.decl->isExported || model.decl->extendsType ||
        model.decl->extendsExpr || !model.decl->implementsTypes.empty() ||
        !model.decl->decorators.empty() || !model.decl->typeParams.empty()) return false;
    const ConstructorDeclaration* ctor = nullptr;
    std::unordered_set<std::string> fields;
    for (const auto& m : model.members) {
        if (m.ctor && !ctor && m.ctor->decorators.empty()) { ctor = m.ctor; continue; }
        if (!m.field || conflicts(m.name) || m.field->computed || !m.field->decorators.empty() ||
            m.field->initializer || m.isStatic || m.isWeak ||
            isAutoWeakField(sema, model, m.name) || !recordField(m.type, model.name))
            return false;
        fields.insert(m.name);
    }
    // Model collection may coalesce/omit an AST member (or overload). Do
    // not certify a body, computed key, or decorator that wasn't inspected.
    if (model.decl->members.size() != fields.size() + 1 || !ctor || !ctor->body ||
        ctor->body->kind != NodeKind::BlockStatement || !simpleParams(ctor->params)) return false;
    std::unordered_set<std::uint32_t> params;
    for (const auto& p : ctor->params) params.insert(p->nodeId);
    for (const auto& st : static_cast<const BlockStatement&>(*ctor->body).body) {
        if (!st || st->kind != NodeKind::expressionstatement) return false;
        const auto* e = static_cast<const expressionstatement&>(*st).expression.get();
        if (!e || e->kind != NodeKind::AssignmentExpr) return false;
        const auto& a = static_cast<const AssignmentExpr&>(*e);
        if (a.op != AssignOp::Assign || !a.target || a.target->kind != NodeKind::MemberExpr ||
            !a.value || a.value->kind != NodeKind::Identifier) return false;
        const auto& field = static_cast<const MemberExpr&>(*a.target);
        if (field.optional || !field.object || field.object->kind != NodeKind::ThisExpr ||
            !fields.contains(field.property)) return false;
        const auto binding = sema.resolvedBindings.find(a.value->nodeId);
        if (binding == sema.resolvedBindings.end() || !params.contains(binding->second)) return false;
    }
    return true;
}

// Positive grammar for the rest of the unit; StructuralWalk does not
// descend arbitrary declarations or every future AST node. Never infer
// immutability merely from not seeing a MemberExpr assignment. For example,
// ref parameters, native calls, computed stores and destructuring can all
// reach a field without writing it in that spelling.
class ClosedUses final : public StructuralWalk {
public:
    ClosedUses(const ClassModel& cls, const SemaResult& sem, bool parse)
        : model(cls), sema(sem), intrinsicParseTo(parse) {}
    bool ok = true;
    std::unordered_set<std::uint32_t> functions, scalarModules;
private:
    const ClassModel& model;
    const SemaResult& sema;
    bool intrinsicParseTo;
    bool scalarArgs(const ExprList& args) const {
        return std::all_of(args.begin(), args.end(), [&](const ExprPtr& e) {
            const auto* type = e ? sema.typeOf(e->nodeId) : nullptr;
            return type && scalar(*type);
        });
    }
    bool callOK(const CallExpr& c) const {
        if (!c.callee || c.optional) return false;
        if (c.callee->kind == NodeKind::Identifier) {
            const auto& id = static_cast<const Identifier&>(*c.callee);
            const auto it = sema.resolvedBindings.find(id.nodeId);
            if (it != sema.resolvedBindings.end()) return functions.contains(it->second);
            return intrinsicParseTo && id.name == "parseTo" && scalarArgs(c.arguments);
        }
        if (c.callee->kind != NodeKind::MemberExpr || !scalarArgs(c.arguments)) return false;
        const auto& m = static_cast<const MemberExpr&>(*c.callee);
        if (!m.object || m.optional || m.object->kind != NodeKind::Identifier) return false;
        const auto it = sema.resolvedBindings.find(m.object->nodeId);
        return it != sema.resolvedBindings.end() && scalarModules.contains(it->second);
    }
    static bool plainBindings(const VariableDeclaration& d) {
        return std::all_of(d.declarations.begin(), d.declarations.end(), [](const auto& b) {
            return b && b->id && b->id->kind == NodeKind::Identifier;
        });
    }
    bool onNode(const Node& n) override {
        switch (n.kind) {
            case NodeKind::Identifier: case NodeKind::NumberLiteral: case NodeKind::StringLiteral:
            case NodeKind::BoolLiteral: case NodeKind::NullLiteral: case NodeKind::UndefinedLiteral:
            case NodeKind::MemberExpr: case NodeKind::IndexExpr: case NodeKind::LogicalExpr:
            case NodeKind::ConditionalExpr: case NodeKind::TemplateLiteral:
            case NodeKind::BlockStatement: case NodeKind::expressionstatement:
            case NodeKind::IfStatement: case NodeKind::SwitchStatement:
            case NodeKind::WhileStatement: case NodeKind::DoWhileStatement:
            case NodeKind::ReturnStatement: case NodeKind::ThrowStatement: case NodeKind::EmptyStatement:
            case NodeKind::BreakStatement: case NodeKind::ContinueStatement: return false;
            case NodeKind::BinaryExpr:
                ok = static_cast<const BinaryExpr&>(n).op != BinaryOp::Instanceof; break;
            case NodeKind::UnaryExpr:
                ok = static_cast<const UnaryExpr&>(n).op != UnaryOp::Delete; break;
            case NodeKind::VariableDeclaration:
                ok = plainBindings(static_cast<const VariableDeclaration&>(n)); break;
            case NodeKind::ForStatement: {
                // StructuralWalk descends directly into a header declaration;
                // require its simple binding explicitly, just like block locals.
                const auto& f = static_cast<const ForStatement&>(n);
                ok = !f.init || f.init->kind != NodeKind::VariableDeclaration ||
                     plainBindings(static_cast<const VariableDeclaration&>(*f.init));
                break;
            }
            case NodeKind::AssignmentExpr: {
                const auto& a = static_cast<const AssignmentExpr&>(n);
                // Rebinding a scalar or an existing record changes no
                // object edge. Never rebind to another effectful callable.
                const auto* rhs = a.value ? sema.typeOf(a.value->nodeId) : nullptr;
                ok = a.target && a.target->kind == NodeKind::Identifier && rhs && recordField(*rhs, model.name);
                break;
            }
            case NodeKind::UpdateExpr: {
                const auto& u = static_cast<const UpdateExpr&>(n);
                ok = u.operand && u.operand->kind == NodeKind::Identifier; break;
            }
            case NodeKind::CallExpr: ok = callOK(static_cast<const CallExpr&>(n)); break;
            case NodeKind::NewExpr: {
                const auto& e = static_cast<const NewExpr&>(n);
                const auto* t = sema.typeOf(n.nodeId);
                ok = e.callee && e.callee->kind == NodeKind::Identifier && t &&
                     t->kind == TypeKind::Class && (t->name == model.name ||
                     (t->name == "Error" && scalarArgs(e.arguments)));
                break;
            }
            default: ok = false; break;
        }
        return !ok;
    }
};

} // namespace

bool isPrivateConstructionDag(const Program& program, const SemaResult& sema,
                              const ClassModel& model, bool intrinsicParseTo) {
    if (!constructionOnly(model, sema)) return false;
    ClosedUses scan(model, sema, intrinsicParseTo);
    bool ownsClass = false;
    for (const auto& s : program.body) {
        if (!s) return false;
        if (s->kind == NodeKind::ClassDeclaration) {
            if (s.get() != model.decl || ownsClass) return false;
            ownsClass = true;
        } else if (s->kind == NodeKind::ImportDeclaration) {
            const auto& i = static_cast<const ImportDeclaration&>(*s);
            if (i.kind != ImportKind::Default && i.kind != ImportKind::Namespace) return false;
            if (i.source == "std/console" || i.source == "std/math") scan.scalarModules.insert(i.nodeId);
            else if (i.source != "std/process") return false;
        } else if (s->kind == NodeKind::FunctionDeclaration) {
            const auto& f = static_cast<const FunctionDeclaration&>(*s);
            if (!f.body || f.isAsync || f.isExported || !simpleParams(f.params) ||
                !f.typeParams.empty()) return false;
            scan.functions.insert(f.nodeId);
        }
    }
    if (!ownsClass) return false;
    for (const auto& s : program.body) {
        if (s->kind == NodeKind::ClassDeclaration || s->kind == NodeKind::ImportDeclaration) continue;
        if (s->kind == NodeKind::FunctionDeclaration)
            scan.walk(*static_cast<const FunctionDeclaration&>(*s).body);
        else scan.walk(*s);
        if (!scan.ok) return false;
    }
    return true;
}
} // namespace cp3::detail
