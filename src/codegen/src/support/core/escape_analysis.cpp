// =============================================================================
// src/codegen/src/support/core/escape_analysis.cpp - conservative local-object
// escape analysis and stack-allocation sites.
//
// This first lowering handles freshly constructed user classes whose only
// references are reads of primitive fields in the defining frame. All other
// shapes retain Ref<T>/make_shared. The intentionally narrow proof is a safe
// base for extending escape facts to aggregates and closures.
// =============================================================================
#include "detail/generator/generator.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <string>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "cp3/host/native_types.hpp"

#include "detail/class/class_model.h"
#include "detail/class/construction_dag.h"
#include "detail/class/structural_walk.h"
#include "detail/generator/family.h"
#include "detail/generator/type_map.h"

namespace cp3 {
namespace {

struct ObjectUse {
    std::uint32_t identifier = 0;
    const MemberExpr* member = nullptr;
    int frame = 0;
};

struct IndexUse {
    std::uint32_t identifier = 0;
    std::uint32_t expression = 0;
    int frame = 0;
    bool optional = false;
};

struct ReturnUse {
    std::uint32_t identifier = 0;
    int frame = 0;
    // Enclosing frame node id (the FunctionDeclaration/ArrowFunction node, 0
    // at module scope): frame ints alone cannot tell two top-level functions
    // apart (both are frame 1), and the fresh-return lane keys on the owner.
    std::uint32_t owner = 0;
};

struct MethodUse {
    std::uint32_t identifier = 0;
    const CallExpr* call = nullptr;
    const MemberExpr* member = nullptr;
    int frame = 0;
};

struct CallArgUse {
    std::uint32_t identifier = 0;
    const CallExpr* call = nullptr;
    std::size_t argument = 0;
    int frame = 0;
};

struct MemberWrite {
    const MemberExpr* member = nullptr;
    int frame = 0;
};

struct IndexedMemberUse {
    std::uint32_t index = 0;
    const MemberExpr* member = nullptr;
    int frame = 0;
};

// One field write through an index (`arr[i].field = v` / `arr[i].field++`):
// the depth-1 member target rooted at an index expression. Element writes
// (`arr[i] = v`) are tracked separately (`indexedElementWrites` below) and
// keep rejecting the value-array lowering outright. `statementTop` marks a
// write that is the direct expression of an expression statement -- the
// only shape the statement-level writeback in emit/decl/stmt.cpp rewrites;
// a nested write keeps the owning-handle lowering (fail closed).
struct IndexedFieldWrite {
    const MemberExpr* member = nullptr;
    const AssignmentExpr* assignment = nullptr;
    const UpdateExpr* update = nullptr;
    int frame = 0;
    bool statementTop = false;
};

// One element write through an index (`arr[i] = v` / `arr[i] += v` /
// `arr[i]++`): the fixed-size scalar literal lane in
// analyzeEscapeAllocations admits a write only when it is a plain `=`
// assignment that is the direct expression of an expression statement --
// the one shape the statement emitter (emit/decl/stmt.cpp) rewrites to a
// checked write against the proven-local vector. Every other element
// write (compound/update/nested, optional index, cross-frame) keeps the
// owning-handle lowering (fail closed).
struct IndexedElementWrite {
    const AssignmentExpr* assignment = nullptr;
    const UpdateExpr* update = nullptr;
    const IndexExpr* index = nullptr;
    int frame = 0;
    bool statementTop = false;
};

struct AllocationCandidate {
    const VariableDeclarator* declaration = nullptr;
    const NewExpr* construction = nullptr;
    bool array = false;
    int frame = 0;
    std::uint32_t owner = 0;
};

struct AliasCandidate {
    const VariableDeclarator* declaration = nullptr;
    std::uint32_t binding = 0;
    std::uint32_t sourceBinding = 0;
    std::uint32_t sourceUse = 0;
    int frame = 0;
};

// Collects the node ids of every identifier read/written in a subtree. Used
// to mark the reads that sit inside a loop statement, so a single textual use
// inside a loop is never mistaken for a last use (it executes repeatedly).
class IdentifierNodeCollector final : public detail::StructuralWalk {
public:
    std::unordered_set<std::uint32_t> identifiers;

protected:
    void readIdentifier(const Identifier& id) override {
        identifiers.insert(id.nodeId);
    }
};

class EscapeScan final : public detail::StructuralWalk {
public:
    explicit EscapeScan(const SemaResult& sema) : sema_(sema) {}
    std::unordered_map<std::string, AllocationCandidate> candidates;
    std::vector<AliasCandidate> aliases;
    std::unordered_set<std::uint32_t> writtenBindings;
    std::unordered_map<std::string, std::vector<std::pair<std::uint32_t, int>>> uses;
    std::unordered_map<std::string, std::vector<ObjectUse>> memberUses;
    std::unordered_map<std::string, std::vector<IndexUse>> indexUses;
    std::unordered_map<std::string, std::vector<ReturnUse>> returnUses;
    std::unordered_map<std::string, std::vector<MethodUse>> methodUses;
    std::unordered_map<std::string, std::vector<CallArgUse>> callArgUses;
    std::unordered_map<std::string, std::vector<MemberWrite>> memberWrites;
    std::unordered_map<std::string, std::vector<IndexedMemberUse>>
        indexedMemberUses;
    std::unordered_map<std::uint32_t, const CallExpr*> indexedCalls;
    std::unordered_map<std::uint32_t, const VariableDeclarator*> indexBindings;
    std::unordered_set<std::uint32_t> directCalleeUses;
    std::unordered_set<std::string> indexedMemberWrites;
    std::unordered_set<std::string> indexedElementWrites;
    std::unordered_map<std::string, std::vector<IndexedFieldWrite>>
        indexedFieldWrites;
    // Per-write detail behind `indexedElementWrites` (binding key -> writes)
    // for the fixed-size scalar literal lane's write classification.
    std::unordered_map<std::string, std::vector<IndexedElementWrite>>
        indexedElementWriteList;
    // Bindings named inside a destructuring-assignment target or under
    // `delete` on an index: writes the plain target walk cannot classify
    // (fail closed for the fixed-size literal lane). A pattern target
    // anywhere also sets `sawPatternWrite`, which rejects the lane
    // unit-wide: the collector cannot prove it saw every index a pattern
    // target writes through.
    std::unordered_set<std::string> opaqueIndexedWrites;
    bool sawPatternWrite = false;
    std::unordered_set<std::uint32_t> statementTopExprs;
    std::unordered_set<std::uint32_t> loopReadIds;

protected:
    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::WhileStatement ||
            node.kind == NodeKind::DoWhileStatement ||
            node.kind == NodeKind::ForStatement ||
            node.kind == NodeKind::ForOfStatement ||
            node.kind == NodeKind::ForInStatement) {
            IdentifierNodeCollector collector;
            collector.walk(node);
            loopReadIds.insert(collector.identifiers.begin(),
                               collector.identifiers.end());
        }
        if (node.kind == NodeKind::VariableDeclaration) {
            const auto& declaration = static_cast<const VariableDeclaration&>(node);
            if (declaration.kind == VarKind::Const) {
                for (const auto& binding : declaration.declarations) {
                    if (!binding || !binding->id ||
                        binding->id->kind != NodeKind::Identifier || !binding->init ||
                        binding->init->kind != NodeKind::IndexExpr) continue;
                    const auto& index = static_cast<const IndexExpr&>(*binding->init);
                    if (!index.optional) indexBindings.emplace(index.nodeId, binding.get());
                }
            }
        } else if (node.kind == NodeKind::MemberExpr) {
            const auto& member = static_cast<const MemberExpr&>(node);
            if (member.object && member.object->kind == NodeKind::Identifier) {
                const auto& id = static_cast<const Identifier&>(*member.object);
                memberUses[key(id)].push_back({id.nodeId, &member, frame_});
            } else if (member.object && member.object->kind == NodeKind::IndexExpr) {
                const auto& index = static_cast<const IndexExpr&>(*member.object);
                if (index.object && index.object->kind == NodeKind::Identifier) {
                    const auto& id = static_cast<const Identifier&>(*index.object);
                    indexedMemberUses[key(id)].push_back(
                        {index.nodeId, &member, frame_});
                }
            }
        } else if (node.kind == NodeKind::IndexExpr) {
            const auto& index = static_cast<const IndexExpr&>(node);
            if (index.object && index.object->kind == NodeKind::Identifier) {
                const auto& id = static_cast<const Identifier&>(*index.object);
                indexUses[key(id)].push_back({id.nodeId, index.nodeId, frame_, index.optional});
            }
        } else if (node.kind == NodeKind::CallExpr) {
            const auto& call = static_cast<const CallExpr&>(node);
            if (call.callee && call.callee->kind == NodeKind::Identifier &&
                !call.optional &&
                std::none_of(call.arguments.begin(), call.arguments.end(),
                             [](const ExprPtr& arg) {
                                 return arg && arg->kind == NodeKind::SpreadElement;
                             })) {
                directCalleeUses.insert(call.callee->nodeId);
            }
            for (std::size_t i = 0; i < call.arguments.size(); ++i) {
                const Expr* argument = call.arguments[i].get();
                if (argument && argument->kind == NodeKind::Identifier) {
                    const auto& id = static_cast<const Identifier&>(*argument);
                    callArgUses[key(id)].push_back({id.nodeId, &call, i, frame_});
                }
            }
            if (call.callee && call.callee->kind == NodeKind::MemberExpr) {
                const auto& member = static_cast<const MemberExpr&>(*call.callee);
                if (member.object && member.object->kind == NodeKind::Identifier) {
                    const auto& id = static_cast<const Identifier&>(*member.object);
                    methodUses[key(id)].push_back(
                        {id.nodeId, &call, &member, frame_});
                } else if (member.object && member.object->kind == NodeKind::IndexExpr) {
                    indexedCalls.emplace(member.nodeId, &call);
                }
            }
        } else if (node.kind == NodeKind::expressionstatement) {
            // `onNode` runs before the descent, so recording the direct
            // expression here lets the assignment/update arm below classify
            // its target as statement-top when the arm fires moments later.
            const auto& es =
                static_cast<const expressionstatement&>(node);
            if (es.expression &&
                (es.expression->kind == NodeKind::AssignmentExpr ||
                 es.expression->kind == NodeKind::UpdateExpr)) {
                statementTopExprs.insert(es.expression->nodeId);
            }
        } else if (node.kind == NodeKind::AssignmentExpr) {
            const auto& assignment = static_cast<const AssignmentExpr&>(node);
            markMemberWrite(assignment.target.get(), &assignment, nullptr);
        } else if (node.kind == NodeKind::UpdateExpr) {
            const auto& update = static_cast<const UpdateExpr&>(node);
            markMemberWrite(update.operand.get(), nullptr, &update);
        } else if (node.kind == NodeKind::UnaryExpr) {
            const auto& unary = static_cast<const UnaryExpr&>(node);
            if (unary.op == UnaryOp::Delete && unary.operand &&
                unary.operand->kind == NodeKind::IndexExpr) {
                const auto& index =
                    static_cast<const IndexExpr&>(*unary.operand);
                if (index.object &&
                    index.object->kind == NodeKind::Identifier) {
                    opaqueIndexedWrites.insert(
                        key(static_cast<const Identifier&>(*index.object)));
                }
            }
        } else if (node.kind == NodeKind::ReturnStatement) {
            const auto& ret = static_cast<const ReturnStatement&>(node);
            if (ret.argument && ret.argument->kind == NodeKind::Identifier) {
                const auto& id = static_cast<const Identifier&>(*ret.argument);
                returnUses[key(id)].push_back({id.nodeId, frame_, currentOwner()});
            }
        }
        return false;
    }

    void readIdentifier(const Identifier& id) override {
        uses[key(id)].push_back({id.nodeId, frame_});
    }

    void writeIdentifier(const Identifier& id) override {
        const auto binding = sema_.resolvedBindings.find(id.nodeId);
        if (binding != sema_.resolvedBindings.end()) {
            writtenBindings.insert(binding->second);
        }
    }

    void boundDeclarator(const VariableDeclarator& declaration) override {
        if (!declaration.id || declaration.id->kind != NodeKind::Identifier ||
            !declaration.init) {
            return;
        }
        const std::string binding = std::to_string(declaration.nodeId);
        if (declaration.init->kind == NodeKind::NewExpr) {
            const auto& construction =
                static_cast<const NewExpr&>(*declaration.init);
            candidates[binding] = {&declaration, &construction, false, frame_,
                                   currentOwner()};
        } else if (declaration.init->kind == NodeKind::ArrayLiteral) {
            // Empty and fixed-size literal arrays are both candidates: the
            // empty form feeds the stackAlloc/push lanes below, a non-empty
            // scalar form the fixed-size literal lane. Element count and
            // shape are rechecked at admission (fail closed); the existing
            // class/interface value lanes stay gated on the empty form.
            candidates[binding] = {&declaration, nullptr, true, frame_,
                                   currentOwner()};
        } else if (declaration.init->kind == NodeKind::Identifier) {
            const auto& source = static_cast<const Identifier&>(*declaration.init);
            const auto sourceBinding = sema_.resolvedBindings.find(source.nodeId);
            if (sourceBinding != sema_.resolvedBindings.end()) {
                // Allocation candidates and use maps are keyed by the
                // declarator node ID, which is also the sema binding ID.
                // Declaration identifiers are not guaranteed to have their
                // own resolvedBindings entry (only reference expressions do).
                aliases.push_back({&declaration, declaration.nodeId,
                                   sourceBinding->second, source.nodeId, frame_});
            }
        }
    }

    void enterFrame(const Node& node, const ParamList*) override {
        ++frame_;
        ownerStack_.push_back(node.nodeId);
    }
    void leaveFrame() override {
        --frame_;
        if (!ownerStack_.empty()) ownerStack_.pop_back();
    }

private:
    std::uint32_t currentOwner() const {
        return ownerStack_.empty() ? 0 : ownerStack_.back();
    }

    std::string key(const Identifier& id) const {
        const auto resolved = sema_.resolvedBindings.find(id.nodeId);
        if (resolved == sema_.resolvedBindings.end()) return "unresolved:" + id.name;
        return std::to_string(resolved->second);
    }

    void markMemberWrite(const Node* target,
                         const AssignmentExpr* assignment,
                         const UpdateExpr* update) {
        if (target && (target->kind == NodeKind::ArrayPattern ||
                       target->kind == NodeKind::ObjectPattern)) {
            // A destructuring assignment target can write elements through
            // index expressions the plain target walk does not classify.
            sawPatternWrite = true;
            IdentifierNodeCollector collector;
            collector.walk(*target);
            for (const std::uint32_t id : collector.identifiers) {
                const auto binding = sema_.resolvedBindings.find(id);
                if (binding != sema_.resolvedBindings.end()) {
                    opaqueIndexedWrites.insert(
                        std::to_string(binding->second));
                }
            }
            return;
        }
        if (target && target->kind == NodeKind::IndexExpr) {
            const auto& index = static_cast<const IndexExpr&>(*target);
            if (index.object && index.object->kind == NodeKind::Identifier) {
                const std::string binding =
                    key(static_cast<const Identifier&>(*index.object));
                indexedMemberWrites.insert(binding);
                indexedElementWrites.insert(binding);
                const std::uint32_t writeNode =
                    assignment != nullptr ? assignment->nodeId
                                          : update->nodeId;
                indexedElementWriteList[binding].push_back(
                    {assignment, update, &index, frame_,
                     statementTopExprs.count(writeNode) != 0});
            }
            return;
        }
        if (target == nullptr || target->kind != NodeKind::MemberExpr) return;
        const auto& member = static_cast<const MemberExpr&>(*target);
        if (!member.object) return;
        if (member.object->kind == NodeKind::Identifier) {
            memberWrites[key(static_cast<const Identifier&>(*member.object))]
                .push_back({&member, frame_});
        } else if (member.object->kind == NodeKind::IndexExpr) {
            const auto& index = static_cast<const IndexExpr&>(*member.object);
            if (index.object && index.object->kind == NodeKind::Identifier) {
                const std::string binding =
                    key(static_cast<const Identifier&>(*index.object));
                indexedMemberWrites.insert(binding);
                const std::uint32_t writeNode =
                    assignment != nullptr ? assignment->nodeId
                                          : update->nodeId;
                indexedFieldWrites[binding].push_back(
                    {&member, assignment, update, frame_,
                     statementTopExprs.count(writeNode) != 0});
            }
        }
    }

    const SemaResult& sema_;
    int frame_ = 0;
    std::vector<std::uint32_t> ownerStack_;
};

bool stackSafeConstructor(const detail::ClassModel& model);

// Census walk for the interprocedural fresh-return lane (Pass B below). The
// plain StructuralWalk never descends ClassDeclaration bodies or AsExpr /
// NonNullExpr operands, and reports no parent for a call, so every use of a
// fresh-return candidate function, its S1 call-result bindings, or its R1
// result declarators could hide in those blind spots. This walk descends
// them explicitly (the CallSiteScan / PlainValueOnlyScan precedent), records
// every identifier it sees (`seen`, the completeness gate the caller checks
// against sema's resolvedBindings), every call and return with its enclosing
// frame owner, and every declarator with its owner/frame and direct
// call initializer. A member body is its own owner sentinel (the member
// node id, never a top-level FunctionDeclaration), so a return or call
// rooted there can never satisfy a top-level-owner gate. Members of an
// unrecognized shape are not descended: their identifiers stay out of
// `seen`, and the caller's completeness check rejects fail-closed.
class FreshReturnScan final : public detail::StructuralWalk {
public:
    explicit FreshReturnScan(const SemaResult& sema) : sema_(sema) {}

    struct IdentRec {
        std::uint32_t nodeId = 0;
        std::uint32_t binding = 0;
        bool resolved = false;
        std::string name;
    };
    struct CallRec {
        const CallExpr* call = nullptr;
        std::uint32_t owner = 0;
    };
    struct ReturnRec {
        const ReturnStatement* stmt = nullptr;
        std::uint32_t owner = 0;
    };

    std::vector<IdentRec> idents;
    std::vector<CallRec> calls;
    std::vector<ReturnRec> returns;
    std::unordered_set<std::uint32_t> seen;
    std::unordered_map<std::uint32_t, const VariableDeclarator*> declarators;
    std::unordered_map<std::uint32_t, std::uint32_t> declaratorOwner;
    std::unordered_map<std::uint32_t, int> declaratorFrame;
    // Direct call initializers: init expression node id -> declarator.
    std::unordered_map<std::uint32_t, const VariableDeclarator*> initCalls;
    std::unordered_set<std::uint32_t> forInitDeclarators;

protected:
    bool onNode(const Node& node) override {
        switch (node.kind) {
            case NodeKind::Identifier:
                record(static_cast<const Identifier&>(node));
                break;
            case NodeKind::CallExpr:
                calls.push_back(
                    {static_cast<const CallExpr*>(&node), currentOwner()});
                break;
            case NodeKind::ReturnStatement:
                returns.push_back(
                    {static_cast<const ReturnStatement*>(&node), currentOwner()});
                break;
            case NodeKind::AsExpr: {
                const Expr* operand =
                    static_cast<const AsExpr&>(node).expression.get();
                if (operand) walk(*operand);
                break;
            }
            case NodeKind::NonNullExpr: {
                const Expr* operand =
                    static_cast<const NonNullExpr&>(node).expression.get();
                if (operand) walk(*operand);
                break;
            }
            case NodeKind::ClassDeclaration:
                walkClassMembers(static_cast<const ClassDeclaration&>(node));
                break;
            case NodeKind::EnumDeclaration: {
                const auto& enumeration =
                    static_cast<const EnumDeclaration&>(node);
                for (const auto& member : enumeration.members) {
                    if (member && member->initializer) {
                        walk(*member->initializer);
                    }
                }
                break;
            }
            case NodeKind::ForStatement: {
                const Node* init =
                    static_cast<const ForStatement&>(node).init.get();
                if (init != nullptr &&
                    init->kind == NodeKind::VariableDeclaration) {
                    for (const auto& d :
                         static_cast<const VariableDeclaration&>(*init)
                             .declarations) {
                        if (d) forInitDeclarators.insert(d->nodeId);
                    }
                }
                break;
            }
            default:
                break;
        }
        return false;
    }

    void readIdentifier(const Identifier& id) override { record(id); }

    void boundDeclarator(const VariableDeclarator& declaration) override {
        declarators[declaration.nodeId] = &declaration;
        declaratorOwner[declaration.nodeId] = currentOwner();
        declaratorFrame[declaration.nodeId] = frame_;
        if (declaration.init &&
            declaration.init->kind == NodeKind::CallExpr) {
            initCalls[declaration.init->nodeId] = &declaration;
        }
    }

    void enterFrame(const Node& node, const ParamList*) override {
        ++frame_;
        ownerStack_.push_back(node.nodeId);
    }
    void leaveFrame() override {
        --frame_;
        if (!ownerStack_.empty()) ownerStack_.pop_back();
    }

private:
    std::uint32_t currentOwner() const {
        return ownerStack_.empty() ? 0 : ownerStack_.back();
    }

    void record(const Identifier& id) {
        if (!seen.insert(id.nodeId).second) return;
        IdentRec rec;
        rec.nodeId = id.nodeId;
        rec.name = id.name;
        const auto binding = sema_.resolvedBindings.find(id.nodeId);
        rec.resolved = binding != sema_.resolvedBindings.end();
        rec.binding = rec.resolved ? binding->second : 0;
        idents.push_back(std::move(rec));
    }

    void walkParamDefaults(const ParamList& params) {
        for (const auto& param : params) {
            if (param && param->defaultValue) walk(*param->defaultValue);
        }
    }

    void walkMemberBody(const Node& member, const Node* body) {
        ownerStack_.push_back(member.nodeId);
        ++frame_;
        if (body) walk(*body);
        --frame_;
        ownerStack_.pop_back();
    }

    void walkClassMembers(const ClassDeclaration& decl) {
        for (const ExprPtr& decorator : decl.decorators) {
            if (decorator) walk(*decorator);
        }
        for (const ClassMemberPtr& member : decl.members) {
            if (!member) continue;
            for (const ExprPtr& decorator : member->decorators) {
                if (decorator) walk(*decorator);
            }
            switch (member->kind) {
                case NodeKind::PropertyDeclaration: {
                    const auto& property =
                        static_cast<const PropertyDeclaration&>(*member);
                    if (property.computed && property.key) walk(*property.key);
                    if (property.initializer) walk(*property.initializer);
                    break;
                }
                case NodeKind::MethodDeclaration: {
                    const auto& method =
                        static_cast<const MethodDeclaration&>(*member);
                    if (method.computed && method.key) walk(*method.key);
                    walkParamDefaults(method.params);
                    walkMemberBody(*member, method.body.get());
                    break;
                }
                case NodeKind::ConstructorDeclaration: {
                    const auto& ctor =
                        static_cast<const ConstructorDeclaration&>(*member);
                    walkParamDefaults(ctor.params);
                    walkMemberBody(*member, ctor.body.get());
                    break;
                }
                case NodeKind::AccessorDeclaration: {
                    const auto& accessor =
                        static_cast<const AccessorDeclaration&>(*member);
                    if (accessor.computed && accessor.key) walk(*accessor.key);
                    walkParamDefaults(accessor.params);
                    walkMemberBody(*member, accessor.body.get());
                    break;
                }
                case NodeKind::StaticBlock: {
                    const auto& block =
                        static_cast<const StaticBlock&>(*member);
                    walkMemberBody(*member, block.body.get());
                    break;
                }
                default:
                    break;
            }
        }
    }

    const SemaResult& sema_;
    std::vector<std::uint32_t> ownerStack_;
    int frame_ = 0;
};

bool containsClassType(const Type& type, const std::string& name) {
    if (type.kind == TypeKind::Class) return type.name == name;
    return std::any_of(type.parts.begin(), type.parts.end(),
                       [&](const Type& part) {
                           return containsClassType(part, name);
                       });
}

void collectClassTypeNames(const Type& type,
                           std::unordered_set<std::string>& out) {
    if (type.kind == TypeKind::Class) out.insert(type.name);
    for (const Type& part : type.parts) collectClassTypeNames(part, out);
}

// Exclusivity scan behind `plainValueOnly` (see the final force loop in
// analyzeEscapeAllocations): a value-array element class may drop SharedBase
// and cp3_type_id only when it never materializes as a handle anywhere in
// the unit. This walk records, per candidate class, every materialization it
// can classify -- a `new C` outside the proven pushes, `instanceof C`, a
// WeakExpr or `as` cast whose target type contains C, a bare `this` value
// (not a plain member receiver) inside C's own member bodies, a class-name
// reference other than an allowed push callee, a super() call in C, or an
// explicit type argument spelling C -- and sets `unclassifiable` on any
// shape whose target type cannot be resolved (fail closed: one such sighting
// rejects every candidate). StructuralWalk never descends ClassDeclaration,
// AsExpr, or NonNullExpr operands, so those are walked explicitly here (the
// CallSiteScan precedent); EnumDeclaration initializers, interface/alias
// type spellings, and `this` binding across frames (arrows capture it,
// nested plain functions do not) are handled explicitly for the same reason.
// The caller additionally sweeps sema symbols/functions, every model's
// member types, object-model field types, and cycleEscapeSites lines.
class PlainValueOnlyScan final : public detail::StructuralWalk {
public:
    PlainValueOnlyScan(
        const SemaResult& sema,
        std::unordered_set<std::string> candidates,
        std::unordered_map<std::string, std::uint32_t> candidateDecls,
        const std::unordered_map<std::string,
                                 std::unordered_set<std::uint32_t>>* allowedNews,
        const std::unordered_map<std::string,
                                 std::unordered_set<std::uint32_t>>* allowedCallees,
        std::function<std::optional<Type>(const TypeNode&)> resolveType)
        : sema_(sema),
          candidates_(std::move(candidates)),
          candidateDecls_(std::move(candidateDecls)),
          allowedNews_(allowedNews),
          allowedCallees_(allowedCallees),
          resolveType_(std::move(resolveType)) {}

    std::unordered_set<std::string> rejected;
    bool unclassifiable = false;

    // Every member body/initializer/decorator of one class declaration, with
    // `this` bound to the declaring class. Called from onNode (the walk does
    // not descend ClassDeclaration) and by the caller for every owned model.
    void walkClassMembers(const ClassDeclaration& decl) {
        ownerStack_.push_back(decl.name);
        for (const ExprPtr& decorator : decl.decorators) {
            if (decorator) walk(*decorator);
        }
        for (const ClassMemberPtr& member : decl.members) {
            if (!member) continue;
            for (const ExprPtr& decorator : member->decorators) {
                if (decorator) walk(*decorator);
            }
            switch (member->kind) {
                case NodeKind::PropertyDeclaration: {
                    const auto& property =
                        static_cast<const PropertyDeclaration&>(*member);
                    if (property.computed && property.key) walk(*property.key);
                    if (property.initializer) walk(*property.initializer);
                    break;
                }
                case NodeKind::MethodDeclaration: {
                    const auto& method =
                        static_cast<const MethodDeclaration&>(*member);
                    if (method.computed && method.key) walk(*method.key);
                    walkParamDefaults(method.params);
                    if (method.body) walk(*method.body);
                    break;
                }
                case NodeKind::ConstructorDeclaration: {
                    const auto& ctor =
                        static_cast<const ConstructorDeclaration&>(*member);
                    walkParamDefaults(ctor.params);
                    if (ctor.body) walk(*ctor.body);
                    break;
                }
                case NodeKind::AccessorDeclaration: {
                    const auto& accessor =
                        static_cast<const AccessorDeclaration&>(*member);
                    if (accessor.computed && accessor.key) walk(*accessor.key);
                    walkParamDefaults(accessor.params);
                    if (accessor.body) walk(*accessor.body);
                    break;
                }
                case NodeKind::StaticBlock: {
                    const auto& block =
                        static_cast<const StaticBlock&>(*member);
                    if (block.body) walk(*block.body);
                    break;
                }
                default:
                    // An unrecognized member shape: its subtree is invisible
                    // to this scan, so no candidate may be admitted on it.
                    unclassifiable = true;
                    break;
            }
        }
        ownerStack_.pop_back();
    }

protected:
    bool onNode(const Node& node) override {
        switch (node.kind) {
            case NodeKind::ClassDeclaration:
                walkClassMembers(static_cast<const ClassDeclaration&>(node));
                break;
            case NodeKind::EnumDeclaration: {
                const auto& enumeration =
                    static_cast<const EnumDeclaration&>(node);
                for (const auto& member : enumeration.members) {
                    if (member && member->initializer) {
                        walk(*member->initializer);
                    }
                }
                break;
            }
            case NodeKind::InterfaceDeclaration:
                checkInterface(static_cast<const InterfaceDeclaration&>(node));
                break;
            case NodeKind::TypeAliasDeclaration: {
                const auto& alias =
                    static_cast<const TypeAliasDeclaration&>(node);
                if (alias.type) checkTypeNode(alias.type.get());
                break;
            }
            case NodeKind::AsExpr: {
                const auto& assertion = static_cast<const AsExpr&>(node);
                if (!assertion.isConst) {
                    if (assertion.type) {
                        checkTypeNode(assertion.type.get());
                    } else {
                        unclassifiable = true;
                    }
                    checkNodeType(node);
                }
                if (assertion.expression) walk(*assertion.expression);
                break;
            }
            case NodeKind::NonNullExpr: {
                const auto& assertion =
                    static_cast<const NonNullExpr&>(node);
                if (assertion.expression) walk(*assertion.expression);
                break;
            }
            case NodeKind::NewExpr: {
                checkNew(static_cast<const NewExpr&>(node));
                checkTypeArgs(static_cast<const NewExpr&>(node).typeArgs);
                break;
            }
            case NodeKind::CallExpr: {
                const auto& call = static_cast<const CallExpr&>(node);
                checkTypeArgs(call.typeArgs);
                if (call.callee &&
                    call.callee->kind == NodeKind::Identifier &&
                    static_cast<const Identifier&>(*call.callee).name ==
                        "super") {
                    if (const auto owner = currentOwner();
                        owner && candidates_.count(*owner) != 0) {
                        rejected.insert(*owner);
                    }
                }
                break;
            }
            case NodeKind::BinaryExpr: {
                const auto& binary = static_cast<const BinaryExpr&>(node);
                if (binary.op == BinaryOp::Instanceof) {
                    checkInstanceof(binary);
                }
                break;
            }
            case NodeKind::WeakExpr: {
                const auto& weak = static_cast<const WeakExpr&>(node);
                const Type* target =
                    weak.value != nullptr
                        ? sema_.typeOf(weak.value->nodeId)
                        : nullptr;
                if (target == nullptr) target = sema_.typeOf(node.nodeId);
                if (target == nullptr) {
                    unclassifiable = true;
                } else {
                    rejectContaining(*target);
                }
                break;
            }
            case NodeKind::MemberExpr: {
                const auto& member = static_cast<const MemberExpr&>(node);
                if (member.object &&
                    member.object->kind == NodeKind::ThisExpr) {
                    safeThisReceivers_.insert(member.object->nodeId);
                }
                break;
            }
            case NodeKind::ThisExpr: {
                if (const auto owner = currentOwner();
                    owner && candidates_.count(*owner) != 0 &&
                    safeThisReceivers_.count(node.nodeId) == 0) {
                    rejected.insert(*owner);
                }
                break;
            }
            case NodeKind::Identifier:
                checkClassNameReference(
                    static_cast<const Identifier&>(node));
                break;
            default:
                break;
        }
        return false;
    }

    void enterFrame(const Node& node, const ParamList*) override {
        // Arrows capture the enclosing `this`; a nested plain function does
        // not bind it, so a bare `this` there cannot be attributed to (nor
        // cleared for) the enclosing class.
        if (node.kind == NodeKind::FunctionDeclaration) {
            ownerStack_.push_back(std::nullopt);
        } else {
            ownerStack_.push_back(ownerStack_.empty() ? std::nullopt
                                                      : ownerStack_.back());
        }
    }

    void leaveFrame() override {
        if (!ownerStack_.empty()) ownerStack_.pop_back();
    }

private:
    std::optional<std::string> currentOwner() const {
        if (ownerStack_.empty()) return std::nullopt;
        return ownerStack_.back();
    }

    void rejectContaining(const Type& type) {
        for (const std::string& candidate : candidates_) {
            if (containsClassType(type, candidate)) {
                rejected.insert(candidate);
            }
        }
    }

    void checkNodeType(const Node& node) {
        if (const Type* type = sema_.typeOf(node.nodeId)) {
            rejectContaining(*type);
        }
    }

    void checkTypeNode(const TypeNode* typeNode) {
        if (typeNode == nullptr) return;
        const auto resolved = resolveType_(*typeNode);
        if (!resolved) {
            unclassifiable = true;
            return;
        }
        rejectContaining(*resolved);
    }

    void checkTypeArgs(const TypeList& typeArgs) {
        for (const TypePtr& typeArg : typeArgs) {
            if (typeArg) checkTypeNode(typeArg.get());
        }
    }

    void checkInterface(const InterfaceDeclaration& interface) {
        for (const TypePtr& extended : interface.extendsTypes) {
            if (extended) checkTypeNode(extended.get());
        }
        for (const SignatureMemberPtr& member : interface.members) {
            if (!member) continue;
            switch (member->kind) {
                case NodeKind::PropertySignature:
                    checkTypeNode(
                        static_cast<const PropertySignature&>(*member)
                            .type.get());
                    break;
                case NodeKind::MethodSignature: {
                    const auto& method =
                        static_cast<const MethodSignature&>(*member);
                    checkTypeNode(method.returnType.get());
                    for (const auto& param : method.params) {
                        if (param) checkTypeNode(param->type.get());
                    }
                    break;
                }
                case NodeKind::IndexSignature: {
                    const auto& index =
                        static_cast<const IndexSignature&>(*member);
                    checkTypeNode(index.keyType.get());
                    checkTypeNode(index.valueType.get());
                    break;
                }
                default:
                    unclassifiable = true;
                    break;
            }
        }
    }

    void checkNew(const NewExpr& construction) {
        std::unordered_set<std::string> hit;
        const Expr* callee = construction.callee.get();
        if (callee != nullptr && callee->kind == NodeKind::Identifier) {
            const auto& id = static_cast<const Identifier&>(*callee);
            if (candidates_.count(id.name) != 0) hit.insert(id.name);
            const auto resolved =
                sema_.resolvedBindings.find(id.nodeId);
            if (resolved != sema_.resolvedBindings.end()) {
                for (const auto& [name, declId] : candidateDecls_) {
                    if (resolved->second == declId) hit.insert(name);
                }
            }
        } else if (callee != nullptr &&
                   callee->kind == NodeKind::MemberExpr) {
            const auto& member = static_cast<const MemberExpr&>(*callee);
            if (candidates_.count(member.property) != 0) {
                hit.insert(member.property);
            }
        }
        if (const Type* type = sema_.typeOf(construction.nodeId)) {
            for (const std::string& candidate : candidates_) {
                if (containsClassType(*type, candidate)) {
                    hit.insert(candidate);
                }
            }
        } else if (callee == nullptr ||
                   (callee->kind != NodeKind::Identifier &&
                    callee->kind != NodeKind::MemberExpr)) {
            // A computed construction with no recorded result type cannot be
            // attributed to any class: fail closed unit-wide.
            unclassifiable = true;
        }
        for (const std::string& candidate : hit) {
            const auto allowed = allowedNews_->find(candidate);
            if (allowed == allowedNews_->end() ||
                allowed->second.count(construction.nodeId) == 0) {
                rejected.insert(candidate);
            }
        }
    }

    void checkInstanceof(const BinaryExpr& binary) {
        const Expr* right = binary.right.get();
        if (right == nullptr) {
            unclassifiable = true;
            return;
        }
        if (right->kind == NodeKind::Identifier) {
            // The class-name reference arm attributes it (resolved binding,
            // or the unresolved-name fail-closed); no other attribution is
            // needed for a plain identifier operand.
            checkClassNameReference(static_cast<const Identifier&>(*right));
            return;
        }
        if (const Type* type = sema_.typeOf(right->nodeId)) {
            rejectContaining(*type);
        } else {
            unclassifiable = true;
        }
        if (right->kind == NodeKind::MemberExpr) {
            const auto& member = static_cast<const MemberExpr&>(*right);
            if (candidates_.count(member.property) != 0) {
                rejected.insert(member.property);
            }
        }
    }

    void checkClassNameReference(const Identifier& id) {
        const auto resolved = sema_.resolvedBindings.find(id.nodeId);
        for (const auto& [name, declId] : candidateDecls_) {
            const auto allowed = allowedCallees_->find(name);
            if (allowed != allowedCallees_->end() &&
                allowed->second.count(id.nodeId) != 0) {
                continue;
            }
            if (resolved != sema_.resolvedBindings.end()) {
                if (resolved->second == declId) rejected.insert(name);
            } else if (id.name == name) {
                // An unresolved spelling of a candidate's name cannot be
                // proven to be a shadowed local: fail closed.
                rejected.insert(name);
            }
        }
    }

    void walkParamDefaults(const ParamList& params) {
        for (const auto& param : params) {
            if (param && param->defaultValue) walk(*param->defaultValue);
        }
    }

    const SemaResult& sema_;
    std::unordered_set<std::string> candidates_;
    std::unordered_map<std::string, std::uint32_t> candidateDecls_;
    const std::unordered_map<std::string,
                             std::unordered_set<std::uint32_t>>* allowedNews_;
    const std::unordered_map<std::string,
                             std::unordered_set<std::uint32_t>>* allowedCallees_;
    std::function<std::optional<Type>(const TypeNode&)> resolveType_;
    std::vector<std::optional<std::string>> ownerStack_;
    std::unordered_set<std::uint32_t> safeThisReceivers_;
};

// Collects the identifier node ids in a subtree that resolve to one of the
// tracked bindings (a borrowed parameter and its local aliases). Writes
// count too: StructuralWalk default writeIdentifier forwards to readIdentifier.
class TrackedIdentifierScan final : public detail::StructuralWalk {
public:
    TrackedIdentifierScan(const SemaResult& sema,
                          const std::unordered_set<std::uint32_t>& tracked)
        : sema_(sema), tracked_(tracked) {}

    std::unordered_set<std::uint32_t> identifiers;

protected:
    void readIdentifier(const Identifier& id) override {
        const auto binding = sema_.resolvedBindings.find(id.nodeId);
        if (binding != sema_.resolvedBindings.end() &&
            tracked_.count(binding->second) != 0) {
            identifiers.insert(id.nodeId);
        }
    }

private:
    const SemaResult& sema_;
    const std::unordered_set<std::uint32_t>& tracked_;
};

// Collects the MemberExpr node ids on assignment/update target root chains
// (the object chain only, never index subexpressions) and flags any target
// rooted at one binding (`paramBinding`) that is not a depth-1 member target
// (`param.field`). A member use whose node id is in `chainMembers` is a
// write through that member, not a read of it: the class-borrow proof uses
// the distinction because the `const Handle&` spelling it selects for
// depth-1 writes has no `.`-receiver reads (see paramBorrows). Index
// subexpressions of a target still count as reads and are not collected.
class WriteTargetScan final : public detail::StructuralWalk {
public:
    WriteTargetScan(const SemaResult& sema, std::uint32_t paramBinding,
                    const std::unordered_set<std::uint32_t>* trackedBadDepthBindings =
                        nullptr)
        : sema_(sema),
          paramBinding_(paramBinding),
          trackedBadDepthBindings_(trackedBadDepthBindings) {}

    std::unordered_set<std::uint32_t> chainMembers;
    bool paramBadDepth = false;
    // A write whose target chain is rooted at a tracked alias (not the
    // parameter itself) at depth != 1. The class-borrow proof already
    // rejects depth != 1 writes rooted at the parameter; the CycleRef
    // admission additionally rejects alias-rooted ones, so a borrowed
    // cycle handle can never be used to sever the very field storage a
    // by-reference argument was read from (see paramBorrows).
    bool trackedBadDepth = false;
    // Depth-1 member writes rooted at the parameter or a tracked alias,
    // including pattern leaves and for-of/in lefts: these never enter
    // EscapeScan::memberWrites, so paramBorrows checks them here for the
    // CycleRef self-field severance guard (see the cycle gates there).
    std::vector<const MemberExpr*> depthOneTrackedWrites;

protected:
    bool onNode(const Node& node) override {
        const Node* target = nullptr;
        if (node.kind == NodeKind::AssignmentExpr) {
            target = static_cast<const AssignmentExpr&>(node).target.get();
        } else if (node.kind == NodeKind::UpdateExpr) {
            target = static_cast<const UpdateExpr&>(node).operand.get();
        } else if (node.kind == NodeKind::ForOfStatement) {
            const Node* left =
                static_cast<const ForOfStatement&>(node).left.get();
            if (left != nullptr &&
                left->kind != NodeKind::VariableDeclaration) {
                target = left;
            }
        } else if (node.kind == NodeKind::ForInStatement) {
            const Node* left =
                static_cast<const ForInStatement&>(node).left.get();
            if (left != nullptr &&
                left->kind != NodeKind::VariableDeclaration) {
                target = left;
            }
        }
        if (target != nullptr) scanTarget(target);
        return false;
    }

private:
    void scanTarget(const Node* target) {
        if (target == nullptr) return;
        // Pattern targets write through each leaf, exactly as
        // array_refs.cpp's targetOk recurses: array elements, object
        // property values, assignment-pattern lefts, and rest arguments
        // are targets; pattern containers and default values are not.
        // Each leaf is classified by the same depth rules below, so
        // `([q.a.next] = arr)` flags trackedBadDepth just like the
        // plain `q.a.next = v` chain (and a pattern leaf rooted at the
        // parameter flags paramBadDepth likewise; fail closed).
        switch (target->kind) {
            case NodeKind::ArrayPattern: {
                const auto& pattern =
                    static_cast<const ArrayPattern&>(*target);
                for (const auto& element : pattern.elements) {
                    if (element) scanTarget(element.get());
                }
                if (pattern.rest) scanTarget(pattern.rest.get());
                return;
            }
            case NodeKind::ObjectPattern: {
                const auto& pattern =
                    static_cast<const ObjectPattern&>(*target);
                for (const auto& property : pattern.properties) {
                    if (property && property->value) {
                        scanTarget(property->value.get());
                    }
                }
                if (pattern.rest) scanTarget(pattern.rest.get());
                return;
            }
            case NodeKind::AssignmentPattern: {
                const auto& pattern =
                    static_cast<const AssignmentPattern&>(*target);
                if (pattern.left) scanTarget(pattern.left.get());
                return;
            }
            case NodeKind::RestElement: {
                const auto& rest =
                    static_cast<const RestElement&>(*target);
                if (rest.argument) scanTarget(rest.argument.get());
                return;
            }
            default:
                break;
        }
        const bool depthOneMember =
            target->kind == NodeKind::MemberExpr &&
            static_cast<const MemberExpr&>(*target).object &&
            static_cast<const MemberExpr&>(*target).object->kind ==
                NodeKind::Identifier;
        const Node* root = target;
        while (root != nullptr &&
               (root->kind == NodeKind::MemberExpr ||
                root->kind == NodeKind::IndexExpr)) {
            if (root->kind == NodeKind::MemberExpr) {
                chainMembers.insert(root->nodeId);
            }
            root = root->kind == NodeKind::MemberExpr
                       ? static_cast<const MemberExpr&>(*root).object.get()
                       : static_cast<const IndexExpr&>(*root).object.get();
        }
        if (root == nullptr || root->kind != NodeKind::Identifier) {
            return;
        }
        const auto binding = sema_.resolvedBindings.find(root->nodeId);
        if (binding == sema_.resolvedBindings.end()) return;
        if (depthOneMember) {
            // Depth-1 writes are admitted by depth, but record them so
            // paramBorrows can apply the CycleRef self-field severance
            // guard to pattern/for-of leaves too, which never enter
            // EscapeScan::memberWrites.
            if (binding->second == paramBinding_ ||
                (trackedBadDepthBindings_ != nullptr &&
                 trackedBadDepthBindings_->count(binding->second) != 0)) {
                depthOneTrackedWrites.push_back(
                    static_cast<const MemberExpr*>(target));
            }
            return;
        }
        if (binding->second == paramBinding_) {
            paramBadDepth = true;
        } else if (trackedBadDepthBindings_ != nullptr &&
                   trackedBadDepthBindings_->count(binding->second) != 0) {
            trackedBadDepth = true;
        }
    }

    const SemaResult& sema_;
    std::uint32_t paramBinding_;
    const std::unordered_set<std::uint32_t>* trackedBadDepthBindings_ = nullptr;
};

// Collects the identifier reads of tracked bindings that appear as a direct
// operand of an equality comparison against a null/undefined literal
// (`p === null`, `undefined !== n`, ...). A nullable borrowed parameter's
// null guard is the one bare read of the handle that is neither a member,
// call-argument, return, nor alias-source use, so paramBorrows accounts
// exactly these reads (and no others: truthiness forms stay unaccounted
// and keep rejecting, fail closed). The guard reads the handle's
// engagement only; it cannot retain or dereference it.
class NullCheckScan final : public detail::StructuralWalk {
public:
    NullCheckScan(const SemaResult& sema,
                  const std::unordered_set<std::uint32_t>& tracked)
        : sema_(sema), tracked_(tracked) {}

    std::unordered_set<std::uint32_t> identifiers;

protected:
    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::BinaryExpr) {
            const auto& binary = static_cast<const BinaryExpr&>(node);
            if (binary.op == BinaryOp::Equal ||
                binary.op == BinaryOp::NotEqual ||
                binary.op == BinaryOp::StrictEqual ||
                binary.op == BinaryOp::StrictNotEqual) {
                check(binary.left.get(), binary.right.get());
                check(binary.right.get(), binary.left.get());
            }
        }
        return false;
    }

private:
    void check(const Expr* operand, const Expr* other) {
        if (operand == nullptr || other == nullptr ||
            operand->kind != NodeKind::Identifier ||
            (other->kind != NodeKind::NullLiteral &&
             other->kind != NodeKind::UndefinedLiteral)) {
            return;
        }
        const auto binding =
            sema_.resolvedBindings.find(operand->nodeId);
        if (binding != sema_.resolvedBindings.end() &&
            tracked_.count(binding->second) != 0) {
            identifiers.insert(operand->nodeId);
        }
    }

    const SemaResult& sema_;
    const std::unordered_set<std::uint32_t>& tracked_;
};

// Detects any AsExpr/NonNullExpr in a subtree. StructuralWalk::visit calls
// onNode before its kind switch (structural_walk.cpp), and the switch has
// no As/NonNull case, so the walk reports the wrapper node itself but never
// descends into its operand: uses inside `as`/`!` are invisible to every
// use map and to FunctionBodySafetyScan. The outermost wrapper on any such
// chain is always visited, so presence detection via onNode is complete
// for the fail-closed rejection the borrow proofs apply.
class AsNonNullScan final : public detail::StructuralWalk {
public:
    bool found = false;

protected:
    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::AsExpr ||
            node.kind == NodeKind::NonNullExpr) {
            found = true;
        }
        return false;
    }
};

// StructuralWalk blind spots for the ctor sink-move proof below: the walk
// reports a ClassDeclaration (and any method/ctor/accessor node nested in a
// body) via onNode but never descends into it, and it never descends into
// AsExpr/NonNullExpr operands (see AsNonNullScan). A read of a ctor
// parameter hidden in any of those places would be invisible to every use
// map, so presence anywhere in the scanned region rejects the ctor
// fail-closed instead of being unwrapped.
class CtorSinkBlindSpotScan final : public detail::StructuralWalk {
public:
    bool found = false;

protected:
    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::ClassDeclaration ||
            node.kind == NodeKind::MethodDeclaration ||
            node.kind == NodeKind::ConstructorDeclaration ||
            node.kind == NodeKind::AccessorDeclaration ||
            node.kind == NodeKind::AsExpr ||
            node.kind == NodeKind::NonNullExpr) {
            found = true;
        }
        return false;
    }
};

// Names written anywhere in a subtree (plain, compound, update, and
// pattern targets all route through writeIdentifier). Sema records no
// resolved binding for a plain write target, so EscapeScan::
// writtenBindings alone misses `p = ...`; the ctor sink-move proof matches
// by name instead (an inner shadow of the same name false-rejects,
// fail-closed, exactly like FunctionBodySafetyScan's localTarget fallback).
class WriteNameScan final : public detail::StructuralWalk {
public:
    std::unordered_set<std::string> names;

protected:
    void writeIdentifier(const Identifier& id) override {
        names.insert(id.name);
    }
};

// Every AssignmentExpr the walk reaches in a subtree (nested frames
// included; the ctor sink-move proof rejects a nested-frame read before it
// consults this list, so a nested assignment can never be admitted).
class AssignmentScan final : public detail::StructuralWalk {
public:
    std::vector<const AssignmentExpr*> assignments;

protected:
    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::AssignmentExpr) {
            assignments.push_back(static_cast<const AssignmentExpr*>(&node));
        }
        return false;
    }
};

// Collects every CallExpr the walk reaches. Used by the stack-source
// demotion post-pass, which must inspect call arguments directly: an
// as/!-wrapped argument never enters EscapeScan::callArgUses (only bare
// Identifier arguments are recorded there), so iterating those uses alone
// would miss wrapped sources entirely.
class CallSiteScan final : public detail::StructuralWalk {
public:
    std::vector<const CallExpr*> calls;

protected:
    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::CallExpr) {
            calls.push_back(static_cast<const CallExpr*>(&node));
        } else if (node.kind == NodeKind::AsExpr ||
                   node.kind == NodeKind::NonNullExpr) {
            // The walk does not descend into assertions, so a call inside
            // an operand (e.g. `(run(stackArr) as number)`) would be missed
            // entirely. Walk the operand manually.
            const Expr* operand = nullptr;
            if (node.kind == NodeKind::AsExpr) {
                operand =
                    static_cast<const AsExpr&>(node).expression.get();
            } else {
                operand =
                    static_cast<const NonNullExpr&>(node).expression.get();
            }
            if (operand) walk(*operand);
        } else if (node.kind == NodeKind::ClassDeclaration) {
            // The walk does not descend class bodies; a method passing a
            // stack value array to a borrowed-param callee would be missed.
            for (const auto& member :
                 static_cast<const ClassDeclaration&>(node).members) {
                if (!member) continue;
                switch (member->kind) {
                    case NodeKind::MethodDeclaration: {
                        const auto& m =
                            static_cast<const MethodDeclaration&>(*member);
                        if (m.body) walk(*m.body);
                        break;
                    }
                    case NodeKind::ConstructorDeclaration: {
                        const auto& m =
                            static_cast<const ConstructorDeclaration&>(*member);
                        if (m.body) walk(*m.body);
                        break;
                    }
                    case NodeKind::AccessorDeclaration: {
                        const auto& m =
                            static_cast<const AccessorDeclaration&>(*member);
                        if (m.body) walk(*m.body);
                        break;
                    }
                    case NodeKind::PropertyDeclaration: {
                        const auto& m =
                            static_cast<const PropertyDeclaration&>(*member);
                        if (m.initializer) walk(*m.initializer);
                        break;
                    }
                    case NodeKind::StaticBlock: {
                        const auto& m =
                            static_cast<const StaticBlock&>(*member);
                        if (m.body) walk(*m.body);
                        break;
                    }
                    default:
                        break;
                }
            }
        }
        return false;
    }
};

// Every `parseTo(...)` call node in the unit (the caller gates on the
// intrinsic being unshadowed, mirroring PureLeafFunctionScan).
class ParseToCallScan final : public detail::StructuralWalk {
public:
    std::unordered_set<std::uint32_t> calls;

protected:
    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::CallExpr) {
            const auto& call = static_cast<const CallExpr&>(node);
            if (call.callee && call.callee->kind == NodeKind::Identifier &&
                static_cast<const Identifier&>(*call.callee).name ==
                    "parseTo") {
                calls.insert(node.nodeId);
            }
        }
        return false;
    }
};

// The function-local binding ids declared in a body (parameters are added by
// the caller): a plain assignment to one of these cannot drop a handle the
// caller owns, unlike a write to a global, an outer frame, or a heap field.
class LocalBindingScan final : public detail::StructuralWalk {
public:
    std::unordered_set<std::uint32_t> bindings;

protected:
    void boundDeclarator(const VariableDeclarator& declaration) override {
        bindings.insert(declaration.nodeId);
    }
};

// The pure-read std::string method surface (const operations returning
// fresh strings, or views into the receiver): shared by the borrowed
// parameter caller proof and FunctionBodySafetyScan's string mode. The
// mutating surface (`append`) is deliberately absent.
bool isStringReadMethodName(const std::string& property) {
    static const char* const kReadMethods[] = {
        "charAt",   "charCodeAt", "codePointAt", "at",   "includes",
        "indexOf",  "lastIndexOf", "startsWith", "endsWith", "slice",
        "substring", "substr",     "toUpperCase", "toLowerCase",
        "trim",     "trimStart",  "trimEnd",    "repeat",
        "padStart", "padEnd",     "replace",    "replaceAll",
        "concat",   "split",      "match",      "search",
        "matchAll", "isWellFormed", "toWellFormed"};
    for (const char* name : kReadMethods) {
        if (property == name) return true;
    }
    return false;
}

// Body safety for a borrowed-parameter summary (and, with no tracked
// bindings, for the transparent-callee summary): the body must not be able to
// replace the last owning handle reachable from the caller, retain or mutate
// a tracked argument, or capture it. Plain assignments to the function's own
// locals, pure (stack-safe) constructions, verified getter calls, calls to
// the function itself, and calls to transparent callees (whose bodies pass
// this same scan) are admitted; every tracked identifier inside an admitted
// call/construction must be one of the already-accounted reads (a field or
// getter receiver, or an argument at a borrowed/self position).
class FunctionBodySafetyScan final : public detail::StructuralWalk {
public:
    FunctionBodySafetyScan(
        const SemaResult& sema, std::uint32_t function,
        const std::unordered_set<std::uint32_t>& localBindings,
        const std::unordered_set<std::uint32_t>& trackedBindings,
        const std::unordered_set<std::uint32_t>& allowedIdentifiers,
        const std::unordered_set<std::uint32_t>& allowedCalls,
        const std::unordered_set<std::uint32_t>& safeGetterCalls,
        const std::unordered_set<std::uint32_t>& transparentFunctions,
        const std::unordered_set<std::uint32_t>& directCalleeUses,
        const std::unordered_map<std::uint32_t, const FunctionDeclaration*>&
            functionsById,
        const std::unordered_set<std::uint32_t>& pureMathCalls,
        bool allowLocalMemberWrites = false,
        bool allowTrackedMemberWrites = false,
        bool allowAnyDirectCall = false,
        bool allowTrackedElementWrites = false)
        : sema_(sema),
          function_(function),
          localBindings_(localBindings),
          trackedBindings_(trackedBindings),
          allowedIdentifiers_(allowedIdentifiers),
          allowedCalls_(allowedCalls),
          safeGetterCalls_(safeGetterCalls),
          transparentFunctions_(transparentFunctions),
          directCalleeUses_(directCalleeUses),
          functionsById_(functionsById),
          pureMathCalls_(pureMathCalls),
          allowLocalMemberWrites_(allowLocalMemberWrites),
          allowTrackedMemberWrites_(allowTrackedMemberWrites),
          allowAnyDirectCall_(allowAnyDirectCall),
          allowTrackedElementWrites_(allowTrackedElementWrites) {
        // Name sets for the write-target name fallback in localTarget
        // (sema records no binding for plain write targets, so name is
        // the only key available there): tracked parameter names, and
        // the names declared directly in the function body's outermost
        // block. Depth-1 only: an assignment to a depth-1 local name
        // refers to that local unless an inner block shadows it (still
        // a local write), and a global can never be mistaken for one.
        if (auto fnIt = functionsById_.find(function_);
            fnIt != functionsById_.end() && fnIt->second != nullptr) {
            for (const auto& param : fnIt->second->params) {
                if (!param || !param->name ||
                    trackedBindings_.count(param->nodeId) == 0) {
                    continue;
                }
                std::vector<std::string> names;
                detail::collectPatternNames(*param->name, names);
                for (const std::string& n : names) trackedNames_.insert(n);
            }
            if (fnIt->second->body &&
                fnIt->second->body->kind == NodeKind::BlockStatement) {
                for (const auto& stmt :
                     static_cast<const BlockStatement&>(*fnIt->second->body)
                         .body) {
                    if (!stmt ||
                        stmt->kind != NodeKind::VariableDeclaration) {
                        continue;
                    }
                    for (const auto& decl :
                         static_cast<const VariableDeclaration&>(*stmt)
                             .declarations) {
                        if (!decl || !decl->id) continue;
                        std::vector<std::string> names;
                        detail::collectPatternNames(*decl->id, names);
                        for (const std::string& n : names) {
                            localNames_.insert(n);
                        }
                    }
                }
            }
        }
    }

    bool safe = true;

protected:
    bool onNode(const Node& node) override {
        if (!safe) return false;
        switch (node.kind) {
            case NodeKind::BlockStatement:
                if (allowAnyDirectCall_) {
                    recordBlockStores(static_cast<const BlockStatement&>(node));
                }
                break;
            case NodeKind::ArrowFunction:
            case NodeKind::FunctionDeclaration:
            case NodeKind::ClassDeclaration:
            case NodeKind::AwaitExpr:
                safe = false;
                break;
            case NodeKind::UnaryExpr:
                if (static_cast<const UnaryExpr&>(node).op == UnaryOp::Delete) {
                    safe = false;
                }
                break;
            case NodeKind::AssignmentExpr:
                if (!localTarget(
                        static_cast<const AssignmentExpr&>(node).target.get()) &&
                    !(allowLocalMemberWrites_ &&
                      rootedAtUntrackedLocal(
                          static_cast<const AssignmentExpr&>(node).target.get())) &&
                    !(allowTrackedMemberWrites_ &&
                      rootedAtTracked(
                          static_cast<const AssignmentExpr&>(node).target.get())) &&
                    !(allowTrackedElementWrites_ &&
                      rootedAtTrackedElement(
                          static_cast<const AssignmentExpr&>(node).target.get()))) {
                    safe = false;
                }
                break;
            case NodeKind::UpdateExpr:
                if (!localTarget(
                        static_cast<const UpdateExpr&>(node).operand.get()) &&
                    !(allowLocalMemberWrites_ &&
                      rootedAtUntrackedLocal(
                          static_cast<const UpdateExpr&>(node).operand.get())) &&
                    !(allowTrackedMemberWrites_ &&
                      rootedAtTracked(
                          static_cast<const UpdateExpr&>(node).operand.get())) &&
                    !(allowTrackedElementWrites_ &&
                      rootedAtTrackedElement(
                          static_cast<const UpdateExpr&>(node).operand.get()))) {
                    safe = false;
                }
                break;
            case NodeKind::NewExpr: {
                const auto& construction = static_cast<const NewExpr&>(node);
                if (!construction.callee ||
                    construction.callee->kind != NodeKind::Identifier) {
                    safe = false;
                    break;
                }
                const auto& name =
                    static_cast<const Identifier&>(*construction.callee).name;
                const detail::ClassModel* model =
                    detail::ModelRegistry::get().classByName(name);
                // A literal diagnostic constructs only the builtin error and
                // its message. It cannot capture or mutate a borrowed string.
                // Keep user constructors and options on the ordinary proof.
                if (allowAnyDirectCall_ && model && model->builtin &&
                    name == "Error" && construction.arguments.size() == 1 &&
                    construction.arguments[0] &&
                    construction.arguments[0]->kind == NodeKind::StringLiteral) {
                    break;
                }
                if (model == nullptr || !stackSafeConstructor(*model)) {
                    safe = false;
                    break;
                }
                for (const ExprPtr& argument : construction.arguments) {
                    if (argument && !trackedAllowed(*argument)) {
                        safe = false;
                        break;
                    }
                }
                break;
            }
            case NodeKind::CallExpr: {
                if (allowedCalls_.count(node.nodeId) != 0 ||
                    safeGetterCalls_.count(node.nodeId) != 0) {
                    break;
                }
                // Verified pure std/math calls (see pureMathCalls in
                // analyzeEscapeAllocations): stateless scalar helpers on the
                // std/math import binding, pre-verified at the call site.
                // String-borrow mode skips the per-occurrence allowance
                // check: the caller-side proof has already accounted every
                // frame-1 read of the tracked string, and these callees
                // cannot retain what they are handed.
                if (pureMathCalls_.count(node.nodeId) != 0) {
                    if (!allowAnyDirectCall_ && !trackedAllowed(node)) {
                        safe = false;
                    }
                    break;
                }
                // String-borrow mode: whitelisted pure-read methods on
                // the tracked string itself (see isTrackedStringReadCall).
                if (allowAnyDirectCall_ &&
                    isTrackedStringReadCall(
                        static_cast<const CallExpr&>(node))) {
                    break;
                }
                // String-borrow mode, general call admission: the tracked
                // string is a value type, so passing it to any callee
                // copies it or borrows it for the call duration (the
                // caller-side proof accounted every read; by-reference
                // retention channels are the ref-parameter gate below and
                // the arrow ban above). The one forbidden shape is a
                // mutating method call ON the tracked receiver (`append`);
                // unknown methods on the tracked receiver fall through to
                // the rejection paths below.
                if (allowAnyDirectCall_ &&
                    !trackedReceiverNonReadCall(
                        static_cast<const CallExpr&>(node))) {
                    break;
                }
                const auto& call = static_cast<const CallExpr&>(node);
                const FunctionDeclaration* callee = directFunction(call);
                const bool admitted =
                    callee != nullptr &&
                    (callee->nodeId == function_ ||
                     transparentFunctions_.count(callee->nodeId) != 0 ||
                     // String-borrow mode: the tracked argument is a value
                    // type (std::string). A direct callee either copies it
                    // (by-value parameter) or borrows it under the same
                    // proof, so neither outcome can retain a reference to
                    // the caller's binding. Async callees are excluded:
                    // their continuations outlive the call.
                    (allowAnyDirectCall_ && !callee->isAsync));
                // String-borrow mode only: a `ref` callee parameter spells
                // `std::string&`, which a borrowed `const std::string&`
                // argument cannot bind. Gate every admission path (self,
                // transparent, any-direct) exactly as paramBorrows gates
                // its borrowed-position check.
                const bool refBlocked = allowAnyDirectCall_ &&
                                        callee != nullptr &&
                                        refParamReceivesTracked(call, callee);
                if (!admitted || refBlocked) {
                    safe = false;
                    break;
                }
                if (!trackedAllowed(node)) safe = false;
                break;
            }
            default:
                break;
        }
        return false;
    }

private:
    // Plain assignment targets can lack a sema binding. For nested blocks
    // certify the particular store, never the name outside its scope. Only
    // subsequent statements are dominated by the local declaration. The
    // enclosing scan still rejects nested functions and captured reads.
    void recordBlockStores(const BlockStatement& block) {
        std::unordered_set<std::string> names;
        for (const auto& stmt : block.body) {
            if (!stmt) continue;
            if (!names.empty()) {
                AssignmentScan stores;
                stores.walk(*stmt);
                for (const auto* store : stores.assignments) {
                    if (!store->target || store->target->kind != NodeKind::Identifier)
                        continue;
                    const auto& id = static_cast<const Identifier&>(*store->target);
                    if (names.contains(id.name)) blockStores_.insert(id.nodeId);
                }
            }
            if (stmt->kind != NodeKind::VariableDeclaration) continue;
            for (const auto& d : static_cast<const VariableDeclaration&>(*stmt).declarations) {
                if (!d || !d->id || d->id->kind != NodeKind::Identifier ||
                    !localBindings_.contains(d->nodeId)) continue;
                const auto& name = static_cast<const Identifier&>(*d->id).name;
                if (!trackedNames_.contains(name) && !localNames_.contains(name))
                    names.insert(name);
            }
        }
    }

    bool localTarget(const Node* target) const {
        if (target == nullptr || target->kind != NodeKind::Identifier) {
            return false;
        }
        const auto binding = sema_.resolvedBindings.find(target->nodeId);
        if (binding != sema_.resolvedBindings.end()) {
            return localBindings_.count(binding->second) != 0 &&
                   trackedBindings_.count(binding->second) == 0;
        }
        // Sema records no binding for plain write targets, so resolve by
        // name: a write to a depth-1 local (or an inner shadow of one)
        // that is not a tracked parameter writes the function's own
        // copy/binding and can neither drop nor retain a tracked handle.
        // Depth-1 restriction keeps globals unreachable by construction.
        const std::string& name =
            static_cast<const Identifier&>(*target).name;
        return (localNames_.count(name) != 0 || blockStores_.contains(target->nodeId)) &&
               trackedNames_.count(name) == 0;
    }

    // The pure-read std::string method surface (const operations).
    static bool isStringReadMethod(const std::string& property) {
        return isStringReadMethodName(property);
    }

    // True when the call's receiver is a tracked binding but the method
    // is not a whitelisted pure read (mutating or unknown): the one call
    // shape string-borrow mode must not admit (see the CallExpr arm).
    bool trackedReceiverNonReadCall(const CallExpr& call) const {
        if (!call.callee ||
            call.callee->kind != NodeKind::MemberExpr) {
            return false;
        }
        const auto& method = static_cast<const MemberExpr&>(*call.callee);
        if (method.optional || !method.object ||
            method.object->kind != NodeKind::Identifier) {
            return false;
        }
        const auto binding =
            sema_.resolvedBindings.find(method.object->nodeId);
        return binding != sema_.resolvedBindings.end() &&
               trackedBindings_.count(binding->second) != 0 &&
               !isStringReadMethod(method.property);
    }

    // String-borrow mode: a whitelisted pure-read method call whose
    // receiver is the tracked string binding itself (`s.charCodeAt(k)`,
    // `s.includes(t)`, ...). These are const operations on std::string:
    // they copy or borrow for the duration of the call and return fresh
    // strings (or views into the caller's own string, which the caller
    // owns), so they can neither retain against the borrow nor mutate
    // it. The mutating surface (`append`) is deliberately absent.
    bool isTrackedStringReadCall(const CallExpr& call) const {
        if (call.optional || !call.callee ||
            call.callee->kind != NodeKind::MemberExpr) {
            return false;
        }
        const auto& method = static_cast<const MemberExpr&>(*call.callee);
        if (method.optional || !method.object ||
            method.object->kind != NodeKind::Identifier) {
            return false;
        }
        if (!isStringReadMethod(method.property)) return false;
        const auto binding =
            sema_.resolvedBindings.find(method.object->nodeId);
        return binding != sema_.resolvedBindings.end() &&
               trackedBindings_.count(binding->second) != 0;
    }

    // Array-borrow bodies may write fields through a local handle obtained
    // from an index read (`const bi = bodies[i]; bi.vx = ...`): the write
    // mutates the element object exactly as the by-value handle copy would,
    // and can neither replace the tracked array handle nor retain it. A
    // target rooted at a tracked binding, a global, or `this` still fails.
    bool rootedAtUntrackedLocal(const Node* target) const {
        const Node* root = target;
        while (root != nullptr &&
               (root->kind == NodeKind::MemberExpr ||
                root->kind == NodeKind::IndexExpr)) {
            root = root->kind == NodeKind::MemberExpr
                       ? static_cast<const MemberExpr&>(*root).object.get()
                       : static_cast<const IndexExpr&>(*root).object.get();
        }
        if (root == nullptr || root->kind != NodeKind::Identifier) return false;
        const auto binding = sema_.resolvedBindings.find(root->nodeId);
        return binding != sema_.resolvedBindings.end() &&
               localBindings_.count(binding->second) != 0 &&
               trackedBindings_.count(binding->second) == 0;
    }

    // Class-borrow bodies may write fields through the tracked parameter (or
    // a local alias of it): `p.field = v` / `p.field[i] = v` mutate the
    // pointee exactly as the by-value handle copy would, and neither replace
    // nor retain the tracked handle itself. The chain must contain at least
    // one member step, so a plain rebinding of the tracked binding still
    // fails. The caller-side proof (paramBorrows) restricts which of these
    // shapes the emitter can spell; this scan only admits the root shape.
    bool rootedAtTracked(const Node* target) const {
        const Node* root = target;
        bool sawMember = false;
        while (root != nullptr &&
               (root->kind == NodeKind::MemberExpr ||
                root->kind == NodeKind::IndexExpr)) {
            if (root->kind == NodeKind::MemberExpr) sawMember = true;
            root = root->kind == NodeKind::MemberExpr
                       ? static_cast<const MemberExpr&>(*root).object.get()
                       : static_cast<const IndexExpr&>(*root).object.get();
        }
        if (!sawMember || root == nullptr ||
            root->kind != NodeKind::Identifier) {
            return false;
        }
        const auto binding = sema_.resolvedBindings.find(root->nodeId);
        return binding != sema_.resolvedBindings.end() &&
               trackedBindings_.count(binding->second) != 0;
    }

    // Array-borrow bodies may write elements through the tracked parameter
    // (or a local alias of it): `arr[i] = v` / `arr[i]++`. The chain must
    // consist of index steps only, rooted at a tracked binding, with no
    // optional index: a member step (`arr[i].field = v`), a call-rooted
    // chain (`get()[i] = v`), and a plain rebinding of the tracked binding
    // all still fail. The write mutates the shared element storage exactly
    // as the by-value handle copy would (the checked write helpers take
    // `const Array<E>&` and store through the pointee vector; see
    // paramBorrows); it neither replaces nor retains the tracked handle.
    // The caller-side proof (paramBorrows) classifies which of these
    // shapes the emitter can spell; this scan only admits the root shape.
    bool rootedAtTrackedElement(const Node* target) const {
        const Node* root = target;
        bool sawIndex = false;
        while (root != nullptr && root->kind == NodeKind::IndexExpr) {
            const auto& index = static_cast<const IndexExpr&>(*root);
            if (index.optional) return false;
            sawIndex = true;
            root = index.object.get();
        }
        if (!sawIndex || root == nullptr ||
            root->kind != NodeKind::Identifier) {
            return false;
        }
        const auto binding = sema_.resolvedBindings.find(root->nodeId);
        return binding != sema_.resolvedBindings.end() &&
               trackedBindings_.count(binding->second) != 0;
    }

    // True when some argument carrying a tracked identifier lands on a
    // `ref` parameter of the callee (spelled `T&` at the callee): a borrowed
    // `const`-spelled argument (string mode) cannot bind there.
    bool refParamReceivesTracked(const CallExpr& call,
                                   const FunctionDeclaration* callee) const {
        if (callee == nullptr || trackedBindings_.empty()) return false;
        const std::size_t n =
            std::min(call.arguments.size(), callee->params.size());
        for (std::size_t i = 0; i < n; ++i) {
            const Parameter* param = callee->params[i].get();
            if (param == nullptr || !param->isRef) continue;
            const Expr* argument = call.arguments[i].get();
            if (argument == nullptr) continue;
            TrackedIdentifierScan scan(sema_, trackedBindings_);
            scan.walk(*argument);
            if (!scan.identifiers.empty()) return true;
        }
        return false;
    }

    bool trackedAllowed(const Node& subtree) const {
        if (trackedBindings_.empty()) return true;
        TrackedIdentifierScan scan(sema_, trackedBindings_);
        scan.walk(subtree);
        return std::all_of(scan.identifiers.begin(), scan.identifiers.end(),
                           [this](std::uint32_t id) {
                               return allowedIdentifiers_.count(id) != 0;
                           });
    }

    const FunctionDeclaration* directFunction(const CallExpr& call) const {
        if (!call.callee || call.callee->kind != NodeKind::Identifier ||
            directCalleeUses_.count(call.callee->nodeId) == 0) {
            return nullptr;
        }
        const auto binding = sema_.resolvedBindings.find(call.callee->nodeId);
        if (binding == sema_.resolvedBindings.end()) return nullptr;
        const auto fn = functionsById_.find(binding->second);
        return fn == functionsById_.end() ? nullptr : fn->second;
    }

    const SemaResult& sema_;
    std::uint32_t function_;
    const std::unordered_set<std::uint32_t>& localBindings_;
    const std::unordered_set<std::uint32_t>& trackedBindings_;
    const std::unordered_set<std::uint32_t>& allowedIdentifiers_;
    const std::unordered_set<std::uint32_t>& allowedCalls_;
    const std::unordered_set<std::uint32_t>& safeGetterCalls_;
    const std::unordered_set<std::uint32_t>& transparentFunctions_;
    const std::unordered_set<std::uint32_t>& directCalleeUses_;
    const std::unordered_map<std::uint32_t, const FunctionDeclaration*>&
        functionsById_;
    const std::unordered_set<std::uint32_t>& pureMathCalls_;
    bool allowLocalMemberWrites_ = false;
    bool allowTrackedMemberWrites_ = false;
    bool allowAnyDirectCall_ = false;
    bool allowTrackedElementWrites_ = false;
    // Write-target resolution by name (see localTarget): depth-1 local
    // names and tracked parameter names seeded in the constructor.
    std::unordered_set<std::string> localNames_;
    std::unordered_set<std::uint32_t> blockStores_;
    std::unordered_set<std::string> trackedNames_;
};

// Shared handles are required when the translation unit can transfer values
// to another thread or through an exported ABI. Those features stay a
// unit-wide gate. Weak targets are recorded per class instead: a weak link
// can only be spelled for the atomic Ref ABI, so only the targeted class
// (and a class that itself declares a weak field) must stay on Ref<T> while
// unrelated classes in the same unit keep the LocalRef lowering.
class LocalRefSafetyScan final : public detail::StructuralWalk {
public:
    explicit LocalRefSafetyScan(const SemaResult& sema) : sema_(sema) {}

    bool safe = true;
    std::unordered_set<std::string> weakTargetedClasses;

protected:
    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::WeakExpr) {
            const auto& weak = static_cast<const WeakExpr&>(node);
            const Type* target =
                weak.value != nullptr ? sema_.typeOf(weak.value->nodeId) : nullptr;
            std::unordered_set<std::string> found;
            if (target != nullptr) collectClassTypeNames(*target, found);
            // A weak value with no nominal class target (an interface or
            // structural shape, or an unknown type) cannot be attributed to
            // one class: keep the unit-wide atomic gate for it.
            if (found.empty()) {
                safe = false;
            } else {
                weakTargetedClasses.insert(found.begin(), found.end());
            }
        } else if (node.kind == NodeKind::InterfaceDeclaration) {
            safe = false;
        } else if (node.kind == NodeKind::ImportDeclaration) {
            const auto& import = static_cast<const ImportDeclaration&>(node);
            if (import.source.find("parallel") != std::string::npos ||
                import.source.find("worker") != std::string::npos ||
                import.source.find("thread") != std::string::npos) {
                safe = false;
            }
        } else if (node.kind == NodeKind::ExportDeclaration) {
            // Exported values may be held by code outside this translation
            // unit. Keep the atomic ABI whenever that boundary exists.
            safe = false;
        } else if (node.kind == NodeKind::CallExpr) {
            const auto& call = static_cast<const CallExpr&>(node);
            if (call.callee && call.callee->kind == NodeKind::Identifier) {
                const auto& name = static_cast<const Identifier&>(*call.callee).name;
                if (name == "worker" || name == "spawnWorker") safe = false;
            }
            if (call.callee && call.callee->kind == NodeKind::MemberExpr) {
                const auto& member = static_cast<const MemberExpr&>(*call.callee);
                if (member.object && member.object->kind == NodeKind::Identifier &&
                    static_cast<const Identifier&>(*member.object).name ==
                        "parallel") {
                    safe = false;
                }
            }
        } else if (node.kind == NodeKind::NewExpr) {
            const auto& allocation = static_cast<const NewExpr&>(node);
            if (allocation.callee &&
                allocation.callee->kind == NodeKind::Identifier) {
                const auto& name =
                    static_cast<const Identifier&>(*allocation.callee).name;
                if (name == "Worker" || name == "Thread") safe = false;
            }
        }
        return false;
    }

    void readIdentifier(const Identifier& id) override {
        if (id.name == "parallel" || id.name == "worker" ||
            id.name == "Worker" || id.name == "Thread") {
            safe = false;
        }
        // std/concurrency SharedResource: the resource value crosses to its
        // owner thread (factory, forwarded calls, destroy), so its handle
        // counts must be atomic - a LocalRef<C> resource would race its
        // non-atomic count across threads. The exact ctor name covers the
        // unaliased import; the recorded handle type covers aliased uses
        // (any read of a SharedResource<T>-typed binding).
        if (id.name == "SharedResource") {
            safe = false;
        } else if (const Type* t = sema_.typeOf(id.nodeId)) {
            if (t->kind == TypeKind::Class && t->name == "SharedResource") {
                safe = false;
            }
        }
    }

private:
    const SemaResult& sema_;
};

bool scalarFieldType(const Type& type) {
    switch (type.kind) {
        case TypeKind::F64:
        case TypeKind::String:
        case TypeKind::Boolean:
        case TypeKind::Enum:
        case TypeKind::Native:
            return true;
        case TypeKind::Literal:
            return type.literalBase == TypeKind::F64 ||
                   type.literalBase == TypeKind::String ||
                   type.literalBase == TypeKind::Boolean;
        default:
            return false;
    }
}

const detail::ClassMemberModel* dataField(const detail::ClassModel& model,
                                          const std::string& name);

bool pureLocalValue(const Expr& value, const detail::ClassModel* receiver = nullptr) {
    switch (value.kind) {
        case NodeKind::NumberLiteral:
        case NodeKind::StringLiteral:
        case NodeKind::BoolLiteral:
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
            return true;
        case NodeKind::Identifier:
            return receiver == nullptr;
        case NodeKind::MemberExpr: {
            const auto& member = static_cast<const MemberExpr&>(value);
            if (!receiver || member.optional || !member.object ||
                member.object->kind != NodeKind::ThisExpr) return false;
            const auto* field = dataField(*receiver, member.property);
            return field && !field->isStatic && scalarFieldType(field->type);
        }
        case NodeKind::UnaryExpr: {
            const auto& unary = static_cast<const UnaryExpr&>(value);
            return unary.operand && unary.op != UnaryOp::Delete &&
                   pureLocalValue(*unary.operand, receiver);
        }
        case NodeKind::BinaryExpr: {
            const auto& binary = static_cast<const BinaryExpr&>(value);
            return binary.left && binary.right &&
                   pureLocalValue(*binary.left, receiver) &&
                   pureLocalValue(*binary.right, receiver);
        }
        case NodeKind::LogicalExpr: {
            const auto& logical = static_cast<const LogicalExpr&>(value);
            return logical.left && logical.right &&
                   pureLocalValue(*logical.left, receiver) &&
                   pureLocalValue(*logical.right, receiver);
        }
        case NodeKind::ConditionalExpr: {
            const auto& conditional = static_cast<const ConditionalExpr&>(value);
            return conditional.condition && conditional.whenTrue &&
                   conditional.whenFalse &&
                   pureLocalValue(*conditional.condition, receiver) &&
                   pureLocalValue(*conditional.whenTrue, receiver) &&
                   pureLocalValue(*conditional.whenFalse, receiver);
        }
        default:
            return false;
    }
}

bool stackSafeConstructor(const detail::ClassModel& model) {
    if (!model.decl || !model.baseName.empty()) {
        return false;
    }
    const ConstructorDeclaration* constructor = nullptr;
    for (const detail::ClassMemberModel& member : model.members) {
        if (member.hasInitializer || member.isWeak) return false;
        if (member.ctor != nullptr) {
            if (constructor != nullptr) return false;
            constructor = member.ctor;
        }
    }
    if (constructor == nullptr || constructor->body == nullptr) return true;
    if (constructor->body->kind != NodeKind::BlockStatement) return false;
    const auto& body = static_cast<const BlockStatement&>(*constructor->body);
    for (const StmtPtr& statement : body.body) {
        if (!statement || statement->kind != NodeKind::expressionstatement) {
            return false;
        }
        const auto& expression =
            static_cast<const expressionstatement&>(*statement).expression;
        if (!expression || expression->kind != NodeKind::AssignmentExpr) return false;
        const auto& assignment = static_cast<const AssignmentExpr&>(*expression);
        if (assignment.op != AssignOp::Assign || !assignment.target ||
            assignment.target->kind != NodeKind::MemberExpr || !assignment.value) {
            return false;
        }
        const auto& target = static_cast<const MemberExpr&>(*assignment.target);
        if (!target.object || target.object->kind != NodeKind::ThisExpr ||
            target.property.empty() || !pureLocalValue(*assignment.value)) {
            return false;
        }
        bool fieldFound = false;
        for (const detail::ClassMemberModel& member : model.members) {
            if (member.name == target.property && member.field != nullptr) {
                fieldFound = true;
                break;
            }
        }
        if (!fieldFound) return false;
    }
    return true;
}

const detail::ClassMemberModel* dataField(const detail::ClassModel& model,
                                          const std::string& name) {
    for (const detail::ClassMemberModel& member : model.members) {
        if (member.name == name && member.field != nullptr && !member.isWeak) {
            return &member;
        }
    }
    return nullptr;
}

bool safeGetter(const detail::ClassModel& model, const std::string& name,
                bool allowComputation = false) {
    for (const detail::ClassMemberModel& member : model.members) {
        if (member.name != name || member.method == nullptr || member.isAbstract || member.isVirtual ||
            member.method->isStatic || !member.method->params.empty() ||
            member.method->body == nullptr ||
            member.method->body->kind != NodeKind::BlockStatement) {
            continue;
        }
        const auto& body = static_cast<const BlockStatement&>(*member.method->body);
        if (body.body.size() != 1 || !body.body.front() ||
            body.body.front()->kind != NodeKind::ReturnStatement) {
            return false;
        }
        const auto& ret = static_cast<const ReturnStatement&>(*body.body.front());
        if (ret.argument && allowComputation) return pureLocalValue(*ret.argument, &model);
        if (!ret.argument || ret.argument->kind != NodeKind::MemberExpr) return false;
        const auto& field = static_cast<const MemberExpr&>(*ret.argument);
        if (!field.object || field.object->kind != NodeKind::ThisExpr) return false;
        return dataField(model, field.property) != nullptr;
    }
    return false;
}

bool trivialScalarField(const Type& type) {
    return type.kind == TypeKind::F64 || type.kind == TypeKind::Native ||
           type.kind == TypeKind::Boolean || type.kind == TypeKind::Enum;
}

// A field type whose value can be copied into an inline (contained) element
// struct without changing observable behavior, provided the element's own
// identity is never observed (the containment proofs only admit scalar field
// reads and scalar getter results): scalars and strings copy by value, and a
// class/array handle field copies as a handle, preserving the identity of
// the *field* value. Weak links and cycle-collector handles are excluded,
// as are function values and unresolved type parameters.
bool containmentFieldType(const Type& type) {
    if (scalarFieldType(type)) return true;
    switch (type.kind) {
        case TypeKind::Class: {
            const detail::ClassModel* model =
                detail::ModelRegistry::get().classByName(type.name);
            return model != nullptr && !model->cycleCollector;
        }
        case TypeKind::Array:
        case TypeKind::Nullable:
            return type.parts.size() == 1 && containmentFieldType(type.parts[0]);
        case TypeKind::Union:
            return !type.parts.empty() &&
                   std::all_of(type.parts.begin(), type.parts.end(),
                               [](const Type& part) {
                                   return containmentFieldType(part);
                               });
        default:
            return false;
    }
}

// Generalized by the fresh-return lane: with `allowReturnReads`, a generic
// read may also be a bare-identifier return of the binding in the expected
// enclosing top-level function (`returnOwner`, which must be a top-level
// FunctionDeclaration in `topFunctionIds`); the owners of accepted return
// reads are collected into `returnOwners` as caller dependencies. Every
// other lane keeps the original contract byte-for-byte (both maps required,
// field-receiver reads only).
bool indexBindingReadsFields(const EscapeScan& scan, const SemaResult& sema,
                             const VariableDeclarator& binding,
                             const detail::ClassModel& model, int frame,
                             bool allowReturnReads = false,
                             std::unordered_set<std::uint32_t>* returnOwners = nullptr,
                             const std::unordered_set<std::uint32_t>* topFunctionIds = nullptr,
                             std::uint32_t returnOwner = 0) {
    if (scan.writtenBindings.contains(binding.nodeId)) return false;
    const auto key = std::to_string(binding.nodeId);
    if (scan.memberWrites.contains(key) || scan.methodUses.contains(key)) return false;
    const auto reads = scan.uses.find(key);
    const auto members = scan.memberUses.find(key);
    if (reads == scan.uses.end()) return false;
    if (!allowReturnReads && members == scan.memberUses.end()) return false;
    std::unordered_set<std::uint32_t> fields;
    if (members != scan.memberUses.end()) {
        for (const ObjectUse& use : members->second) {
            if (!use.member || use.member->optional || use.frame != frame) return false;
            const auto* field = dataField(model, use.member->property);
            const Type* type = sema.typeOf(use.member->nodeId);
            if (!field || field->isStatic || !type || !trivialScalarField(*type)) return false;
            fields.insert(use.identifier);
        }
    }
    for (const auto& read : reads->second) {
        if (read.second != frame) return false;
        if (fields.contains(read.first)) continue;
        if (!allowReturnReads) return false;
        bool returnRead = false;
        const auto rets = scan.returnUses.find(key);
        if (rets != scan.returnUses.end() && topFunctionIds != nullptr &&
            topFunctionIds->contains(returnOwner)) {
            for (const ReturnUse& ret : rets->second) {
                if (ret.identifier == read.first && ret.frame == frame &&
                    ret.owner == returnOwner) {
                    returnRead = true;
                    break;
                }
            }
        }
        if (!returnRead) return false;
        if (returnOwners != nullptr) returnOwners->insert(returnOwner);
    }
    return true;
}

// A closed set of scalar-only implementations can be stored directly when
// the interface element is only used as a receiver for a pure scalar method.
std::string proveInterfaceValueArray(const EscapeScan& scan, const SemaResult& sema,
                                     const detail::ObjectModel& model,
                                     const std::string& binding, int frame) {
    if (!model.isInterface || model.hasIndex) return {};
    const auto pushes = scan.methodUses.find(binding);
    const auto indices = scan.indexUses.find(binding);
    const auto members = scan.indexedMemberUses.find(binding);
    if (pushes == scan.methodUses.end() || indices == scan.indexUses.end() ||
        members == scan.indexedMemberUses.end() ||
        scan.indexedMemberWrites.contains(binding)) return {};

    std::vector<const detail::ClassModel*> alternatives;
    for (const MethodUse& use : pushes->second) {
        if (use.frame != frame || !use.member || use.member->property != "push" ||
            !use.call || use.call->optional || use.call->arguments.size() != 1 ||
            !use.call->arguments.front() ||
            use.call->arguments.front()->kind != NodeKind::NewExpr) return {};
        const auto& fresh = static_cast<const NewExpr&>(*use.call->arguments.front());
        const auto* type = sema.typeOf(fresh.nodeId);
        const auto* concrete = type ? detail::classModelOf(*type) : nullptr;
        const auto* identifier = fresh.callee && fresh.callee->kind == NodeKind::Identifier
            ? &static_cast<const Identifier&>(*fresh.callee) : nullptr;
        if (!concrete || !identifier || identifier->name != concrete->name ||
            concrete->builtin || concrete->local || concrete->cycleCollector ||
            !concrete->typeParams.empty() || !stackSafeConstructor(*concrete) ||
            std::any_of(fresh.arguments.begin(), fresh.arguments.end(), [](const ExprPtr& arg) {
                return !arg || arg->kind == NodeKind::SpreadElement;
            })) return {};
        if (std::find(alternatives.begin(), alternatives.end(), concrete) == alternatives.end()) {
            // Keep the largest alternative small and the visit table bounded.
            if (alternatives.size() == 8) return {};
            std::size_t fieldCount = 0;
            if (!std::all_of(concrete->members.begin(), concrete->members.end(),
                             [&](const detail::ClassMemberModel& member) {
                    if (!member.field || member.isStatic) return true;
                    return ++fieldCount <= 4 && !member.isWeak &&
                           (trivialScalarField(member.type) ||
                            member.type.kind == TypeKind::String);
                })) return {};
            alternatives.push_back(concrete);
        }
    }
    if (alternatives.empty()) return {};

    std::unordered_set<std::uint32_t> consumedIndices;
    for (const IndexedMemberUse& use : members->second) {
        if (!use.member || use.member->optional || use.frame != frame) return {};
        const auto call = scan.indexedCalls.find(use.member->nodeId);
        if (call == scan.indexedCalls.end() || call->second->optional ||
            !call->second->arguments.empty() || !call->second->typeArgs.empty()) return {};
        const auto* type = sema.typeOf(call->second->nodeId);
        const auto* method = detail::findObjectField(model, use.member->property);
        if (!type || !trivialScalarField(*type) || !method || !method->isMethod ||
            method->optional || method->type.kind != TypeKind::Function ||
            method->type.parts.size() != 1) return {};
        for (const auto* concrete : alternatives) {
            if (!safeGetter(*concrete, use.member->property, /*allowComputation=*/true)) return {};
        }
        consumedIndices.insert(use.index);
    }
    for (const IndexUse& use : indices->second) {
        if (!consumedIndices.contains(use.expression)) return {};
    }

    std::string cpp = "std::variant<";
    for (std::size_t i = 0; i < alternatives.size(); ++i) {
        if (i != 0) cpp += ", ";
        cpp += alternatives[i]->cpp;
    }
    return cpp + ">";
}

// Only after isPrivateConstructionDag: all edges are immutable and there
// are no callbacks, captures, ref parameters, accessors or suspension.
// A recursive reader that performs no writes and invokes only itself
// cannot rebind the caller's last owner while it borrows a child slot.
void borrowDagChildren(const Program& program, const SemaResult& sema,
                       std::unordered_set<std::uint32_t>& borrows) {
    for (const auto& stmt : program.body) {
        if (!stmt || stmt->kind != NodeKind::FunctionDeclaration) continue;
        const auto& fn = static_cast<const FunctionDeclaration&>(*stmt);
        if (!fn.body || fn.body->kind != NodeKind::BlockStatement) continue;
        WriteNameScan writes;
        writes.walk(*fn.body);
        if (!writes.names.empty()) continue;
        CallSiteScan calls;
        calls.walk(*fn.body);
        if (!std::all_of(calls.calls.begin(), calls.calls.end(), [&](const CallExpr* call) {
                if (!call->callee || call->callee->kind != NodeKind::Identifier) return false;
                const auto it = sema.resolvedBindings.find(call->callee->nodeId);
                return it != sema.resolvedBindings.end() && it->second == fn.nodeId;
            })) continue;

        for (const auto& st : static_cast<const BlockStatement&>(*fn.body).body) {
            if (!st || st->kind != NodeKind::VariableDeclaration) continue;
            const auto& decl = static_cast<const VariableDeclaration&>(*st);
            if (decl.kind != VarKind::Const || decl.declarations.size() != 1) continue;
            const auto& d = decl.declarations.front();
            if (!d || !d->init || d->init->kind != NodeKind::MemberExpr) continue;
            const auto& field = static_cast<const MemberExpr&>(*d->init);
            if (!field.object || field.object->kind != NodeKind::Identifier) continue;
            const auto root = sema.resolvedBindings.find(field.object->nodeId);
            if (root == sema.resolvedBindings.end()) continue;
            for (const auto& param : fn.params) {
                // arrayRefDeclText checks the exact field and handle types.
                if (param && param->nodeId == root->second) borrows.insert(d->nodeId);
            }
        }
    }
}

}  // namespace

void Generator::analyzeEscapeAllocations(const Program& program) {
    stackAllocDecls_.clear();
    stackAliasDecls_.clear();
    stackValueArrayDecls_.clear();
    valueArrayIndexBindings_.clear();
    interfaceValueArrayTypes_.clear();
    scalarArrayFields_.clear();
    nonOwningParamDecls_.clear();
    identityBorrowParamDecls_.clear();
    lastUseMoveDecls_.clear();
    freshReturnFunctions_.clear();
    freshResultDecls_.clear();
    freshDirectReturnExprs_.clear();
    freshCallDecls_.clear();
    LocalRefSafetyScan localRefScan(sema_);
    const ClassDeclaration* soleClass = nullptr;
    bool multipleClasses = false;
    for (const StmtPtr& statement : program.body) {
        if (statement && statement->kind == NodeKind::ClassDeclaration) {
            if (soleClass) multipleClasses = true;
            soleClass = static_cast<const ClassDeclaration*>(statement.get());
        }
        if (statement) localRefScan.walk(*statement);
    }
    const auto models = detail::ModelRegistry::get().allClasses();
    for (detail::ClassModel* model : models) {
        // Only models declared in this unit may be (re)decided here: in
        // whole-program mode the registry persists across units, and a
        // consuming unit must not flip a class's handle ABI after its
        // declaring unit emitted it. Builtin models (decl == nullptr) are
        // never owned and so never flipped.
        if (model && classOwnedByThisUnit(*model)) {
            model->localRef = false;
            model->plainValueOnly = false;
            if (model->decl) {
                const auto cc = sema_.cycleEligible.find(model->decl->nodeId);
                // Restore the original verdict on a second emission pass.
                // A missing entry must never turn off an existing collector.
                if (cc != sema_.cycleEligible.end()) model->cycleCollector = cc->second;
            }
        }
    }
    // Per-type LocalRef eligibility. The unit-wide gate above still covers
    // thread/export/interface exposure; weak exposure is decided per class:
    // a class targeted by a weak field or WeakExpr, a class that declares a
    // weak field of its own, and a class with a method returning its own
    // type stay on the atomic Ref ABI (a weak link only spells for Ref, and
    // returning `this` needs a shared_ptr<Self>), while unrelated classes in
    // the same unit may still use the non-atomic counter. A weak field with
    // no nominal class target cannot be attributed and reinstates the gate.
    std::unordered_set<std::string> weakTargetedClasses =
        localRefScan.weakTargetedClasses;
    bool hasOpaqueWeakField = false;
    for (detail::ClassModel* model : models) {
        if (model == nullptr) continue;
        for (const detail::ClassMemberModel& member : model->members) {
            if (!member.isWeak) continue;
            std::unordered_set<std::string> found;
            collectClassTypeNames(member.type, found);
            if (found.empty()) {
                hasOpaqueWeakField = true;
            } else {
                weakTargetedClasses.insert(found.begin(), found.end());
            }
        }
    }
    // Builtin models are excluded: the Error hierarchy (TypeError..
    // AggregateError derive from Error) is registered unconditionally, so
    // counting it would poison the gate for every unit. A user class that
    // extends Error (or any other base) is not builtin and still trips it.
    const bool hasInheritance = std::any_of(
        models.begin(), models.end(), [](const detail::ClassModel* model) {
            return model && !model->builtin && !model->baseName.empty();
        });
    const detail::ClassModel* privateDag = nullptr;
    if (localRefScan.safe && !hasOpaqueWeakField &&
        options_.workers.empty() && !hasInheritance) {
        for (detail::ClassModel* model : models) {
            if (!model || model->local || !model->decl || model->decl->isExported ||
                !classOwnedByThisUnit(*model) ||
                !model->baseName.empty() ||
                !model->decl->implementsTypes.empty() ||
                weakTargetedClasses.count(model->name) != 0) {
                continue;
            }
            bool abiSensitiveUse = false;
            for (const detail::ClassMemberModel& member : model->members) {
                if (member.isWeak) {
                    abiSensitiveUse = true;
                    break;
                }
                if (member.method != nullptr && member.method->returnType != nullptr) {
                    if (auto resolved = typeOfNode(*member.method->returnType)) {
                        if (containsClassType(*resolved, model->name)) {
                            abiSensitiveUse = true;
                            break;
                        }
                    }
                }
            }
            if (abiSensitiveUse) continue;
            if (model->cycleCollector) {
                if (multipleClasses || model->decl != soleClass) continue;
                if (!sema_.cycleEligible.contains(model->decl->nodeId)) continue;
                const bool intrinsicParse = !hasValueBinding("parseTo") &&
                    !functions_.contains("parseTo") && !importBindings_.contains("parseTo");
                if (!detail::isPrivateConstructionDag(program, sema_, *model, intrinsicParse))
                    continue;
                borrowDagChildren(program, sema_, arrayRefDecls_);
                privateDag = model;
                model->cycleCollector = false;
            }
            model->localRef = true;
        }
    }
    std::unordered_set<std::uint32_t> exportedBindings;
    std::unordered_set<std::uint32_t> globalBindings;
    std::unordered_set<std::string> namedExports;
    for (const StmtPtr& statement : program.body) {
        if (moduleNeedsGlobals_ && statement && statement->kind == NodeKind::VariableDeclaration) {
            const auto& declaration = static_cast<const VariableDeclaration&>(*statement);
            for (const auto& binding : declaration.declarations) {
                if (binding) globalBindings.insert(binding->nodeId);
            }
        }
        if (!statement || statement->kind != NodeKind::ExportDeclaration) continue;
        const auto& exported = static_cast<const ExportDeclaration&>(*statement);
        if (exported.source.empty()) {
            for (const auto& specifier : exported.specifiers) {
                if (specifier) namedExports.insert(specifier->local);
            }
            if (exported.defaultExpr && exported.defaultExpr->kind == NodeKind::Identifier) {
                namedExports.insert(static_cast<const Identifier&>(*exported.defaultExpr).name);
            }
        }
        if (!exported.declaration ||
            exported.declaration->kind != NodeKind::VariableDeclaration) continue;
        const auto& declaration =
            static_cast<const VariableDeclaration&>(*exported.declaration);
        for (const VariableDeclaratorPtr& binding : declaration.declarations) {
            if (binding) exportedBindings.insert(binding->nodeId);
        }
    }
    const auto isExported = [&](const VariableDeclarator& binding, int frame) {
        return exportedBindings.count(binding.nodeId) != 0 ||
            (frame == 0 && binding.id && binding.id->kind == NodeKind::Identifier &&
             namedExports.count(static_cast<const Identifier&>(*binding.id).name) != 0);
    };
    // Direct module-scope declarators: emitModuleVar (not the statement
    // declarator path) spells these, so the fixed-size scalar literal lane
    // never admits them -- a nested declaration inside top-level statements
    // (the template-format loop locals) is not in this set and stays
    // eligible.
    std::unordered_set<std::uint32_t> moduleBindingIds;
    for (const StmtPtr& statement : program.body) {
        if (!statement || statement->kind != NodeKind::VariableDeclaration) {
            continue;
        }
        const auto& moduleDecl =
            static_cast<const VariableDeclaration&>(*statement);
        for (const auto& binding : moduleDecl.declarations) {
            if (binding) moduleBindingIds.insert(binding->nodeId);
        }
    }
    EscapeScan scan(sema_);
    for (const StmtPtr& statement : program.body) {
        if (statement) scan.walk(*statement);
    }

    std::unordered_map<std::uint32_t, const FunctionDeclaration*> functionsById;
    for (const StmtPtr& statement : program.body) {
        if (statement && statement->kind == NodeKind::FunctionDeclaration) {
            functionsById.emplace(statement->nodeId,
                static_cast<const FunctionDeclaration*>(statement.get()));
        }
    }
    const auto directCallee = [&](const CallExpr& call) -> const FunctionDeclaration* {
        if (!call.callee || !scan.directCalleeUses.contains(call.callee->nodeId)) return nullptr;
        const auto binding = sema_.resolvedBindings.find(call.callee->nodeId);
        if (binding == sema_.resolvedBindings.end()) return nullptr;
        const auto function = functionsById.find(binding->second);
        return function == functionsById.end() ? nullptr : function->second;
    };
    // Parameters admitted with an identity return among their accounted
    // uses live in identityBorrowParamDecls_ (Generator member, cleared
    // above beside nonOwningParamDecls_). A stack candidate passed to one
    // stays heap-owned: returning the borrowed object must hand the caller
    // an owning handle to that same object, which a frame-local automatic
    // does not have.
    // Borrowed array parameters proved below. The fixpoint records its
    // decisions here (paramBorrows' borrowed-position check reads this set)
    // and mirrors each one into nonOwningParamDecls_, whose emitters spell
    // `const Array<E>&`; the post-pass demotion below removes any decision
    // a stack value-array source would make unbindable.
    std::unordered_set<std::uint32_t> arrayBorrowDecisions;
    const auto nonOwningArgument = [&](const CallArgUse& use) {
        const auto* callee = use.call ? directCallee(*use.call) : nullptr;
        return callee && use.argument < callee->params.size() &&
               callee->params[use.argument] &&
               !identityBorrowParamDecls_.contains(callee->params[use.argument]->nodeId) &&
               nonOwningParamDecls_.contains(callee->params[use.argument]->nodeId);
    };
    // Function-local bindings (parameters plus every declarator in the body)
    // for the body-safety scan: a plain assignment to one of these cannot
    // drop a handle owned by the caller.
    std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>>
        localBindingsByFunction;
    for (const StmtPtr& statement : program.body) {
        if (!statement || statement->kind != NodeKind::FunctionDeclaration) continue;
        const auto& function = static_cast<const FunctionDeclaration&>(*statement);
        auto& locals = localBindingsByFunction[function.nodeId];
        for (const ParameterPtr& parameter : function.params) {
            if (parameter) locals.insert(parameter->nodeId);
        }
        if (function.body) {
            LocalBindingScan localScan;
            localScan.walk(*function.body);
            locals.insert(localScan.bindings.begin(), localScan.bindings.end());
        }
    }
    const std::unordered_set<std::uint32_t> noBindings;

    // Every getter call in the unit whose receiver's class proves the method
    // a pure field read/computation (safeGetter): admitted in any body.
    std::unordered_set<std::uint32_t> safeGetterCalls;
    for (const auto& entry : scan.methodUses) {
        for (const MethodUse& use : entry.second) {
            if (use.member == nullptr || use.call == nullptr || use.call->optional ||
                !use.call->arguments.empty() || !use.call->typeArgs.empty() ||
                use.member->optional || use.member->object == nullptr ||
                use.member->object->kind != NodeKind::Identifier) {
                continue;
            }
            const Type* receiverType = sema_.typeOf(use.member->object->nodeId);
            const detail::ClassModel* receiverModel =
                receiverType != nullptr && receiverType->kind == TypeKind::Class
                    ? detail::ModelRegistry::get().classByName(receiverType->name)
                    : nullptr;
            if (receiverModel != nullptr &&
                safeGetter(*receiverModel, use.member->property)) {
                safeGetterCalls.insert(use.call->nodeId);
            }
        }
    }

    // Verified pure std/math calls, admitted in any body by the safety scan:
    // member calls on the `Math` identifier bound by `import Math from
    // "std/math"` (the binding id is that import declaration's node id, the
    // key sema registers both ambient and imported bindings under) naming a
    // stateless helper of src/std/math/include/cp3/std/math.hpp -- every
    // inline there except `random`, whose thread_local generator is state --
    // with scalar (number/native) arguments and no spread. A user `Math`
    // shadow resolves to a different binding and never reaches this set.
    std::unordered_set<std::uint32_t> pureMathCalls;
    {
        static const char* const kPureMath[] = {
            "sqrt", "cbrt", "pow", "abs", "floor", "ceil", "round", "trunc",
            "log", "log2", "log10", "sin", "cos", "tan", "asin", "acos",
            "atan", "atan2", "sinh", "cosh", "tanh", "asinh", "acosh",
            "atanh", "exp", "log1p", "sign", "hypot", "min", "max", "gcd",
            "lcm", "clamp", "lerp"};
        std::unordered_set<std::uint32_t> stdMathBindings;
        for (const StmtPtr& statement : program.body) {
            if (!statement ||
                statement->kind != NodeKind::ImportDeclaration) {
                continue;
            }
            const auto& import =
                static_cast<const ImportDeclaration&>(*statement);
            if (import.source == "std/math" &&
                (import.defaultBinding == "Math" ||
                 import.namespaceBinding == "Math")) {
                stdMathBindings.insert(import.nodeId);
            }
        }
        for (const std::uint32_t binding : stdMathBindings) {
            const auto uses =
                scan.methodUses.find(std::to_string(binding));
            if (uses == scan.methodUses.end()) continue;
            for (const MethodUse& use : uses->second) {
                if (use.member == nullptr || use.call == nullptr ||
                    use.member->optional || use.call->optional ||
                    !use.call->typeArgs.empty()) {
                    continue;
                }
                bool pure = false;
                for (const char* name : kPureMath) {
                    if (use.member->property == name) pure = true;
                }
                if (!pure) continue;
                bool scalarArgs = true;
                for (const ExprPtr& argument : use.call->arguments) {
                    if (argument == nullptr ||
                        argument->kind == NodeKind::SpreadElement) {
                        scalarArgs = false;
                        break;
                    }
                    const Type* argType =
                        sema_.typeOf(argument->nodeId);
                    if (argType == nullptr ||
                        !(argType->kind == TypeKind::F64 ||
                          argType->kind == TypeKind::Native ||
                          (argType->kind == TypeKind::Literal &&
                           argType->literalBase == TypeKind::F64))) {
                        scalarArgs = false;
                        break;
                    }
                }
                if (scalarArgs) pureMathCalls.insert(use.call->nodeId);
            }
        }
    }

    // Intrinsic `parseTo` calls (unshadowed, mirroring
    // PureLeafFunctionScan's predicate): stateless numeric conversions
    // that cannot retain a tracked argument, admitted alongside the
    // pure-math calls above. A shadowed parseTo (user function, value
    // binding, or import) is an ordinary call and stays gated there.
    if (!hasValueBinding("parseTo") && functions_.count("parseTo") == 0 &&
        importBindings_.count("parseTo") == 0) {
        ParseToCallScan parseToScan;
        for (const StmtPtr& statement : program.body) {
            if (statement) parseToScan.walk(*statement);
        }
        pureMathCalls.insert(parseToScan.calls.begin(),
                             parseToScan.calls.end());
    }

    // Transparent callees: bodies that pass the safety scan with nothing
    // tracked. They write only their own locals, construct only stack-safe
    // objects, and call only getters, themselves, or other transparent
    // callees, so they cannot retain an argument, mutate reachable state,
    // or drop the caller's last handle. Computed as a least fixpoint (a
    // self-recursive body is admitted through its own call).
    std::unordered_set<std::uint32_t> transparentFunctions;
    for (bool changed = true; changed;) {
        changed = false;
        for (const StmtPtr& statement : program.body) {
            if (!statement || statement->kind != NodeKind::FunctionDeclaration) continue;
            const auto& function = static_cast<const FunctionDeclaration&>(*statement);
            if (!function.body || function.isAsync ||
                transparentFunctions.count(function.nodeId) != 0) continue;
            const auto locals = localBindingsByFunction.find(function.nodeId);
            // A body containing `as`/`!` can hide calls and stores from the
            // safety scan (StructuralWalk does not descend into those
            // operands), so it is never transparent: `(evil() as number)`
            // must not smuggle a mutating call past the summary. Same
            // fail-closed rejection paramBorrows applies to candidates.
            {
                AsNonNullScan asScan;
                asScan.walk(*function.body);
                if (asScan.found) continue;
            }
            FunctionBodySafetyScan safety(
                sema_, function.nodeId,
                locals == localBindingsByFunction.end() ? noBindings : locals->second,
                noBindings, noBindings, noBindings, safeGetterCalls,
                transparentFunctions, scan.directCalleeUses, functionsById,
                pureMathCalls);
            safety.walk(*function.body);
            if (safety.safe) {
                transparentFunctions.insert(function.nodeId);
                changed = true;
            }
        }
    }

    // Summarize borrowed class parameters over general bodies. A parameter
    // can use a C++ reference when its handle itself never escapes for the
    // call's duration: every use of the parameter (or of a local alias,
    // `const y = p` chains included) is a data-field read, a verified getter
    // receiver, or an argument at a position the callee summary proves
    // borrowed (or the same position in a self-recursive call); the body
    // passes the safety scan, so the callee retains, returns, and does not
    // mutate the argument, and no statement can replace the caller's last
    // owning handle. This covers multi-statement / multi-parameter bodies
    // and generic readers uniformly, and recursive read-only traversals such
    // as `check(node.children[i])`. Exported functions and functions used as
    // values keep the owning ABI. Anything not fully accounted for keeps
    // Ref<T>. Computed as a least fixpoint over the summaries.
    //
    // Two accounted uses go beyond field/getter/call-arg reads:
    //  * Identity returns: `return <tracked>` when the resolved return type
    //    is exactly the parameter's handle type. The caller receives an
    //    owning copy of the same handle either way; the safety scan still
    //    bans every statement that could retain or otherwise reach the
    //    argument before the return. Covers f1/f2/f3-style pass-throughs.
    //    Such parameters are spelled `const Handle&` (the identityBorrow-
    //    ParamDecls_ set: patterns.cpp/call_args.cpp) so the return copy-
    //    constructs the owning handle; that spelling is admitted only when
    //    the parameter itself has no direct member/method/call-arg use
    //    (those assume the ordinary borrowed `T&` receiver) and its handle
    //    spelling is Ref<T>/LocalRef<T>/CycleRef<T> -- otherwise it stays
    //    owning. CycleRef handles borrow under the same proof: the
    //    outermost caller handle still owns the object for the call, the
    //    proof excludes every store/escape of the parameter (below), and
    //    field stores through the borrowed handle release their old
    //    targets exactly as a by-value copy would (cycle.hpp suspects are
    //    queued by those releases and by the eventual drop of the
    //    outermost owner, never by the eliminated copy pair itself).
    //  * Array parameters (`Array<E>`): index-object reads, a `length`
    //    receiver read, indexed element field/getter reads, identity
    //    returns, and arguments at likewise-borrowed array positions are
    //    accounted. Element writes (`arr[i] = v`, `arr[i]++`, nested
    //    index chains) through the parameter or a tracked alias are
    //    admitted on the same terms: the checked write helpers
    //    (`arrayWriteAtValue`/`arrayWriteAt`, array_extras.hpp) take
    //    `const Array<E>&` and store through the shared pointee vector,
    //    exactly as a by-value handle copy would, so the existing
    //    `const Array<E>&` spelling (patterns.cpp/call_args.cpp keep the
    //    handle and add `const&`) needs no mutable form -- and a mutable
    //    `Array<E>&` spelling is deliberately not used, because it could
    //    not bind temporary, const, or read-only-borrowed arguments at
    //    call sites. Everything else still rejects: rebinding the
    //    parameter (driver/scan), `length` writes, field writes through
    //    an element (`arr[i].field = v`), opaque index writes (`delete
    //    arr[i]`, destructuring targets), every method call on the
    //    parameter (`push`/`pop`/... are call shapes, not tracked writes,
    //    and stay rejected fail closed), and every other read. Nullable
    //    array parameters reject. Proved parameters enter
    //    nonOwningParamDecls_; a post-pass below demotes any parameter a
    //    stack value-array source (whose element spelling differs) feeds.
    //  * Class parameters with field writes: depth-1 member writes to
    //    data fields (`p.field = v`) mutate the pointee exactly as the
    //    by-value handle copy would. The write emitters address a handle
    //    with `->` unconditionally, and the read emitters address an
    //    identity-borrowed receiver with `->` too (class_expr.cpp), so a
    //    parameter written at depth 1 -- with depth-1 data-field reads
    //    and spellable bare call arguments beside the writes (a graph
    //    walk: read `p.next`, write `p.visited`, recurse) -- borrows as
    //    `const Handle&` (identityBorrowParamDecls_) instead of `T&`;
    //    writes through local aliases take either spelling. Getter/method
    //    calls on the parameter itself and deeper write chains still fit
    //    neither spelling and stay owning (fail closed).
    //  * String parameters (`string`): a value type, so every frame-1
    //    read is accounted (reads copy or bind the borrow for one
    //    expression/call); writes, method calls, captures, and async or
    //    non-direct callees reject, and the safety scan still bans
    //    rebinding and stores to non-locals. Spelled `const std::string&`;
    //    an identity return copy-constructs the result. A `ref` callee
    //    parameter position rejects in string mode (it spells `std::string&`,
    //    which the borrow cannot bind).
    //  * Any `as`/`!` in the body rejects every mode above: StructuralWalk
    //    does not descend into those operands, so wrapped uses are
    //    invisible to the use maps and the safety scan alike.
    const auto paramBorrows = [&](const FunctionDeclaration& function,
                                  const Parameter& parameter,
                                  std::size_t parameterIndex) -> bool {
        const auto symbol = sema_.symbols.find(parameter.nodeId);
        if (symbol == sema_.symbols.end()) return false;
        const Type& paramType = symbol->second.type;
        const bool isArrayParam = paramType.kind == TypeKind::Array;
        const bool isStringParam = !isArrayParam &&
                                   paramType.kind == TypeKind::String;
        // A nullable class parameter (`Node | null`, the `T?` shorthand)
        // spells `OptionalHandle<Handle>`: it admits only the identity
        // `const OptionalHandle<Handle>&` spelling below (there is no
        // `T&` spelling for a possibly-null pointee), and -- fail closed
        // -- only for CycleRef handles in this change. stripNullish
        // collapses Nullable<T> and T|null|undefined unions to T; any
        // other union keeps a non-Class stripped type and rejects here.
        const Type strippedParamType = detail::stripNullish(paramType);
        const bool isNullableClassParam =
            !isArrayParam && !isStringParam &&
            paramType.kind != TypeKind::Class &&
            (paramType.isNullable() || paramType.isUnion()) &&
            strippedParamType.kind == TypeKind::Class;
        if (!isArrayParam && !isStringParam &&
            paramType.kind != TypeKind::Class && !isNullableClassParam) {
            return false;
        }
        const detail::ClassModel* model = nullptr;
        const detail::ClassModel* elementModel = nullptr;
        if (isStringParam) {
            const auto ci = detail::classify(paramType);
            if (!ci.representable || ci.shape != detail::Shape::String) {
                return false;
            }
        } else if (isArrayParam) {
            // Nullable array parameters (`T[] | null`, a nullable-marked
            // array type) keep rejecting, consistent with the nullable
            // class gate above: there is no proven spelling for one.
            if (paramType.isNullable() || paramType.isUnion()) return false;
            if (paramType.parts.size() != 1) return false;
            const auto ci = detail::classify(paramType);
            if (!ci.representable || ci.shape != detail::Shape::Array) {
                return false;
            }
            if (paramType.parts.front().kind == TypeKind::Class) {
                elementModel = detail::ModelRegistry::get().classByName(
                    paramType.parts.front().name);
            }
        } else {
            model = detail::ModelRegistry::get().classByName(
                strippedParamType.name);
            if (model == nullptr) return false;
            if (isNullableClassParam) {
                // Nullable borrowing is admitted only where the identity
                // optional spelling is proven spellable end to end:
                // a cycle-collector class behind the
                // `OptionalHandle<CycleRef<T>>` spelling (the collector
                // argument in the header comment above applies to the
                // optional exactly as to the bare handle: `value()` /
                // `operator*` on a const OptionalHandle yield the const
                // CycleRef&, whose const shallow accessors are the same
                // mutable-pointee accessors Ref/LocalRef expose).
                if (!model->cycleCollector) return false;
                const auto nci = detail::classify(paramType);
                if (!nci.representable ||
                    nci.shape != detail::Shape::Optional ||
                    nci.cpp.rfind(
                        "::cp3::runtime::OptionalHandle<"
                        "::cp3::runtime::CycleRef<",
                        0) != 0) {
                    return false;
                }
            }
        }
        // StructuralWalk does not descend into AsExpr/NonNullExpr operands,
        // so any use wrapped in `as`/`!` is invisible to the use maps and
        // to FunctionBodySafetyScan: a `(p.field as number)` read would not
        // set paramDirectDataReadSeen/paramDirectUseBeyondIdentity (admitting
        // a borrowed spelling whose receiver form the wrapped read may not
        // fit), and a mutating call inside `as` would evade the safety scan
        // entirely
        // (including the pure-Math admission's neighbourhood). Fail closed:
        // any As/NonNull anywhere in the body rejects the borrow. This
        // loses borrows for bodies with unrelated casts; acceptable.
        if (function.body != nullptr) {
            AsNonNullScan asScan;
            asScan.walk(*function.body);
            if (asScan.found) return false;
        }
        // The resolved return type, annotation first, then sema's signature.
        // An identity return is accounted only on an exact type match.
        std::optional<Type> resolvedReturn;
        if (function.returnType) {
            resolvedReturn = typeOfNode(*function.returnType);
        }
        if (!resolvedReturn) {
            if (const auto fn = sema_.functions.find(function.nodeId);
                fn != sema_.functions.end()) {
                resolvedReturn = fn->second.returnType;
            }
        }
        const bool identityReturnType =
            resolvedReturn.has_value() && *resolvedReturn == paramType;
        bool identityReturnSeen = false;
        // Set when the parameter binding itself (not an alias) has an
        // accounted direct use that the identity spelling cannot emit:
        // a getter/method call, or (array/string modes) any direct
        // member/call-arg use. Identity params are spelled
        // `const Handle&` (see below); depth-1 data-field reads on the
        // parameter itself and bare call arguments at spellable
        // positions (the same position in a self-recursive call, or an
        // ordinary borrowed `T&` position) are forked into
        // paramDirectDataReadSeen / no flag respectively below, because
        // the read emitters address an identity receiver with `->`
        // (class_expr.cpp) and the call emitters pass `(*param)` to an
        // ordinary `T&` callee and the handle itself to an identity
        // callee (call_args.cpp). Aliases stay ordinary handle locals
        // and are unaffected. Any remaining direct use therefore
        // disqualifies the identity spelling and the parameter stays
        // owning (fail closed).
        bool paramDirectUseBeyondIdentity = false;
        // Class mode only: the parameter itself is the root of a depth-1
        // member write (`p.field = v`, `p.field++`). Such a body needs the
        // `const Handle&` spelling (the field-write emitters address the
        // handle with `->` unconditionally) -- see the gate at the end of
        // this proof.
        bool paramDirectWrites = false;
        // Class mode only: some tracked binding (the parameter or an
        // alias) is the root of a depth-1 member write. Nullable mode
        // rejects on this wholesale: the field-write emitters address
        // the receiver with `->` on the plain identifier text, which an
        // OptionalHandle cannot spell (its operator-> yields the held
        // handle, not the pointee) -- writes through a nullable binding
        // stay owning exactly as they are today.
        bool trackedMemberWriteSeen = false;
        // Class mode only: the parameter itself is the object of a
        // depth-1 data-field read (`p.field`, not a getter, not a write
        // target). Such reads fit the `const Handle&` spelling (the read
        // emitters address an identity receiver with `->`, exactly like
        // an owning handle), so they no longer disqualify it: combined
        // with a depth-1 write or an identity return this admits
        // read-write graph traversals (`walk(node)`) as identity borrows
        // instead of rejecting them to the owning spelling. A read-only
        // body keeps the ordinary `T&` spelling (and its `.` receiver).
        bool paramDirectDataReadSeen = false;
        std::unordered_set<std::uint32_t> tracked{parameter.nodeId};
        std::unordered_map<std::uint32_t, const AliasCandidate*> aliasOf;
        for (bool grew = true; grew;) {
            grew = false;
            for (const AliasCandidate& alias : scan.aliases) {
                if (alias.declaration == nullptr ||
                    tracked.count(alias.sourceBinding) == 0 ||
                    tracked.count(alias.binding) != 0 || alias.frame != 1 ||
                    scan.writtenBindings.count(alias.binding) != 0 ||
                    isExported(*alias.declaration, alias.frame)) {
                    continue;
                }
                tracked.insert(alias.binding);
                aliasOf[alias.binding] = &alias;
                grew = true;
            }
        }
        // Write-target shapes for the class mode (depth-1 parameter writes
        // vs. reads through the parameter); empty in array/string modes,
        // whose writes are classified by binding key below (element
        // writes admitted for arrays only; everything else rejected).
        WriteTargetScan writeTargets(sema_, parameter.nodeId, &tracked);
        if (!isArrayParam && !isStringParam && function.body != nullptr) {
            writeTargets.walk(*function.body);
        }
        std::unordered_set<std::uint32_t> allowedIds;
        std::unordered_set<std::uint32_t> allowedCalls;
        for (const auto& entry : aliasOf) allowedIds.insert(entry.second->sourceUse);
        for (const std::uint32_t binding : tracked) {
            const std::string key = std::to_string(binding);
            // Writes through a tracked binding:
            //  * array parameters: element writes (`arr[i] = v`,
            //    `arr[i]++`, nested index chains, rooted at the parameter
            //    or a tracked alias) are admitted -- they store through
            //    the shared pointee exactly as the by-value handle copy
            //    would, and neither replace nor retain the handle. Any
            //    member write (`arr.length = v`), field write through an
            //    element (`arr[i].field = v`), or opaque index write
            //    (`delete arr[i]`, a destructuring target) rejects.
            //  * string parameters: any field/index write rejects.
            //  * class parameters: a field write mutates the pointee exactly
            //    as the by-value handle copy would and neither replaces nor
            //    retains the handle, so depth-1 member writes to data fields
            //    are admitted (the end-of-proof gate selects the spelling
            //    the write emitters can address). Index-rooted writes on a
            //    class parameter stay rejected, as do index reads below.
            //    Storing the tracked value itself (`arr[0] = p`,
            //    `p.field = p`) stays rejected by the read accounting at
            //    the end of this proof: the stored read is not an accounted
            //    use. Writing some other handle through the parameter
            //    (`p.field = other`) is admitted, identically to today.
            const bool hasMemberWrites = scan.memberWrites.count(key) != 0;
            if (isArrayParam) {
                if (hasMemberWrites) return false;
                if (scan.indexedFieldWrites.count(key) != 0 ||
                    scan.opaqueIndexedWrites.count(key) != 0) {
                    return false;
                }
                // Classify every element write (`indexedElementWriteList`
                // is the per-write detail behind `indexedElementWrites`;
                // `indexedMemberWrites` records exactly these writes plus
                // the field-through-index writes rejected just above, so
                // an entry in neither list is unclassified and rejects).
                // Admitted shapes are the ones the checked write helpers
                // spell at any nesting: a plain `=` assignment
                // (`arrayWriteAtValue`, including the fused same-slot
                // form) and `++`/`--` on a number/native element
                // (`arrayWriteAt`). Compound assignments, cross-frame
                // writes, and optional indices reject fail closed; the
                // nested-shape restrictions of the fixed-size literal
                // lane do not apply here because those helpers are
                // value-returning at every position.
                const Type elemType =
                    paramType.parts.front().isLiteral()
                        ? paramType.parts.front().literalBaseType()
                        : paramType.parts.front();
                const bool elemNumeric =
                    elemType.kind == TypeKind::F64 ||
                    elemType.kind == TypeKind::Native;
                const auto elementWrites =
                    scan.indexedElementWriteList.find(key);
                if (elementWrites != scan.indexedElementWriteList.end()) {
                    for (const IndexedElementWrite& write :
                         elementWrites->second) {
                        if (write.frame != 1 || write.index == nullptr ||
                            write.index->optional) {
                            return false;
                        }
                        if (write.assignment != nullptr &&
                            write.update == nullptr) {
                            if (write.assignment->op != AssignOp::Assign ||
                                write.assignment->value == nullptr) {
                                return false;
                            }
                        } else if (write.update != nullptr &&
                                   write.assignment == nullptr) {
                            if ((write.update->op != UpdateOp::Increment &&
                                 write.update->op != UpdateOp::Decrement) ||
                                !elemNumeric) {
                                return false;
                            }
                        } else {
                            return false;
                        }
                    }
                } else if (scan.indexedMemberWrites.count(key) != 0) {
                    return false;
                }
            } else if (isStringParam) {
                if (scan.indexedMemberWrites.count(key) != 0 ||
                    hasMemberWrites) {
                    return false;
                }
            } else {
                if (scan.indexedMemberWrites.count(key) != 0 ||
                    scan.indexUses.count(key) != 0) {
                    return false;
                }
                if (hasMemberWrites) {
                    trackedMemberWriteSeen = true;
                    const auto writes = scan.memberWrites.find(key);
                    for (const MemberWrite& write : writes->second) {
                        const Type* memberType =
                            write.member != nullptr
                                ? sema_.typeOf(write.member->nodeId)
                                : nullptr;
                        const detail::ClassMemberModel* field =
                            write.member != nullptr
                                ? dataField(*model, write.member->property)
                                : nullptr;
                        if (write.member == nullptr || write.frame != 1 ||
                            write.member->optional || field == nullptr ||
                            field->isStatic || memberType == nullptr ||
                            memberType->kind == TypeKind::Function) {
                            return false;
                        }
                        // CycleRef severance guard: a depth-1 write to a
                        // self-typed field (`next: Node`, possibly
                        // nullable) can write the very slot the borrowed
                        // reference binds when the pointee sits in a
                        // 1-cycle (`holder.next === holder`), silently
                        // re-targeting the borrow mid-call. Reject only
                        // self-typed fields for cycle-collector classes;
                        // other depth-1 writes keep the graph-walk win.
                        if (model != nullptr && model->cycleCollector) {
                            const Type strippedFieldType =
                                detail::stripNullish(field->type);
                            if (strippedFieldType == strippedParamType ||
                                (strippedFieldType.kind ==
                                     TypeKind::Class &&
                                 strippedParamType.kind ==
                                     TypeKind::Class &&
                                 strippedFieldType.name ==
                                     strippedParamType.name)) {
                                return false;
                            }
                        }
                    }
                    if (binding == parameter.nodeId) {
                        paramDirectWrites = true;
                    }
                }
            }
            if (isArrayParam || isStringParam) {
                const auto indices = scan.indexUses.find(key);
                if (indices != scan.indexUses.end()) {
                    for (const IndexUse& use : indices->second) {
                        if (use.frame != 1 || use.optional) return false;
                        allowedIds.insert(use.identifier);
                    }
                }
                // Direct element reads `bodies[i].field` / getter calls
                // `bodies[i].get()`: the index-object read above already
                // accounts the parameter read; the element access itself
                // must be a data-field read or a verified getter on the
                // element class, exactly as for a class receiver.
                const auto indexed = scan.indexedMemberUses.find(key);
                if (isArrayParam && indexed != scan.indexedMemberUses.end()) {
                    if (elementModel == nullptr || elementModel->cycleCollector) {
                        return false;
                    }
                    for (const IndexedMemberUse& use : indexed->second) {
                        if (use.member == nullptr || use.frame != 1 ||
                            use.member->optional) {
                            return false;
                        }
                        const auto called =
                            scan.indexedCalls.find(use.member->nodeId);
                        if (called != scan.indexedCalls.end()) {
                            const CallExpr* call = called->second;
                            if (call == nullptr || call->optional ||
                                !call->arguments.empty() ||
                                !call->typeArgs.empty() ||
                                !safeGetter(*elementModel, use.member->property)) {
                                return false;
                            }
                            allowedCalls.insert(call->nodeId);
                        } else {
                            const Type* memberType =
                                sema_.typeOf(use.member->nodeId);
                            if (dataField(*elementModel, use.member->property) ==
                                    nullptr ||
                                memberType == nullptr ||
                                memberType->kind == TypeKind::Function) {
                                return false;
                            }
                        }
                    }
                }
            }
            const auto members = scan.memberUses.find(key);
            const auto methods = scan.methodUses.find(key);
            if (members != scan.memberUses.end()) {
                for (const ObjectUse& use : members->second) {
                    if (use.member == nullptr || use.frame != 1 ||
                        use.member->optional) {
                        return false;
                    }
                    if (isArrayParam || isStringParam) {
                        // The only modeled array/string member reads are
                        // `length` and, in string mode, pure-read method
                        // receivers (accounted in the methods loop below).
                        const Type* memberType =
                            sema_.typeOf(use.member->nodeId);
                        const bool readMethod =
                            isStringParam &&
                            isStringReadMethodName(use.member->property);
                        if ((!readMethod &&
                             use.member->property != "length") ||
                            memberType == nullptr ||
                            (!readMethod &&
                             memberType->kind == TypeKind::Function)) {
                            return false;
                        }
                        allowedIds.insert(use.identifier);
                        continue;
                    }
                    bool getter = false;
                    if (methods != scan.methodUses.end()) {
                        for (const MethodUse& method : methods->second) {
                            if (method.member == use.member &&
                                method.call != nullptr && !method.call->optional &&
                                method.call->arguments.empty() &&
                                safeGetter(*model, use.member->property)) {
                                getter = true;
                                allowedCalls.insert(method.call->nodeId);
                                break;
                            }
                        }
                    }
                    const Type* memberType = sema_.typeOf(use.member->nodeId);
                    const bool fieldRead =
                        dataField(*model, use.member->property) != nullptr &&
                        memberType != nullptr &&
                        memberType->kind != TypeKind::Function;
                    if (!getter && !fieldRead) return false;
                    // A depth-1 member write on the parameter itself is not
                    // a direct read use: it is what selects the
                    // `const Handle&` spelling below. A depth-1 data-field
                    // read (non-getter, verified `fieldRead` above) fits
                    // that spelling too -- its receiver emits `->` -- so it
                    // forks into paramDirectDataReadSeen instead of
                    // disqualifying it. Every other member use (a getter,
                    // a deeper write chain's inner member read) still
                    // disqualifies that spelling.
                    if (binding == parameter.nodeId &&
                        writeTargets.chainMembers.count(use.member->nodeId) ==
                            0) {
                        if (!getter && fieldRead) {
                            paramDirectDataReadSeen = true;
                        } else {
                            paramDirectUseBeyondIdentity = true;
                        }
                    }
                    allowedIds.insert(use.identifier);
                }
            }
            if (methods != scan.methodUses.end()) {
                for (const MethodUse& method : methods->second) {
                    // No array method call (push/pop/indexOf/...) is
                    // modeled for a borrowed parameter: fail closed.
                    if (isArrayParam) return false;
                    if (isStringParam) {
                        // Whitelisted pure-read string methods only (see
                        // isStringReadMethodName): const operations whose
                        // receiver/argument reads the frame-accounted
                        // proof covers. Mutating (`append`) and unknown
                        // methods stay rejected, fail closed.
                        if (method.member == nullptr ||
                            method.call == nullptr || method.frame != 1 ||
                            method.call->optional ||
                            method.member->optional ||
                            !isStringReadMethodName(
                                method.member->property)) {
                            return false;
                        }
                        if (method.member->object &&
                            method.member->object->kind ==
                                NodeKind::Identifier) {
                            allowedIds.insert(
                                method.member->object->nodeId);
                        }
                        continue;
                    }
                    // A method call can retain `this` or return an alias, so
                    // only a verified getter stays on the borrowed path.
                    if (method.member == nullptr || method.call == nullptr ||
                        method.frame != 1 || method.call->optional ||
                        !method.call->arguments.empty() ||
                        !safeGetter(*model, method.member->property)) {
                        return false;
                    }
                    if (binding == parameter.nodeId) {
                        paramDirectUseBeyondIdentity = true;
                    }
                    allowedCalls.insert(method.call->nodeId);
                    if (method.member->object != nullptr &&
                        method.member->object->kind == NodeKind::Identifier) {
                        allowedIds.insert(method.member->object->nodeId);
                    }
                }
            }
            const auto calls = scan.callArgUses.find(key);
            if (calls != scan.callArgUses.end()) {
                for (const CallArgUse& call : calls->second) {
                    if (call.frame != 1 || call.call == nullptr) return false;
                    const auto* callee = directCallee(*call.call);
                    if (callee == nullptr ||
                        call.argument >= callee->params.size() ||
                        callee->params[call.argument] == nullptr) {
                        return false;
                    }
                    const bool selfPosition = callee->nodeId == function.nodeId &&
                                              call.argument == parameterIndex;
                    const std::uint32_t calleeParam =
                        callee->params[call.argument]->nodeId;
                    // An identity-borrowed position spells `const Handle&`,
                    // which an ordinary `T&`-spelled caller argument cannot
                    // bind to; such callers stay owning (handle spelled) --
                    // exactly the pre-batch behavior, and nothing admitted
                    // through an identity position ever compiled.
                    // A string argument is a value copy at a by-value
                    // callee and a same-proof borrow at a borrowed callee;
                    // either spelling is safe for a direct, non-async
                    // callee, so string mode admits any such position.
                    // Non-direct callees (values, links) stay rejected
                    // above via the callee check.
                    if (isStringParam && callee->isAsync) return false;
                    // A `ref` string parameter spells `std::string&`; the
                    // borrowed `const std::string&` cannot bind it. (Array
                    // and class modes never face this position: the driver
                    // excludes ref parameters from borrowing, so their
                    // borrowedPosition is already false at ref positions.
                    // The safety scan's allowAnyDirectCall_ admission is
                    // gated identically.)
                    if (isStringParam &&
                        callee->params[call.argument]->isRef) {
                        return false;
                    }
                    const bool borrowedPosition = isStringParam
                        ? true
                        : isArrayParam
                            ? arrayBorrowDecisions.contains(calleeParam)
                            : nonOwningParamDecls_.contains(calleeParam) &&
                                  !identityBorrowParamDecls_.contains(
                                      calleeParam);
                    if (!selfPosition && !borrowedPosition) {
                        return false;
                    }
                    // Class mode: reaching here means the position is
                    // spellable from an identity-spelled parameter --
                    // a self-recursive position passes the handle itself
                    // (`const Handle&` callee, no dereference wrap), and
                    // an ordinary borrowed `T&` position (borrowedPosition
                    // excludes identity callees by construction) takes
                    // `(*param)` (call_args.cpp). Neither disqualifies
                    // the identity spelling. Array/string modes keep
                    // setting the flag (unused by their gates, fail
                    // closed if that changes).
                    if (binding == parameter.nodeId &&
                        (isArrayParam || isStringParam)) {
                        paramDirectUseBeyondIdentity = true;
                    }
                    allowedIds.insert(call.identifier);
                }
            }
            const auto returns = scan.returnUses.find(key);
            if (returns != scan.returnUses.end()) {
                for (const ReturnUse& ret : returns->second) {
                    // A direct `return <tracked>` is accounted only when the
                    // function's resolved return type is the parameter's
                    // exact handle type; any other direct return of the
                    // tracked value rejects here (and would also fail the
                    // final read accounting below).
                    if (ret.frame != 1 || !identityReturnType) return false;
                    allowedIds.insert(ret.identifier);
                    identityReturnSeen = true;
                }
            }
        }
        // Nullable mode: account the null-guard reads (`p === null` on
        // the parameter or a tracked alias) so the final read accounting
        // below admits them. Equality against a nullish literal reads
        // only the handle's engagement; every other bare read shape
        // (truthiness, handle equality against another handle, ...)
        // stays unaccounted and rejects, fail closed.
        if (isNullableClassParam && function.body != nullptr) {
            NullCheckScan nullChecks(sema_, tracked);
            nullChecks.walk(*function.body);
            allowedIds.insert(nullChecks.identifiers.begin(),
                              nullChecks.identifiers.end());
        }
        // Identity-spelling candidate (class mode): a depth-1 write or an
        // identity return needs the `const Handle&` spelling, and depth-1
        // data-field reads on the parameter itself (paramDirectDataReadSeen)
        // now fit it too. Reads alone do not select it (they keep the
        // ordinary `T&` spelling, which also keeps borrowed-position
        // chains open); they only fail closed here when the handle has no
        // Ref<T>/LocalRef<T>/CycleRef<T> spelling at all (nullable mode
        // spells `const OptionalHandle<CycleRef<T>>&` instead, admitted
        // by the nullable gate below).
        const bool needsIdentitySpelling =
            identityReturnSeen || paramDirectWrites;
        if (!isArrayParam && !isStringParam &&
            (needsIdentitySpelling || paramDirectDataReadSeen)) {
            // The const-Handle& spelling (patterns.cpp/call_args.cpp) exists
            // only for Ref<T>/LocalRef<T>/CycleRef<T> class handles (and,
            // in nullable mode, the OptionalHandle<CycleRef<T>> form),
            // and only when the
            // parameter itself has no direct use beyond identity (a
            // getter/method call): the read emitters address an identity
            // receiver with `->` and an ordinary borrowed receiver with `.`
            // (class_expr.cpp), while the write emitters address a handle
            // with `->` unconditionally. An identity return needs the handle
            // spelling to copy-construct its result; a depth-1 field write
            // on the parameter needs it because `(p)->field` is the only
            // write form; a depth-1 data-field read beside either is
            // admitted under it. A parameter needing the identity spelling
            // but with a getter/method use, or with a deeper/index write
            // chain rooted at itself (whose inner member reads the handle
            // spelling cannot emit), fits neither spelling and stays owning
            // (fail closed).
            const auto ci = detail::classify(paramType);
            const bool refSpelling =
                ci.representable &&
                ((ci.shape == detail::Shape::ClassRef &&
                  (ci.cpp.rfind("::cp3::runtime::Ref<", 0) == 0 ||
                   ci.cpp.rfind("::cp3::runtime::LocalRef<", 0) == 0 ||
                   ci.cpp.rfind("::cp3::runtime::CycleRef<", 0) == 0)) ||
                 (isNullableClassParam &&
                  ci.shape == detail::Shape::Optional &&
                  ci.cpp.rfind("::cp3::runtime::OptionalHandle<"
                               "::cp3::runtime::CycleRef<",
                               0) == 0));
            if (!refSpelling ||
                (needsIdentitySpelling &&
                 (paramDirectUseBeyondIdentity ||
                  writeTargets.paramBadDepth))) {
                return false;
            }
        }
        // Any other write rooted at the parameter itself (a deeper member
        // chain, an index chain through a member) is not spellable under
        // either borrowed receiver today: stay owning.
        if (!isArrayParam && !isStringParam && writeTargets.paramBadDepth) {
            return false;
        }
        // Nullable mode always selects the identity optional spelling
        // (`const OptionalHandle<CycleRef<T>>&`): there is no `T&` form
        // for a possibly-null pointee. That spelling emits narrowed
        // reads as `(*(p))->field` exactly like an owning optional
        // (class_expr.cpp), but it cannot spell a field write through
        // the optional (the write emitters never unwrap one) nor a
        // getter/method call on the parameter itself (the identity
        // receiver form the read emitters choose is the handle form,
        // and the proof's beyond-identity accounting already rejects
        // those uses under it). Writes through tracked aliases reject
        // here too, for the same emitter reason.
        if (!isArrayParam && !isStringParam && isNullableClassParam &&
            (paramDirectUseBeyondIdentity || trackedMemberWriteSeen)) {
            return false;
        }
        // Cycle handles only: a depth != 1 write rooted at a tracked
        // alias could sever the field storage a by-reference argument
        // was read from (`holder.next` passed as `const CycleRef&`),
        // silently re-targeting the borrow mid-call. The by-value copy
        // cannot observe that; reject alias-rooted deep writes for
        // cycle-collector classes (Ref/LocalRef keep today's proof).
        if (!isArrayParam && !isStringParam && model != nullptr &&
            model->cycleCollector && writeTargets.trackedBadDepth) {
            return false;
        }
        // Same self-field severance guard as the member-write loop above,
        // for depth-1 tracked writes that never enter
        // EscapeScan::memberWrites: pattern leaves and for-of/in lefts
        // (recorded by WriteTargetScan) classified depth-1 by Fix 1.
        // The member-write loop already rejects these shapes for plain
        // assignments; this closes the pattern/for-of residual.
        if (!isArrayParam && !isStringParam && model != nullptr &&
            model->cycleCollector) {
            for (const MemberExpr* write :
                 writeTargets.depthOneTrackedWrites) {
                const detail::ClassMemberModel* field =
                    write != nullptr ? dataField(*model, write->property)
                                     : nullptr;
                if (field == nullptr) return false;
                const Type strippedFieldType =
                    detail::stripNullish(field->type);
                if (strippedFieldType == strippedParamType ||
                    (strippedFieldType.kind == TypeKind::Class &&
                     strippedParamType.kind == TypeKind::Class &&
                     strippedFieldType.name == strippedParamType.name)) {
                    return false;
                }
            }
        }
        // Cycle handles under the ordinary `T&` spelling only: a local
        // alias `const q = p` would initialize a handle-typed local
        // (CycleRef<T> / OptionalHandle<CycleRef<T>>) from the pointee
        // reference `p`, a conversion no emitter performs. Identity
        // spelling aliases copy the handle itself and stay admitted;
        // nullable parameters are always identity (above). Fail closed
        // for cycle classes; Ref/LocalRef keep today's proof unchanged.
        if (!isArrayParam && !isStringParam && !isNullableClassParam &&
            model != nullptr && model->cycleCollector &&
            !needsIdentitySpelling && !aliasOf.empty()) {
            return false;
        }
        if (!isStringParam && allowedIds.empty()) return false;
        for (const std::uint32_t binding : tracked) {
            const auto reads = scan.uses.find(std::to_string(binding));
            if (reads == scan.uses.end()) {
                if (binding == parameter.nodeId) return false;
                continue;
            }
            for (const auto& read : reads->second) {
                // String mode: every frame-1 read is accounted. A string is
                // a value type -- each read either copies it or binds the
                // borrow for the duration of one expression/call, and the
                // safety scan below still bans writes to non-locals,
                // captures, and rebinding, which are the only flows that
                // could retain a reference. Stores of the string value
                // itself are copies and stay permitted.
                if (read.second != 1 ||
                    (!isStringParam && allowedIds.count(read.first) == 0)) {
                    return false;
                }
            }
        }
        if (function.body == nullptr) return false;
        const auto locals = localBindingsByFunction.find(function.nodeId);
        FunctionBodySafetyScan safety(
            sema_, function.nodeId,
            locals == localBindingsByFunction.end() ? noBindings : locals->second,
            tracked, allowedIds, allowedCalls, safeGetterCalls,
            transparentFunctions, scan.directCalleeUses, functionsById,
            pureMathCalls, isArrayParam,
            /*allowTrackedMemberWrites=*/!isArrayParam && !isStringParam,
            /*allowAnyDirectCall=*/isStringParam,
            /*allowTrackedElementWrites=*/isArrayParam);
        safety.walk(*function.body);
        if (safety.safe && !isArrayParam && !isStringParam &&
            (needsIdentitySpelling || isNullableClassParam)) {
            // `const Handle&` spelling: identity returns copy-construct
            // from it, and depth-1 writes and data-field reads on the
            // parameter address it with `->` like any owning handle (see
            // the gate above). Nullable CycleRef parameters always take
            // this spelling in their `const OptionalHandle<CycleRef<T>>&`
            // form. The driver then also records the parameter
            // in nonOwningParamDecls_ (unchanged).
            identityBorrowParamDecls_.insert(parameter.nodeId);
        }
        return safety.safe;
    };
    for (bool changed = true; changed;) {
        changed = false;
        for (const StmtPtr& statement : program.body) {
            if (!statement || statement->kind != NodeKind::FunctionDeclaration) continue;
            const auto& function = static_cast<const FunctionDeclaration&>(*statement);
            if (!function.body || function.isAsync || function.isExported ||
                namedExports.contains(function.name)) continue;
            const auto functionUses =
                scan.uses.find(std::to_string(function.nodeId));
            if (functionUses == scan.uses.end() ||
                !std::all_of(functionUses->second.begin(), functionUses->second.end(),
                             [&](const auto& use) {
                                 return scan.directCalleeUses.contains(use.first);
                             })) {
                continue;
            }
            for (std::size_t i = 0; i < function.params.size(); ++i) {
                const ParameterPtr& parameterPtr = function.params[i];
                if (!parameterPtr) continue;
                const Parameter& parameter = *parameterPtr;
                if (nonOwningParamDecls_.contains(parameter.nodeId) ||
                    arrayBorrowDecisions.contains(parameter.nodeId) ||
                    !parameter.name ||
                    parameter.name->kind != NodeKind::Identifier ||
                    parameter.optional || parameter.defaultValue || parameter.isRef ||
                    parameter.isRest ||
                    scan.writtenBindings.count(parameter.nodeId) != 0) {
                    continue;
                }
                const auto reads =
                    scan.uses.find(std::to_string(parameter.nodeId));
                if (reads == scan.uses.end() || reads->second.empty()) continue;
                if (paramBorrows(function, parameter, i)) {
                    const auto symbol = sema_.symbols.find(parameter.nodeId);
                    const bool arrayParam =
                        symbol != sema_.symbols.end() &&
                        symbol->second.type.kind == TypeKind::Array;
                    if (arrayParam) {
                        // Enter both sets: arrayBorrowDecisions drives the
                        // fixpoint's borrowed-position check, and
                        // nonOwningParamDecls_ drives the `const Array<E>&`
                        // spellings (patterns.cpp/call_args.cpp). The
                        // stack-source demotion post-pass below may still
                        // remove the nonOwning entry.
                        if (arrayBorrowDecisions.insert(parameter.nodeId).second) {
                            changed = true;
                        }
                        nonOwningParamDecls_.insert(parameter.nodeId);
                    } else {
                        nonOwningParamDecls_.insert(parameter.nodeId);
                        changed = true;
                    }
                }
            }
        }
    }

    // A local alias of a stack candidate can also be represented as a raw
    // pointer, but only when every alias use is a scalar field read/write, a
    // verified getter, or a call to a parameter already lowered by reference.
    std::unordered_set<std::uint32_t> safeAliases;
    for (const AliasCandidate& alias : scan.aliases) {
        if (!alias.declaration ||
            isExported(*alias.declaration, alias.frame) ||
            scan.writtenBindings.count(alias.binding) != 0) continue;
        const Type* aliasType = sema_.typeOf(alias.declaration->nodeId);
        const Type* sourceType = sema_.typeOf(alias.sourceUse);
        if (!aliasType || !sourceType || aliasType->kind != TypeKind::Class ||
            sourceType->kind != TypeKind::Class ||
            detail::classify(*aliasType).shape != detail::Shape::ClassRef ||
            detail::classify(*sourceType).shape != detail::Shape::ClassRef ||
            detail::classify(*aliasType).cpp != detail::classify(*sourceType).cpp) {
            continue;
        }
        const detail::ClassModel* model =
            detail::ModelRegistry::get().classByName(aliasType->name);
        if (!model) continue;
        const std::string key = std::to_string(alias.binding);
        const auto reads = scan.uses.find(key);
        if (reads == scan.uses.end() || reads->second.empty()) continue;
        std::unordered_set<std::uint32_t> allowed;
        bool safe = true;
        const auto members = scan.memberUses.find(key);
        const auto methods = scan.methodUses.find(key);
        if (members != scan.memberUses.end()) {
            for (const ObjectUse& use : members->second) {
                if (!use.member || use.frame != alias.frame || use.member->optional) {
                    safe = false;
                    break;
                }
                const Type* memberType = sema_.typeOf(use.member->nodeId);
                const bool fieldRead =
                    dataField(*model, use.member->property) != nullptr &&
                    memberType && scalarFieldType(*memberType);
                bool getter = false;
                if (methods != scan.methodUses.end()) {
                    for (const MethodUse& method : methods->second) {
                        if (method.member == use.member && method.call &&
                            method.frame == alias.frame &&
                            safeGetter(*model, use.member->property)) {
                            const Type* result = sema_.typeOf(method.call->nodeId);
                            getter = result && scalarFieldType(*result);
                            break;
                        }
                    }
                }
                if (!fieldRead && !getter) {
                    safe = false;
                    break;
                }
                allowed.insert(use.identifier);
            }
        }
        const auto writes = scan.memberWrites.find(key);
        if (safe && writes != scan.memberWrites.end()) {
            for (const MemberWrite& write : writes->second) {
                const Type* type = write.member
                    ? sema_.typeOf(write.member->nodeId) : nullptr;
                if (!write.member || write.frame != alias.frame ||
                    write.member->optional || !type ||
                    !scalarFieldType(*type) ||
                    !dataField(*model, write.member->property)) {
                    safe = false;
                    break;
                }
            }
        }
        const auto calls = scan.callArgUses.find(key);
        if (safe && calls != scan.callArgUses.end()) {
            for (const CallArgUse& call : calls->second) {
                if (call.frame != alias.frame || !nonOwningArgument(call)) {
                    safe = false;
                    break;
                }
                allowed.insert(call.identifier);
            }
        }
        if (safe && methods != scan.methodUses.end()) {
            for (const MethodUse& method : methods->second) {
                if (!method.member || !method.call || method.frame != alias.frame ||
                    !safeGetter(*model, method.member->property)) {
                    safe = false;
                    break;
                }
            }
        }
        if (safe) {
            for (const auto& read : reads->second) {
                if (read.second != alias.frame || !allowed.count(read.first)) {
                    safe = false;
                    break;
                }
            }
        }
        if (safe) safeAliases.insert(alias.binding);
    }

    std::unordered_set<std::string> valueArrayElementClasses;
    // The NewExpr node ids (and their callee identifier ids) proven as the
    // sole construction sites of each value-array element class: the push
    // loop below verifies every push argument of an admitted array is
    // exactly such a construction. The plainValueOnly exclusivity scan
    // exempts precisely these sites (and no other `new C`).
    std::unordered_map<std::string, std::unordered_set<std::uint32_t>>
        valueArrayPushNews;
    std::unordered_map<std::string, std::unordered_set<std::uint32_t>>
        valueArrayPushCallees;
    for (const auto& entry : scan.candidates) {
        const std::string& name = entry.first;
        const AllocationCandidate& candidate = entry.second;
        const auto uses = scan.uses.find(name);
        if (candidate.declaration == nullptr ||
            isExported(*candidate.declaration, candidate.frame) ||
            scan.writtenBindings.count(candidate.declaration->nodeId) != 0) continue;
        if (uses == scan.uses.end() || uses->second.empty()) continue;

        if (candidate.array) {
            // Mutating an array may reallocate its backing storage or change
            // the observed contents. Keep the current owning representation.
            if (scan.memberWrites.count(name) != 0) continue;
            const Type* arrayType = sema_.typeOf(candidate.declaration->nodeId);
            if (arrayType == nullptr || arrayType->kind != TypeKind::Array ||
                arrayType->parts.empty()) {
                continue;
            }
            const auto memberUses = scan.memberUses.find(name);
            const auto indexUses = scan.indexUses.find(name);
            const auto methodUses = scan.methodUses.find(name);
            std::unordered_set<std::uint32_t> allowed;
            bool safe = true;
            if (memberUses != scan.memberUses.end()) {
                for (const ObjectUse& use : memberUses->second) {
                    if (use.member == nullptr || use.frame != candidate.frame ||
                        use.member->optional) {
                        safe = false;
                        break;
                    }
                    const bool isLength = use.member->property == "length";
                    bool isMutation = false;
                    if (methodUses != scan.methodUses.end()) {
                        for (const MethodUse& method : methodUses->second) {
                            if (method.member == use.member &&
                                method.frame == candidate.frame &&
                                (method.member->property == "push" ||
                                 method.member->property == "pop")) {
                                isMutation = true;
                                break;
                            }
                        }
                    }
                    if (!isLength && !isMutation) {
                        safe = false;
                        break;
                    }
                    allowed.insert(use.identifier);
                }
            }
            if (indexUses != scan.indexUses.end()) {
                for (const IndexUse& use : indexUses->second) {
                    if (use.frame != candidate.frame) {
                        safe = false;
                        break;
                    }
                    allowed.insert(use.identifier);
                }
            }
            for (const auto& use : uses->second) {
                if (use.second != candidate.frame ||
                    allowed.count(use.first) == 0) {
                    safe = false;
                    break;
                }
            }
            if (safe) {
                stackAllocDecls_.insert(candidate.declaration->nodeId);

                // A local array of class handles can store class values when
                // every element is freshly constructed by push(), indexed
                // only for scalar-field reads, and the array itself is proven
                // not to escape by the complete use check above. This removes
                // both the per-element shared_ptr control block and its
                // reference-count traffic while retaining value semantics for
                // every observable operation. Statement-top plain field
                // writes (`arr[i].field = v`, scalar fields only) are also
                // admitted: the statement emitter rewrites them to a
                // copy-modify-writeback through the contained element, which
                // is exactly where the handle form stores. Element writes
                // (`arr[i] = v`), compound/update writes, and nested writes
                // keep rejecting here (fail closed to the handle form).
                const Type& elementType = arrayType->parts.front();
                // The class/interface value lanes below were proven for the
                // empty-literal-plus-push shape only (their declarator
                // spelling is the empty makeArray plus value pushes); a
                // non-empty literal keeps the ordinary spelling in those
                // lanes. The fixed-size scalar lane after them owns the
                // non-empty form.
                const bool literalEmpty =
                    candidate.declaration->init != nullptr &&
                    candidate.declaration->init->kind ==
                        NodeKind::ArrayLiteral &&
                    static_cast<const ArrayLiteral&>(
                        *candidate.declaration->init)
                        .elements.empty();
                if (literalEmpty) {
                if (const auto* model = detail::objectModelOf(elementType)) {
                    std::string cpp =
                        proveInterfaceValueArray(scan, sema_, *model, name, candidate.frame);
                    if (!cpp.empty()) {
                        interfaceValueArrayTypes_.emplace(candidate.declaration->nodeId,
                                                          std::move(cpp));
                        stackValueArrayDecls_.insert(candidate.declaration->nodeId);
                    }
                }
                }
                if (literalEmpty &&
                    elementType.kind == TypeKind::Class &&
                    scan.indexedElementWrites.count(name) == 0) {
                    const detail::ClassModel* elementModel =
                        detail::ModelRegistry::get().classByName(elementType.name);
                    const auto indexedMembers = scan.indexedMemberUses.find(name);
                    const auto methods = scan.methodUses.find(name);
                    bool valueSafe = elementModel != nullptr &&
                                     !elementModel->cycleCollector &&
                                     stackSafeConstructor(*elementModel) &&
                                     indexUses != scan.indexUses.end() &&
                                     methods != scan.methodUses.end() &&
                                     !methods->second.empty();
                    std::unordered_set<std::uint32_t> memberIndices;
                    std::vector<std::uint32_t> indexBindings;
                    bool hasElementCall = false;
                    const auto indexedWrites =
                        scan.indexedFieldWrites.find(name);
                    const bool hasIndexedFieldWrites =
                        indexedWrites != scan.indexedFieldWrites.end() &&
                        !indexedWrites->second.empty();
                    if (valueSafe && indexedMembers != scan.indexedMemberUses.end()) {
                        for (const IndexedMemberUse& use : indexedMembers->second) {
                            if (use.member == nullptr ||
                                use.frame != candidate.frame ||
                                use.member->optional) {
                                valueSafe = false;
                                break;
                            }
                            const auto called = scan.indexedCalls.find(use.member->nodeId);
                            const CallExpr* call =
                                called == scan.indexedCalls.end() ? nullptr : called->second;
                            if (call) {
                                if (call->optional || !call->arguments.empty() ||
                                    !safeGetter(*elementModel, use.member->property,
                                                /*allowComputation=*/true)) {
                                    valueSafe = false;
                                    break;
                                }
                                hasElementCall = true;
                            } else if (!dataField(*elementModel, use.member->property)) {
                                valueSafe = false;
                                break;
                            }
                            const Type* memberType =
                                sema_.typeOf(call ? call->nodeId : use.member->nodeId);
                            if (memberType == nullptr ||
                                !scalarFieldType(*memberType)) {
                                valueSafe = false;
                                break;
                            }
                            memberIndices.insert(use.index);
                        }
                    }
                    // The write extension proper. Every indexed field write
                    // on this array must be a plain `=` assignment that is
                    // the direct expression of an expression statement, in
                    // the candidate frame, through a non-optional index to
                    // a non-static scalar data field -- the one shape the
                    // statement emitter (emit/decl/stmt.cpp) rewrites to a
                    // copy-modify-writeback. The element must also copy
                    // soundly as a whole (the writeback copy-assigns the
                    // contained struct), so every field must satisfy the
                    // same containment rule the snapshot path uses below.
                    // Anything else (compound/update/nested writes, weak or
                    // static or accessor targets, non-scalar fields) keeps
                    // the owning-handle representation.
                    if (valueSafe && hasIndexedFieldWrites) {
                        const bool copySound = std::all_of(
                            elementModel->members.begin(),
                            elementModel->members.end(),
                            [](const detail::ClassMemberModel& member) {
                                return !member.field || member.isStatic ||
                                       (!member.isWeak &&
                                        containmentFieldType(member.type));
                            });
                        for (const IndexedFieldWrite& write :
                             indexedWrites->second) {
                            const IndexExpr* index =
                                write.member && write.member->object &&
                                        write.member->object->kind ==
                                            NodeKind::IndexExpr
                                    ? &static_cast<const IndexExpr&>(
                                          *write.member->object)
                                    : nullptr;
                            const Type* writeType =
                                write.member ? sema_.typeOf(write.member->nodeId)
                                             : nullptr;
                            const detail::ClassMemberModel* field =
                                write.member
                                    ? dataField(*elementModel,
                                                write.member->property)
                                    : nullptr;
                            if (!copySound || write.member == nullptr ||
                                write.assignment == nullptr ||
                                write.update != nullptr ||
                                !write.statementTop ||
                                write.frame != candidate.frame ||
                                write.assignment->op != AssignOp::Assign ||
                                write.assignment->value == nullptr ||
                                write.member->optional || index == nullptr ||
                                index->optional || field == nullptr ||
                                field->isStatic || field->isWeak ||
                                writeType == nullptr ||
                                !scalarFieldType(*writeType)) {
                                valueSafe = false;
                                break;
                            }
                        }
                    }
                    if (valueSafe) {
                        for (const IndexUse& use : indexUses->second) {
                            if (memberIndices.contains(use.expression)) continue;
                            const auto indexBinding = scan.indexBindings.find(use.expression);
                            if (indexBinding == scan.indexBindings.end()) {
                                valueSafe = false;
                                break;
                            }
                            const auto& binding = *indexBinding->second;
                            const Type* type = sema_.typeOf(binding.nodeId);
                            if (use.frame != candidate.frame || !type || *type != elementType ||
                                globalBindings.contains(binding.nodeId) ||
                                isExported(binding, use.frame) ||
                                !indexBindingReadsFields(scan, sema_, binding, *elementModel, use.frame) ||
                                !std::all_of(elementModel->members.begin(), elementModel->members.end(),
                                             [](const detail::ClassMemberModel& member) {
                                    // The index binding snapshots the element
                                    // and reads only scalar fields
                                    // (indexBindingReadsFields), so element
                                    // identity stays unobservable; unread
                                    // fields only need to copy soundly into
                                    // the snapshot (containmentFieldType).
                                    return !member.field || member.isStatic ||
                                           (!member.isWeak &&
                                            containmentFieldType(member.type));
                                })) {
                                valueSafe = false;
                                break;
                            }
                            indexBindings.push_back(binding.nodeId);
                        }
                    }
                    // An index binding snapshots the element by copy
                    // (`const auto b = arr[i]`), so a direct field write
                    // anywhere in the frame could stale its later reads --
                    // the scan records no program order, and dynamic
                    // indices alias unknown slots. Direct writes and index
                    // bindings therefore never coexist on one array here;
                    // either shape alone keeps its existing semantics.
                    if (valueSafe && hasIndexedFieldWrites &&
                        !indexBindings.empty()) {
                        valueSafe = false;
                    }
                    if (valueSafe) {
                        for (const MethodUse& method : methods->second) {
                            if (method.member == nullptr || method.call == nullptr ||
                                method.frame != candidate.frame ||
                                method.member->property != "push" ||
                                method.call->arguments.size() != 1 ||
                                !method.call->arguments.front() ||
                                method.call->arguments.front()->kind !=
                                    NodeKind::NewExpr) {
                                valueSafe = false;
                                break;
                            }
                            const auto& construction = static_cast<const NewExpr&>(
                                *method.call->arguments.front());
                            if (!construction.callee ||
                                construction.callee->kind != NodeKind::Identifier ||
                                static_cast<const Identifier&>(*construction.callee)
                                        .name != elementType.name ||
                                std::any_of(construction.arguments.begin(), construction.arguments.end(),
                                            [](const ExprPtr& arg) {
                                                return arg && arg->kind == NodeKind::SpreadElement;
                                            })) {
                                valueSafe = false;
                                break;
                            }
                        }
                    }
                    if (valueSafe) {
                        stackValueArrayDecls_.insert(candidate.declaration->nodeId);
                        valueArrayIndexBindings_.insert(indexBindings.begin(), indexBindings.end());
                        valueArrayElementClasses.insert(elementType.name);
                        for (const MethodUse& method : methods->second) {
                            if (!method.call || method.call->arguments.empty() ||
                                !method.call->arguments.front() ||
                                method.call->arguments.front()->kind !=
                                    NodeKind::NewExpr) {
                                continue;
                            }
                            const auto& construction =
                                static_cast<const NewExpr&>(
                                    *method.call->arguments.front());
                            valueArrayPushNews[elementType.name].insert(
                                construction.nodeId);
                            if (construction.callee &&
                                construction.callee->kind ==
                                    NodeKind::Identifier) {
                                valueArrayPushCallees[elementType.name].insert(
                                    construction.callee->nodeId);
                            }
                        }
                        // A class with one trivial data field needs no class
                        // header in the array. Keep constructor evaluation at
                        // push time and retain just that field in the buffer.
                        const detail::ClassMemberModel* field = nullptr;
                        for (const auto& member : elementModel->members) {
                            if (!member.field || member.isStatic) continue;
                            if (field) {
                                field = nullptr;
                                break;
                            }
                            field = &member;
                        }
                        // The scalar-field array stores only the field, not
                        // the contained struct the writeback copies, so a
                        // proven field write keeps the full struct element.
                        if (!hasElementCall && !hasIndexedFieldWrites &&
                            indexBindings.empty() && field &&
                            trivialScalarField(field->type) &&
                            indexedMembers != scan.indexedMemberUses.end() &&
                            std::all_of(indexedMembers->second.begin(), indexedMembers->second.end(),
                                        [&](const IndexedMemberUse& read) {
                                            return read.member->property == field->name;
                                        })) {
                            scalarArrayFields_.emplace(candidate.declaration->nodeId,
                                                       ScalarArrayField{field->name, field->type});
                        }
                    }
                }
                // Fixed-size scalar literal lane: a non-empty ArrayLiteral
                // of 1..16 plain scalar elements (number/native/string/
                // enum), never written as a binding, never a module-scope
                // declarator, and observed in its declaring frame only
                // through non-optional index reads, `.length` reads, and
                // statement-top plain element writes. The complete use
                // check above (`safe`) already confines every read to
                // member/index receivers in this frame, so a return, call
                // argument, store, capture, alias, spread or bare use of
                // the binding rejects here. The statement/declarator
                // emitters (emit/decl/stmt.cpp) spell an admitted binding
                // as a stack `std::vector<E>` plus a raw pointer alias --
                // the exact receiver shape the runtime's proven-local
                // `arrayAt(const std::vector<E>*)` forms and the existing
                // stack-value index-read dispatch accept -- and rewrite
                // statement-top element writes to a checked write with
                // identical bounds/panic semantics. Push/pop and every
                // other method keep rejecting: the fixed size is the
                // proof's invariant, not a vector capacity hint.
                if (!literalEmpty && !scan.sawPatternWrite) {
                    const ArrayLiteral& literal =
                        static_cast<const ArrayLiteral&>(
                            *candidate.declaration->init);
                    Type elemType = elementType;
                    if (elemType.isLiteral()) {
                        elemType = elemType.literalBaseType();
                    }
                    const detail::CppInfo elemInfo = detail::classify(elemType);
                    bool scalarSafe =
                        elemInfo.representable &&
                        ((elemType.kind == TypeKind::F64 &&
                          elemInfo.shape == detail::Shape::Number) ||
                         (elemType.kind == TypeKind::Native &&
                          elemInfo.shape == detail::Shape::Native) ||
                         (elemType.kind == TypeKind::String &&
                          elemInfo.shape == detail::Shape::String) ||
                         (elemType.kind == TypeKind::Enum &&
                          elemInfo.shape == detail::Shape::Enum)) &&
                        literal.elements.size() <= 16 &&
                        moduleBindingIds.count(
                            candidate.declaration->nodeId) == 0 &&
                        narrowU8ArrayDecls_.count(
                            candidate.declaration->nodeId) == 0 &&
                        scan.opaqueIndexedWrites.count(name) == 0;
                    if (scalarSafe) {
                        for (const auto& element : literal.elements) {
                            if (!element ||
                                element->kind == NodeKind::SpreadElement) {
                                scalarSafe = false;
                                break;
                            }
                        }
                    }
                    if (scalarSafe) {
                        const auto methods = scan.methodUses.find(name);
                        if (methods != scan.methodUses.end() &&
                            !methods->second.empty()) {
                            scalarSafe = false;
                        }
                        const auto indexedMembers =
                            scan.indexedMemberUses.find(name);
                        if (indexedMembers != scan.indexedMemberUses.end() &&
                            !indexedMembers->second.empty()) {
                            scalarSafe = false;
                        }
                        const auto indexedFields =
                            scan.indexedFieldWrites.find(name);
                        if (indexedFields != scan.indexedFieldWrites.end() &&
                            !indexedFields->second.empty()) {
                            scalarSafe = false;
                        }
                    }
                    if (scalarSafe &&
                        memberUses != scan.memberUses.end()) {
                        for (const ObjectUse& use : memberUses->second) {
                            if (use.member == nullptr ||
                                use.member->optional ||
                                use.member->property != "length") {
                                scalarSafe = false;
                                break;
                            }
                        }
                    }
                    if (scalarSafe &&
                        indexUses != scan.indexUses.end()) {
                        for (const IndexUse& use : indexUses->second) {
                            if (use.optional) {
                                scalarSafe = false;
                                break;
                            }
                        }
                    }
                    if (scalarSafe) {
                        const auto writes =
                            scan.indexedElementWriteList.find(name);
                        if (writes != scan.indexedElementWriteList.end()) {
                            for (const IndexedElementWrite& write :
                                 writes->second) {
                                if (!write.statementTop ||
                                    write.update != nullptr ||
                                    write.assignment == nullptr ||
                                    write.assignment->op !=
                                        AssignOp::Assign ||
                                    write.assignment->value == nullptr ||
                                    write.frame != candidate.frame ||
                                    write.index == nullptr ||
                                    write.index->optional ||
                                    write.index->index == nullptr) {
                                    scalarSafe = false;
                                    break;
                                }
                                const Type* indexType = sema_.typeOf(
                                    write.index->index->nodeId);
                                if (indexType == nullptr) {
                                    scalarSafe = false;
                                    break;
                                }
                                Type idxType = *indexType;
                                if (idxType.isLiteral()) {
                                    idxType = idxType.literalBaseType();
                                }
                                // The statement rewrite computes the
                                // negative-index magnitude in std::size_t,
                                // so a 128-bit index (whose magnitude can
                                // exceed it) keeps the handle form.
                                if ((idxType.kind != TypeKind::F64 &&
                                     idxType.kind != TypeKind::Native &&
                                     idxType.kind != TypeKind::Boolean &&
                                     idxType.kind != TypeKind::Enum) ||
                                    (idxType.kind == TypeKind::Native &&
                                     (idxType.name == "i128" ||
                                      idxType.name == "u128"))) {
                                    scalarSafe = false;
                                    break;
                                }
                            }
                        }
                    }
                    if (scalarSafe) {
                        stackValueArrayDecls_.insert(
                            candidate.declaration->nodeId);
                    }
                }
            }
            continue;
        }
        if (candidate.construction == nullptr) continue;
        const NewExpr& construction = *candidate.construction;
        if (!construction.callee || construction.callee->kind != NodeKind::Identifier) {
            continue;
        }
        if (std::any_of(construction.arguments.begin(), construction.arguments.end(),
                        [](const ExprPtr& arg) { return arg && arg->kind == NodeKind::SpreadElement; })) {
            continue;
        }
        const std::string className =
            static_cast<const Identifier&>(*construction.callee).name;
        const detail::ClassModel* model =
            detail::ModelRegistry::get().classByName(className);
        const bool ctorSafe = model != nullptr && stackSafeConstructor(*model);
        if (model == nullptr || !ctorSafe) {
            continue;
        }

        // Writes to scalar fields are safe for a non-escaping local object.
        // Writes of references, cross-frame writes, or unknown properties can
        // create aliases and therefore keep the conservative heap lowering.
        const auto writes = scan.memberWrites.find(name);
        if (writes != scan.memberWrites.end()) {
            bool writesSafe = true;
            for (const MemberWrite& write : writes->second) {
                const Type* memberType = write.member == nullptr
                                              ? nullptr
                                              : sema_.typeOf(write.member->nodeId);
                if (!write.member || write.frame != candidate.frame ||
                    write.member->optional || memberType == nullptr ||
                    !scalarFieldType(*memberType) ||
                    dataField(*model, write.member->property) == nullptr) {
                    writesSafe = false;
                    break;
                }
            }
            if (!writesSafe) continue;
        }

        const auto memberUses = scan.memberUses.find(name);
        const auto methodUses = scan.methodUses.find(name);
        std::unordered_set<std::uint32_t> allowed;
        std::unordered_set<std::uint32_t> aliasSourceUses;
        for (const AliasCandidate& alias : scan.aliases) {
            if (alias.sourceBinding == candidate.declaration->nodeId &&
                alias.frame == candidate.frame &&
                safeAliases.count(alias.binding) != 0) {
                aliasSourceUses.insert(alias.sourceUse);
            }
        }
        bool safe = true;
        if (memberUses != scan.memberUses.end()) for (const ObjectUse& use : memberUses->second) {
            if (use.member == nullptr || use.frame != candidate.frame ||
                use.member->optional || use.member->property.empty()) {
                safe = false;
                break;
            }
            const Type* memberType = sema_.typeOf(use.member->nodeId);
            const detail::ClassMemberModel* field =
                dataField(*model, use.member->property);
            bool fieldRead = field != nullptr && memberType != nullptr &&
                             scalarFieldType(*memberType);
            bool getterCall = false;
            if (methodUses != scan.methodUses.end()) {
                for (const MethodUse& method : methodUses->second) {
                    if (method.member == use.member &&
                        method.frame == candidate.frame && method.call != nullptr &&
                        safeGetter(*model, use.member->property) &&
                        sema_.typeOf(method.call->nodeId) != nullptr &&
                        scalarFieldType(*sema_.typeOf(method.call->nodeId))) {
                        getterCall = true;
                        break;
                    }
                }
            }
            if (!fieldRead && !getterCall) { safe = false; break; }
            allowed.insert(use.identifier);
        }
        if (!safe) continue;
        if (allowed.empty() && scan.callArgUses.count(name) == 0 &&
            aliasSourceUses.empty()) continue;
        for (const auto& use : uses->second) {
            bool safeCall = false;
            const auto callArgs = scan.callArgUses.find(name);
            if (callArgs != scan.callArgUses.end()) {
                for (const CallArgUse& call : callArgs->second) {
                    if (call.identifier == use.first && call.frame == candidate.frame &&
                        nonOwningArgument(call)) { safeCall = true; break; }
                }
            }
            if (use.second != candidate.frame ||
                (allowed.count(use.first) == 0 && !safeCall &&
                 aliasSourceUses.count(use.first) == 0)) {
                safe = false;
                break;
            }
        }
        if (safe) {
            stackAllocDecls_.insert(candidate.declaration->nodeId);
        }
    }

    std::unordered_set<std::uint32_t> pointerBindings;
    for (const auto& entry : scan.candidates) {
        const AllocationCandidate& candidate = entry.second;
        if (candidate.declaration &&
            stackAllocDecls_.count(candidate.declaration->nodeId) != 0) {
            pointerBindings.insert(candidate.declaration->nodeId);
        }
    }
    bool changed = true;
    while (changed) {
        changed = false;
        for (const AliasCandidate& alias : scan.aliases) {
            if (!alias.declaration || safeAliases.count(alias.binding) == 0 ||
                pointerBindings.count(alias.sourceBinding) == 0 ||
                isExported(*alias.declaration, alias.frame)) continue;
            if (pointerBindings.insert(alias.binding).second) changed = true;
            stackAliasDecls_.insert(alias.declaration->nodeId);
            stackAllocDecls_.insert(alias.declaration->nodeId);
        }
    }
    // Stack-source demotion for borrowed array parameters. A borrowed
    // parameter spells `const Array<E>&`, which binds any Array<E> handle
    // source (lvalue or temporary) directly. The incompatible sources are
    // stack value arrays and as/!-wrapped arguments (unknown spelling):
    // a stack value array's locals spell
    // `Array<value-struct>` / `Array<scalar-field>` /
    // `Array<variant<...>>` (stackValueArrayDecls_, scalarArrayFields_,
    // interfaceValueArrayTypes_ -- the latter two insert into the first),
    // which cannot bind `const Array<handle-E>&`. (A plain stack
    // `Array<E>` candidate spells the owned handle form and binds fine;
    // in practice a call-argument use already disqualifies value-array
    // candidacy, so this is a fail-closed belt on top of that structural
    // exclusion.) Demoting to the by-value/Array-spelling parameter is
    // safe for every dependent proof: other parameters that borrowed
    // through this position pass an `Array<E>` lvalue either way, and
    // this parameter's body proof (no retention) is unchanged.
    {
        std::unordered_set<std::uint32_t> demote;
        // Inspect call sites directly rather than scan.callArgUses: an
        // as/!-wrapped argument never enters callArgUses (only bare
        // Identifier arguments are recorded), and its spelling cannot be
        // trusted -- the cast may retype the value -- so wrapped sources
        // demote fail-closed instead of being unwrapped.
        CallSiteScan callSites;
        for (const StmtPtr& statement : program.body) {
            if (statement) callSites.walk(*statement);
        }
        for (const CallExpr* callPtr : callSites.calls) {
            const CallExpr& call = *callPtr;
            const auto* callee = directCallee(call);
            if (callee == nullptr) continue;
            const std::size_t n =
                std::min(call.arguments.size(), callee->params.size());
            for (std::size_t i = 0; i < n; ++i) {
                if (callee->params[i] == nullptr) continue;
                const std::uint32_t calleeParam =
                    callee->params[i]->nodeId;
                if (!nonOwningParamDecls_.contains(calleeParam)) continue;
                const auto symbol = sema_.symbols.find(calleeParam);
                if (symbol == sema_.symbols.end() ||
                    symbol->second.type.kind != TypeKind::Array) {
                    continue;
                }
                const Expr* argument = call.arguments[i].get();
                if (argument == nullptr) continue;
                if (argument->kind == NodeKind::AsExpr ||
                    argument->kind == NodeKind::NonNullExpr) {
                    demote.insert(calleeParam);
                    continue;
                }
                if (argument->kind != NodeKind::Identifier) continue;
                const auto binding =
                    sema_.resolvedBindings.find(argument->nodeId);
                if (binding != sema_.resolvedBindings.end() &&
                    stackValueArrayDecls_.count(binding->second) != 0) {
                    demote.insert(calleeParam);
                }
            }
        }
        for (const std::uint32_t param : demote) {
            nonOwningParamDecls_.erase(param);
        }
    }
    // Ownership/last-use and RC-pair proof. A class binding whose one and
    // only use, anywhere in the unit, is a transfer into a call argument in
    // its declaring frame -- never written, never aliased, never read in a
    // nested frame (captured), in a loop, or on an alternate/exceptional
    // path (any such read would be a second use) -- can be moved at that
    // transfer: the retain a copy would emit and the release cancelling it
    // at the binding's death both disappear, and the moved-from state is
    // unobservable because the binding is never read again on any path,
    // including when the callee throws. Recorded in lastUseMoveDecls_.
    // The consumer is the statement-call emitter (emit/decl/stmt.cpp): a
    // call statement to a same-unit function moves the handle at this sole
    // transfer, and the declarator spelling drops the C++ `const` such a
    // move needs. The loops below additionally keep out every binding
    // whose C++ spelling is not a movable owning handle: stack-pointer
    // declarations (stackAllocDecls_/stackAliasDecls_), value-array index
    // snapshots, borrowed parameters (nonOwningParamDecls_: `T&` or
    // `const Handle&`, where a move is a copy at best and a pointee move
    // at worst), and by-ref/optional/rest parameters. The emitter repeats
    // these checks on the binding it actually sees (fail closed).
    const auto provenLastUseTransfer = [&](std::uint32_t binding, int frame) -> bool {
        if (scan.writtenBindings.count(binding) != 0) return false;
        const auto reads = scan.uses.find(std::to_string(binding));
        if (reads == scan.uses.end() || reads->second.size() != 1) return false;
        const auto& read = reads->second.front();
        if (read.second != frame || scan.loopReadIds.count(read.first) != 0) {
            return false;
        }
        for (const AliasCandidate& alias : scan.aliases) {
            if (alias.sourceBinding == binding) return false;
        }
        const auto calls = scan.callArgUses.find(std::to_string(binding));
        return calls != scan.callArgUses.end() &&
               std::any_of(calls->second.begin(), calls->second.end(),
                           [&](const CallArgUse& call) {
                               return call.identifier == read.first &&
                                      call.frame == frame;
                           });
    };
    for (const auto& entry : scan.candidates) {
        const AllocationCandidate& candidate = entry.second;
        if (candidate.declaration == nullptr ||
            isExported(*candidate.declaration, candidate.frame)) {
            continue;
        }
        const Type* type = sema_.typeOf(candidate.declaration->nodeId);
        if (type == nullptr || type->kind != TypeKind::Class) continue;
        // A stack-pointer spelling (`auto* const x = &local;`) is not a
        // movable owning handle; an index snapshot's `const auto` copy is
        // not either. Moving either is a plain copy of a pointer/value the
        // later spelling sites do not own.
        if (stackAllocDecls_.count(candidate.declaration->nodeId) != 0 ||
            stackAliasDecls_.count(candidate.declaration->nodeId) != 0 ||
            valueArrayIndexBindings_.count(candidate.declaration->nodeId) != 0) {
            continue;
        }
        if (provenLastUseTransfer(candidate.declaration->nodeId, candidate.frame)) {
            lastUseMoveDecls_.insert(candidate.declaration->nodeId);
        }
    }
    for (const AliasCandidate& alias : scan.aliases) {
        if (alias.declaration == nullptr ||
            isExported(*alias.declaration, alias.frame)) {
            continue;
        }
        const Type* type = sema_.typeOf(alias.declaration->nodeId);
        if (type == nullptr || type->kind != TypeKind::Class) continue;
        if (stackAllocDecls_.count(alias.binding) != 0 ||
            stackAliasDecls_.count(alias.binding) != 0 ||
            valueArrayIndexBindings_.count(alias.binding) != 0) {
            continue;
        }
        if (provenLastUseTransfer(alias.binding, alias.frame)) {
            lastUseMoveDecls_.insert(alias.binding);
        }
    }
    for (const StmtPtr& statement : program.body) {
        if (!statement || statement->kind != NodeKind::FunctionDeclaration) continue;
        const auto& function = static_cast<const FunctionDeclaration&>(*statement);
        for (const ParameterPtr& parameter : function.params) {
            if (!parameter || !parameter->name ||
                parameter->name->kind != NodeKind::Identifier) {
                continue;
            }
            const auto symbol = sema_.symbols.find(parameter->nodeId);
            if (symbol == sema_.symbols.end() ||
                symbol->second.type.kind != TypeKind::Class) {
                continue;
            }
            // A by-ref parameter's handle belongs to the caller: moving it
            // would empty the caller's binding, whose later reads this
            // proof cannot see. A borrowed parameter spells `T&` (a move
            // would move the pointee) or `const Handle&` (a move is a
            // copy); optional/rest parameters do not spell a plain owning
            // handle either.
            if (parameter->isRef || parameter->isRest || parameter->optional ||
                parameter->defaultValue != nullptr ||
                nonOwningParamDecls_.count(parameter->nodeId) != 0) {
                continue;
            }
            if (provenLastUseTransfer(parameter->nodeId, 1)) {
                lastUseMoveDecls_.insert(parameter->nodeId);
            }
        }
    }
    // Ctor-param sink move (the field-store analogue of the proof above).
    // A by-value string or private DAG edge whose sole use anywhere in
    // its region -- the ctor body, every parameter default, and this
    // class's own field initializers -- is the bare RHS identifier of a
    // plain `this.<data field> = <param>` store in the ctor body can be
    // moved at that store: the copy the store would otherwise emit is the
    // last observable use of the parameter, so moving it (and leaving the
    // parameter moved-from) changes no observable behavior, including on
    // the exceptional path (any later or alternate-path read, or a read
    // of the moved-from value in a catch handler, would be a second use
    // and rejects). Recorded in the same lastUseMoveDecls_ set: the
    // only read is a store, never a call argument. The class_expr.cpp
    // storeText consumer re-checks the field type, the plain op, and the
    // non-borrowed spelling before it spells std::move (fail closed).
    //
    // The whole-unit EscapeScan above cannot supply these facts: the
    // structural walk never descends into a class body, so ctor bodies
    // are invisible to it. Each ctor therefore gets a fresh EscapeScan
    // over exactly its region (frame 0 = the ctor frame; a nested
    // arrow/function read is frame >= 1 and rejects, which also covers
    // capture). Parameter properties reject outright: their generated
    // pre-body store (emit/class/class_decl.cpp ctorBodyText) already
    // reads the parameter outside the body, and a move for them belongs
    // at that store, not here. The private DAG proof additionally limits
    // the constructor to direct stores of simple parameters into fields.
    for (detail::ClassModel* model : models) {
        if (model == nullptr || model->decl == nullptr || model->builtin ||
            !classOwnedByThisUnit(*model)) {
            continue;
        }
        for (const detail::ClassMemberModel& member : model->members) {
            if (member.ctor == nullptr || member.ctor->body == nullptr) {
                continue;
            }
            const ConstructorDeclaration& ctor = *member.ctor;
            EscapeScan ctorScan(sema_);
            CtorSinkBlindSpotScan blindSpots;
            WriteNameScan writeNames;
            const auto scanRegion = [&](const Node& region) {
                ctorScan.walk(region);
                blindSpots.walk(region);
                writeNames.walk(region);
            };
            for (const ParameterPtr& parameter : ctor.params) {
                if (parameter && parameter->defaultValue) {
                    scanRegion(*parameter->defaultValue);
                }
            }
            for (const detail::ClassMemberModel& fieldMember : model->members) {
                if (fieldMember.field && fieldMember.field->initializer) {
                    scanRegion(*fieldMember.field->initializer);
                }
            }
            scanRegion(*ctor.body);
            if (blindSpots.found) continue;
            AssignmentScan bodyAssignments;
            bodyAssignments.walk(*ctor.body);
            for (const ParameterPtr& parameter : ctor.params) {
                if (!parameter || !parameter->name ||
                    parameter->name->kind != NodeKind::Identifier ||
                    parameter->isRef || parameter->isRest ||
                    parameter->optional ||
                    parameter->defaultValue != nullptr ||
                    parameter->access != AccessModifier::None ||
                    parameter->isReadonly ||
                    nonOwningParamDecls_.count(parameter->nodeId) != 0) {
                    continue;
                }
                const std::uint32_t binding = parameter->nodeId;
                const auto symbol = sema_.symbols.find(binding);
                if (symbol == sema_.symbols.end()) continue;
                const Type& paramType = symbol->second.type;
                const bool edge = model == privateDag &&
                    containsClassType(paramType, model->name) &&
                    detail::stripNullish(paramType).kind == TypeKind::Class;
                if (!edge && paramType.kind != TypeKind::String) continue;
                const detail::CppInfo paramInfo =
                    detail::classify(paramType);
                if (!paramInfo.representable ||
                    (!edge && (paramInfo.shape != detail::Shape::String ||
                               paramInfo.cpp != "std::string"))) {
                    continue;
                }
                if (ctorScan.writtenBindings.count(binding) != 0 ||
                    writeNames.names.count(
                        static_cast<const Identifier&>(*parameter->name)
                            .name) != 0) {
                    continue;
                }
                const auto reads = ctorScan.uses.find(std::to_string(binding));
                if (reads == ctorScan.uses.end() ||
                    reads->second.size() != 1) {
                    continue;
                }
                const auto& read = reads->second.front();
                if (read.second != 0 ||
                    ctorScan.loopReadIds.count(read.first) != 0) {
                    continue;
                }
                const auto readBinding =
                    sema_.resolvedBindings.find(read.first);
                if (readBinding == sema_.resolvedBindings.end() ||
                    readBinding->second != binding) {
                    continue;
                }
                bool aliased = false;
                for (const AliasCandidate& alias : ctorScan.aliases) {
                    if (alias.sourceBinding == binding) aliased = true;
                }
                if (aliased) continue;
                const AssignmentExpr* sink = nullptr;
                for (const AssignmentExpr* assignment :
                     bodyAssignments.assignments) {
                    if (assignment->op != AssignOp::Assign ||
                        !assignment->value ||
                        assignment->value->kind != NodeKind::Identifier ||
                        assignment->value->nodeId != read.first ||
                        !assignment->target ||
                        assignment->target->kind != NodeKind::MemberExpr) {
                        continue;
                    }
                    const auto& target =
                        static_cast<const MemberExpr&>(*assignment->target);
                    if (target.optional || !target.object) continue;
                    // constructionOnly requires the dedicated ThisExpr.
                    const bool receiver = edge
                        ? target.object->kind == NodeKind::ThisExpr
                        : target.object->kind == NodeKind::Identifier &&
                          static_cast<const Identifier&>(*target.object).name == "this";
                    if (!receiver) continue;
                    // A setter store is not a data-field store (the
                    // emitter spells it setterStoreText, never
                    // storeText); a method/static/weak name is not one
                    // either. Do not move through a type conversion.
                    if (detail::findClassAccessor(*model, target.property,
                                                  /*getter=*/false) !=
                        nullptr) {
                        continue;
                    }
                    const detail::ClassMemberModel* field =
                        detail::findClassMemberChain(*model, target.property,
                                                     nullptr);
                    if (field == nullptr || field->field == nullptr ||
                        field->isMethod || field->isStatic || field->isWeak) {
                        continue;
                    }
                    const detail::CppInfo fieldInfo =
                        detail::classify(field->type);
                    if (!fieldInfo.representable ||
                        fieldInfo.shape != paramInfo.shape ||
                        fieldInfo.cpp != paramInfo.cpp ||
                        (edge && field->type != paramType)) {
                        continue;
                    }
                    sink = assignment;
                    break;
                }
                if (sink != nullptr) lastUseMoveDecls_.insert(binding);
            }
        }
    }
    // The value-array pass removes class handles entirely and stores the
    // pointee structs directly. Keep its C++ element type consistent with
    // index and push lowering by leaving those classes on the Ref ABI.
    // Scoped to this unit's own models for the same multi-unit stability
    // reason as the reset above: a consuming unit must not flip the ABI a
    // declaring unit already emitted (such a class is exported, hence
    // already on Ref, or was decided where it was declared).
    //
    // plainValueOnly is the narrower, separately proven successor: an
    // element class the exclusivity proof below shows never materializes
    // as a handle anywhere in the unit (no construction outside the proven
    // pushes, no binding/signature/field typed by it outside the proven
    // array and index bindings, no weak/instanceof/cast/bare-this use, no
    // auto-weak edge, no subclass) also drops SharedBase and cp3_type_id
    // in its struct (class_decl.cpp gates). localRef stays forced false
    // either way; anything unclassifiable leaves plainValueOnly false.
    std::unordered_set<std::string> plainRejected;
    bool plainUnclassifiable = false;
    if (!valueArrayElementClasses.empty() && options_.workers.empty()) {
        std::unordered_map<std::string, std::uint32_t> candidateDecls;
        for (const std::string& name : valueArrayElementClasses) {
            const detail::ClassModel* candidate =
                detail::ModelRegistry::get().classByName(name);
            if (candidate != nullptr && candidate->decl != nullptr) {
                candidateDecls.emplace(name, candidate->decl->nodeId);
            } else {
                plainUnclassifiable = true;
            }
        }
        if (!plainUnclassifiable) {
            PlainValueOnlyScan plainScan(
                sema_, valueArrayElementClasses, candidateDecls,
                &valueArrayPushNews, &valueArrayPushCallees,
                [this](const TypeNode& typeNode) {
                    return typeOfNode(typeNode);
                });
            for (const StmtPtr& statement : program.body) {
                if (statement) plainScan.walk(*statement);
            }
            // Every owned model's member bodies/initializers explicitly:
            // the walk above reaches them through ClassDeclaration nodes,
            // and this pass reaches bodies regardless of statement-walk
            // reachability (models collected from nested declarations).
            // Foreign models are skipped: a non-owned class can only be
            // referenced from this unit through an export, which the
            // per-model gate below rejects for candidates.
            for (detail::ClassModel* model : models) {
                if (model == nullptr || model->decl == nullptr ||
                    !classOwnedByThisUnit(*model)) {
                    continue;
                }
                plainScan.walkClassMembers(*model->decl);
            }
            plainRejected = plainScan.rejected;
            plainUnclassifiable = plainScan.unclassifiable;

            const auto rejectTypedBy = [&](const Type& type) {
                for (const std::string& candidate :
                     valueArrayElementClasses) {
                    if (containsClassType(type, candidate)) {
                        plainRejected.insert(candidate);
                    }
                }
            };
            const auto rejectParamTypes = [&](const ParamList& params) {
                for (const auto& param : params) {
                    if (!param) continue;
                    const Identifier* id =
                        detail::parameterIdentifier(*param);
                    if (id != nullptr) {
                        if (const Type* type = sema_.typeOf(id->nodeId)) {
                            rejectTypedBy(*type);
                        }
                    }
                }
            };
            // Symbol bindings: no binding typed by a candidate survives
            // outside the proven array declarators (Array<C>) and the
            // proven index bindings (exactly C). The candidate's own
            // class-name binding (statics + `new`, keyed by its decl id)
            // is exempt: static members are rejected per-model below and
            // every `new C` is classified by the scan itself.
            for (const auto& [declId, info] : sema_.symbols) {
                for (const std::string& candidate :
                     valueArrayElementClasses) {
                    if (!containsClassType(info.type, candidate)) continue;
                    const auto declIt = candidateDecls.find(candidate);
                    if (declIt != candidateDecls.end() &&
                        declId == declIt->second &&
                        info.name == candidate &&
                        info.type.kind == TypeKind::Class &&
                        info.type.name == candidate) {
                        continue;
                    }
                    if (stackValueArrayDecls_.count(declId) != 0 &&
                        info.type.kind == TypeKind::Array &&
                        info.type.parts.size() == 1 &&
                        info.type.parts.front().kind == TypeKind::Class &&
                        info.type.parts.front().name == candidate) {
                        continue;
                    }
                    if (valueArrayIndexBindings_.count(declId) != 0 &&
                        info.type.kind == TypeKind::Class &&
                        info.type.name == candidate &&
                        info.type.parts.empty()) {
                        continue;
                    }
                    plainRejected.insert(candidate);
                }
            }
            // Function signatures mentioning a candidate (parameter,
            // return, or type-parameter constraint) spell its handle.
            for (const auto& entry : sema_.functions) {
                rejectTypedBy(entry.second.returnType);
                for (const Type& paramType : entry.second.paramTypes) {
                    rejectTypedBy(paramType);
                }
                for (const Type& typeParam : entry.second.typeParams) {
                    rejectTypedBy(typeParam);
                }
            }
            // Every model's member types (fields and method/accessor/ctor
            // signatures as collected, plus parameter binding types): a
            // signature or field typed by a candidate in ANY class spells
            // Ref<Candidate> -- for the candidate itself that is the
            // self-typed-signature exclusion, for other classes the
            // cross-class handle spelling.
            for (detail::ClassModel* model : models) {
                if (model == nullptr) continue;
                for (const detail::ClassMemberModel& member :
                     model->members) {
                    rejectTypedBy(member.type);
                    if (member.method != nullptr) {
                        rejectParamTypes(member.method->params);
                    }
                    if (member.ctor != nullptr) {
                        rejectParamTypes(member.ctor->params);
                    }
                    if (member.accessor != nullptr) {
                        rejectParamTypes(member.accessor->params);
                    }
                    // Annotation-resolved spellings (an alias to a candidate
                    // resolves here even though the collected member type
                    // keeps the alias name).
                    const TypeNode* annotation = nullptr;
                    if (member.field != nullptr) {
                        annotation = member.field->type.get();
                    } else if (member.parameterProperty != nullptr) {
                        annotation = member.parameterProperty->type.get();
                    } else if (member.method != nullptr) {
                        annotation = member.method->returnType.get();
                    } else if (member.accessor != nullptr) {
                        annotation = member.accessor->returnType.get();
                    }
                    if (annotation != nullptr) {
                        if (const auto resolved = typeOfNode(*annotation)) {
                            rejectTypedBy(*resolved);
                        }
                    }
                }
            }
            for (const detail::ObjectModel* object :
                 detail::ModelRegistry::get().objects()) {
                if (object == nullptr) continue;
                for (const detail::ObjectFieldModel& field :
                     object->fields) {
                    rejectTypedBy(field.type);
                }
                rejectTypedBy(object->indexType);
            }
            // Auto-weak / cycle-escape edges: any sema escape-site line
            // naming the candidate (as source or target) is an edge that
            // spells (or would spell) a handle/weak link to it.
            for (const std::string& line : sema_.cycleEscapeSites) {
                std::unordered_set<std::string> tokens;
                for (std::size_t i = 0; i < line.size();) {
                    const char c = line[i];
                    const bool start = (c >= 'A' && c <= 'Z') ||
                                       (c >= 'a' && c <= 'z') || c == '_' ||
                                       c == '$';
                    if (!start) {
                        ++i;
                        continue;
                    }
                    std::size_t j = i + 1;
                    while (j < line.size()) {
                        const char d = line[j];
                        if (!((d >= 'A' && d <= 'Z') || (d >= 'a' && d <= 'z') ||
                              (d >= '0' && d <= '9') || d == '_' || d == '$')) {
                            break;
                        }
                        ++j;
                    }
                    tokens.insert(line.substr(i, j - i));
                    i = j;
                }
                for (const std::string& candidate :
                     valueArrayElementClasses) {
                    if (tokens.count(candidate) != 0) {
                        plainRejected.insert(candidate);
                    }
                }
            }
        }
    }
    for (detail::ClassModel* model : models) {
        if (!model || !classOwnedByThisUnit(*model) ||
            valueArrayElementClasses.count(model->name) == 0) {
            continue;
        }
        model->localRef = false;
        bool plain = !plainUnclassifiable &&
                     plainRejected.count(model->name) == 0 &&
                     !hasOpaqueWeakField && options_.workers.empty() &&
                     model->decl != nullptr && !model->builtin &&
                     !model->decl->isExported &&
                     namedExports.count(model->name) == 0 &&
                     model->typeParams.empty() &&
                     model->decl->typeParams.empty() &&
                     !model->cycleCollector &&
                     weakTargetedClasses.count(model->name) == 0 &&
                     model->baseName.empty() &&
                     model->decl->extendsType == nullptr &&
                     model->decl->extendsExpr == nullptr &&
                     model->decl->implementsTypes.empty() &&
                     stackSafeConstructor(*model);
        if (plain) {
            for (const detail::ClassMemberModel& member : model->members) {
                if (member.isStatic || member.isVirtual ||
                    member.staticBlock != nullptr || member.isWeak) {
                    plain = false;
                    break;
                }
            }
        }
        if (plain) {
            // Self-typed returns in the candidate's own signature (field,
            // parameter, and collected member types already rejected
            // through the member-type sweep above; the annotation
            // resolution is the LocalRef gate's own check, fail-closed).
            for (const detail::ClassMemberModel& member : model->members) {
                const TypeNode* annotation = nullptr;
                if (member.method != nullptr) {
                    annotation = member.method->returnType.get();
                } else if (member.accessor != nullptr &&
                           member.accessor->accessor == AccessorKind::Get) {
                    annotation = member.accessor->returnType.get();
                } else if (member.field != nullptr) {
                    annotation = member.field->type.get();
                } else if (member.parameterProperty != nullptr) {
                    annotation = member.parameterProperty->type.get();
                }
                if (annotation == nullptr) continue;
                const auto resolved = typeOfNode(*annotation);
                if (!resolved ||
                    containsClassType(*resolved, model->name)) {
                    plain = false;
                    break;
                }
            }
        }
        if (plain) {
            // No subclass anywhere in the registry (direct or transitive).
            for (const detail::ClassModel* other : models) {
                if (other == nullptr || other == model) continue;
                const detail::ClassModel* base = other;
                int guard = 0;
                while (base != nullptr && guard++ < 64) {
                    if (base->baseName == model->name) {
                        plain = false;
                        break;
                    }
                    base = base->baseName.empty()
                               ? nullptr
                               : detail::ModelRegistry::get().classByName(
                                     base->baseName);
                }
                if (!plain) break;
            }
        }
        if (plain) model->plainValueOnly = true;
    }
}

std::optional<std::uint32_t> Generator::valueArrayBindingId(const Expr& expression) const {
    const Expr* base = &expression;
    if (base->kind == NodeKind::IndexExpr) {
        base = static_cast<const IndexExpr&>(*base).object.get();
    }
    if (base == nullptr || base->kind != NodeKind::Identifier) return std::nullopt;
    const auto& id = static_cast<const Identifier&>(*base);
    const auto resolved = sema_.resolvedBindings.find(id.nodeId);
    if (resolved == sema_.resolvedBindings.end()) return std::nullopt;
    return resolved->second;
}

bool Generator::isStackValueArray(const Expr& expression) const {
    const auto binding = valueArrayBindingId(expression);
    return binding && stackValueArrayDecls_.contains(*binding);
}

const std::string* Generator::interfaceValueArrayType(const Expr& expression) const {
    const auto binding = valueArrayBindingId(expression);
    if (!binding) return nullptr;
    const auto type = interfaceValueArrayTypes_.find(*binding);
    return type != interfaceValueArrayTypes_.end() ? &type->second : nullptr;
}

const Generator::ScalarArrayField* Generator::scalarArrayField(const Expr& expression) const {
    const auto binding = valueArrayBindingId(expression);
    if (!binding) return nullptr;
    const auto field = scalarArrayFields_.find(*binding);
    return field != scalarArrayFields_.end() ? &field->second : nullptr;
}

std::string Generator::valueArrayElementCpp(const Type& element, std::uint32_t binding) const {
    if (const auto type = interfaceValueArrayTypes_.find(binding);
        type != interfaceValueArrayTypes_.end()) return type->second;
    if (const auto field = scalarArrayFields_.find(binding); field != scalarArrayFields_.end()) {
        return detail::classify(field->second.type).cpp;
    }
    if (stackValueArrayDecls_.count(binding) == 0) return {};
    // The fixed-size scalar literal lane stores plain scalar elements: the
    // element spelling is the scalar's own, with no handle to strip.
    {
        Type elemBase = element;
        if (elemBase.isLiteral()) elemBase = elemBase.literalBaseType();
        const detail::CppInfo scalarCi = detail::classify(elemBase);
        if (scalarCi.representable &&
            (scalarCi.shape == detail::Shape::Number ||
             scalarCi.shape == detail::Shape::Native ||
             scalarCi.shape == detail::Shape::String ||
             scalarCi.shape == detail::Shape::Enum)) {
            return scalarCi.cpp;
        }
    }
    const auto cpp = detail::classify(element).cpp;
    for (std::string_view prefix : {"::cp3::runtime::Ref<", "::cp3::runtime::LocalRef<"}) {
        if (cpp.starts_with(prefix) && cpp.ends_with('>')) {
            return cpp.substr(prefix.size(), cpp.size() - prefix.size() - 1);
        }
    }
    return {};
}

namespace {

const Identifier* identifier(const Node* node) {
    return node && node->kind == NodeKind::Identifier
               ? &static_cast<const Identifier&>(*node)
               : nullptr;
}

bool numberIs(const Expr* expression, double value) {
    return expression && expression->kind == NodeKind::NumberLiteral &&
           static_cast<const NumberLiteral&>(*expression).value == value;
}

bool isName(const Node* node, const std::string& name) {
    const Identifier* id = identifier(node);
    return id && id->name == name;
}

bool assignmentTo(const Stmt* statement, const std::string& name,
                  const AssignmentExpr*& assignment) {
    if (!statement || statement->kind != NodeKind::expressionstatement) return false;
    const auto& es = static_cast<const expressionstatement&>(*statement);
    if (!es.expression || es.expression->kind != NodeKind::AssignmentExpr) return false;
    assignment = &static_cast<const AssignmentExpr&>(*es.expression);
    return assignment->op == AssignOp::Assign && isName(assignment->target.get(), name);
}

bool unitIncrement(const AssignmentExpr& assignment, const std::string& index) {
    if (!assignment.value || assignment.value->kind != NodeKind::BinaryExpr) return false;
    const auto& add = static_cast<const BinaryExpr&>(*assignment.value);
    return add.op == BinaryOp::Add && isName(add.left.get(), index) &&
           numberIs(add.right.get(), 1.0);
}

bool offsetForIndex(const Expr* offset, const std::string& index,
                    std::size_t width) {
    if (width == 1 && isName(offset, index)) return true;
    if (!offset || offset->kind != NodeKind::BinaryExpr) return false;
    const auto& mul = static_cast<const BinaryExpr&>(*offset);
    return mul.op == BinaryOp::Multiply && isName(mul.left.get(), index) &&
           numberIs(mul.right.get(), static_cast<double>(width));
}

struct ProvenLoop {
    const WhileStatement* loop = nullptr;
    const CallExpr* read = nullptr;
    const MemberExpr* callee = nullptr;
    const Expr* offset = nullptr;
    const Expr* bound = nullptr;
    std::string receiver;
    std::size_t width = 0;
    bool float64 = false;
};

struct ExactRange {
    long double minimum = 0.0L;
    long double maximum = 0.0L;
    unsigned fractionalBits = 0;
};

std::optional<unsigned> exactFractionalBits(double value) {
    if (!std::isfinite(value)) return std::nullopt;
    for (unsigned bits = 0; bits <= 52; ++bits) {
        const long double scaled = std::ldexp(static_cast<long double>(value),
                                              static_cast<int>(bits));
        if (std::trunc(scaled) == scaled &&
            std::fabs(scaled) <= 9007199254740992.0L) {
            return bits;
        }
    }
    return std::nullopt;
}

bool exactAtRange(const ExactRange& range) {
    if (range.fractionalBits > 52 ||
        !std::isfinite(static_cast<double>(range.minimum)) ||
        !std::isfinite(static_cast<double>(range.maximum))) return false;
    const long double scale = std::ldexp(1.0L,
                                         static_cast<int>(range.fractionalBits));
    return std::max(std::fabs(range.minimum), std::fabs(range.maximum)) * scale <=
           9007199254740992.0L;
}

bool sideEffectFreeValue(const Expr& expression) {
    switch (expression.kind) {
        case NodeKind::NumberLiteral:
        case NodeKind::StringLiteral:
        case NodeKind::BoolLiteral:
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
        case NodeKind::Identifier:
        case NodeKind::ThisExpr:
            return true;
        case NodeKind::MemberExpr: {
            const auto& member = static_cast<const MemberExpr&>(expression);
            return !member.optional && member.object &&
                   sideEffectFreeValue(*member.object);
        }
        case NodeKind::IndexExpr: {
            const auto& index = static_cast<const IndexExpr&>(expression);
            return index.object && index.index &&
                   sideEffectFreeValue(*index.object) &&
                   sideEffectFreeValue(*index.index);
        }
        case NodeKind::UnaryExpr: {
            const auto& unary = static_cast<const UnaryExpr&>(expression);
            return unary.op != UnaryOp::Delete && unary.operand &&
                   sideEffectFreeValue(*unary.operand);
        }
        case NodeKind::BinaryExpr: {
            const auto& binary = static_cast<const BinaryExpr&>(expression);
            return binary.left && binary.right &&
                   sideEffectFreeValue(*binary.left) &&
                   sideEffectFreeValue(*binary.right);
        }
        case NodeKind::LogicalExpr: {
            const auto& logical = static_cast<const LogicalExpr&>(expression);
            return logical.left && logical.right &&
                   sideEffectFreeValue(*logical.left) &&
                   sideEffectFreeValue(*logical.right);
        }
        case NodeKind::ConditionalExpr: {
            const auto& conditional = static_cast<const ConditionalExpr&>(expression);
            return conditional.condition && conditional.whenTrue &&
                   conditional.whenFalse &&
                   sideEffectFreeValue(*conditional.condition) &&
                   sideEffectFreeValue(*conditional.whenTrue) &&
                   sideEffectFreeValue(*conditional.whenFalse);
        }
        default:
            return false;
    }
}

std::optional<ExactRange> exactexpressionRange(
    const Expr& expression, const std::string& induction,
    long double inductionMaximum,
    const std::unordered_map<std::string, double>& constants) {
    if (expression.kind == NodeKind::NumberLiteral) {
        const double value = static_cast<const NumberLiteral&>(expression).value;
        const auto bits = exactFractionalBits(value);
        if (!bits) return std::nullopt;
        return ExactRange{value, value, *bits};
    }
    if (expression.kind == NodeKind::Identifier) {
        const std::string& name = static_cast<const Identifier&>(expression).name;
        if (name == induction) return ExactRange{0.0L, inductionMaximum, 0};
        const auto constant = constants.find(name);
        if (constant == constants.end()) return std::nullopt;
        const auto bits = exactFractionalBits(constant->second);
        if (!bits) return std::nullopt;
        return ExactRange{constant->second, constant->second, *bits};
    }
    if (expression.kind != NodeKind::BinaryExpr) return std::nullopt;
    const auto& binary = static_cast<const BinaryExpr&>(expression);
    if (!binary.left || !binary.right) return std::nullopt;
    const auto left = exactexpressionRange(*binary.left, induction,
                                           inductionMaximum, constants);
    const auto right = exactexpressionRange(*binary.right, induction,
                                            inductionMaximum, constants);
    if (!left || !right) return std::nullopt;
    ExactRange result;
    if (binary.op == BinaryOp::Add) {
        result.minimum = left->minimum + right->minimum;
        result.maximum = left->maximum + right->maximum;
        result.fractionalBits = std::max(left->fractionalBits,
                                         right->fractionalBits);
    } else if (binary.op == BinaryOp::Subtract) {
        result.minimum = left->minimum - right->maximum;
        result.maximum = left->maximum - right->minimum;
        result.fractionalBits = std::max(left->fractionalBits,
                                         right->fractionalBits);
    } else if (binary.op == BinaryOp::Multiply) {
        const long double products[] = {
            left->minimum * right->minimum,
            left->minimum * right->maximum,
            left->maximum * right->minimum,
            left->maximum * right->maximum};
        result.minimum = *std::min_element(std::begin(products), std::end(products));
        result.maximum = *std::max_element(std::begin(products), std::end(products));
        result.fractionalBits = left->fractionalBits + right->fractionalBits;
    } else if (binary.op == BinaryOp::Modulo &&
               left->fractionalBits == 0 && right->minimum == right->maximum &&
               right->minimum > 0.0L &&
               std::trunc(right->minimum) == right->minimum &&
               left->minimum >= 0.0L) {
        result.minimum = 0.0L;
        result.maximum = std::min(left->maximum, right->maximum - 1.0L);
        result.fractionalBits = 0;
    } else {
        return std::nullopt;
    }
    if (!exactAtRange(result)) return std::nullopt;
    return result;
}

class IdentifierWrites final : public detail::StructuralWalk {
public:
    explicit IdentifierWrites(const SemaResult& sema) : sema_(sema) {}

    std::unordered_set<std::uint32_t> bindings;

protected:
    void writeIdentifier(const Identifier& id) override {
        const auto binding = sema_.resolvedBindings.find(id.nodeId);
        if (binding != sema_.resolvedBindings.end()) bindings.insert(binding->second);
    }

private:
    const SemaResult& sema_;
};

class ArrayUseScan final : public detail::StructuralWalk {
public:
    explicit ArrayUseScan(const SemaResult& sema) : sema_(sema) {}
    std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>> reads;
    std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> indexReads;
    std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> indexBaseReads;
    std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> bufferReads;
    std::unordered_set<std::uint32_t> writes;

protected:
    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::IndexExpr) {
            const auto& index = static_cast<const IndexExpr&>(node);
            if (const Identifier* id = identifier(index.object.get())) {
                const auto binding = sema_.resolvedBindings.find(id->nodeId);
                if (binding != sema_.resolvedBindings.end()) {
                    indexReads[binding->second].push_back(index.nodeId);
                    indexBaseReads[binding->second].push_back(id->nodeId);
                }
            }
        } else if (node.kind == NodeKind::MemberExpr) {
            const auto& member = static_cast<const MemberExpr&>(node);
            if (member.property == "buffer") {
                if (const Identifier* id = identifier(member.object.get())) {
                    const auto binding = sema_.resolvedBindings.find(id->nodeId);
                    if (binding != sema_.resolvedBindings.end()) {
                        bufferReads[binding->second].push_back(id->nodeId);
                    }
                }
            }
        }
        return false;
    }

    void readIdentifier(const Identifier& id) override {
        const auto binding = sema_.resolvedBindings.find(id.nodeId);
        if (binding != sema_.resolvedBindings.end()) {
            reads[binding->second].insert(id.nodeId);
        }
    }

    void writeIdentifier(const Identifier& id) override {
        const auto binding = sema_.resolvedBindings.find(id.nodeId);
        if (binding != sema_.resolvedBindings.end()) writes.insert(binding->second);
    }

private:
    const SemaResult& sema_;
};

class ArrayIndexWriteScan final : public detail::StructuralWalk {
public:
    explicit ArrayIndexWriteScan(const SemaResult& sema) : sema_(sema) {}
    std::unordered_map<std::uint32_t, std::vector<const IndexExpr*>> writes;

protected:
    bool onNode(const Node& node) override {
        const Expr* target = nullptr;
        if (node.kind == NodeKind::AssignmentExpr) {
            const auto& assignment = static_cast<const AssignmentExpr&>(node);
            if (assignment.op == AssignOp::Assign) target = assignment.target.get();
        } else if (node.kind == NodeKind::UpdateExpr) {
            target = static_cast<const UpdateExpr&>(node).operand.get();
        }
        if (!target || target->kind != NodeKind::IndexExpr) return false;
        const auto& index = static_cast<const IndexExpr&>(*target);
        const Identifier* id = identifier(index.object.get());
        if (!id) return false;
        const auto binding = sema_.resolvedBindings.find(id->nodeId);
        if (binding != sema_.resolvedBindings.end()) {
            writes[binding->second].push_back(&index);
        }
        return false;
    }

private:
    const SemaResult& sema_;
};

class DataViewUseScan final : public detail::StructuralWalk {
public:
    explicit DataViewUseScan(const SemaResult& sema) : sema_(sema) {}
    std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>> reads;
    std::unordered_map<std::uint32_t, std::vector<const CallExpr*>> calls;

protected:
    bool onNode(const Node& node) override {
        if (node.kind != NodeKind::CallExpr) return false;
        const auto& call = static_cast<const CallExpr&>(node);
        if (!call.callee || call.callee->kind != NodeKind::MemberExpr) return false;
        const auto& member = static_cast<const MemberExpr&>(*call.callee);
        const Identifier* receiver = identifier(member.object.get());
        if (!receiver) return false;
        const auto binding = sema_.resolvedBindings.find(receiver->nodeId);
        if (binding != sema_.resolvedBindings.end()) {
            calls[binding->second].push_back(&call);
        }
        return false;
    }

    void readIdentifier(const Identifier& id) override {
        const auto binding = sema_.resolvedBindings.find(id.nodeId);
        if (binding != sema_.resolvedBindings.end()) {
            reads[binding->second].insert(id.nodeId);
        }
    }

private:
    const SemaResult& sema_;
};

const VariableDeclarator* findDeclarator(const Program& program,
                                         std::uint32_t nodeId) {
    for (const StmtPtr& statement : program.body) {
        if (!statement) continue;
        const VariableDeclaration* declaration = nullptr;
        if (statement->kind == NodeKind::VariableDeclaration) {
            declaration = &static_cast<const VariableDeclaration&>(*statement);
        } else if (statement->kind == NodeKind::ExportDeclaration) {
            const auto& exported = static_cast<const ExportDeclaration&>(*statement);
            if (exported.declaration &&
                exported.declaration->kind == NodeKind::VariableDeclaration) {
                declaration = &static_cast<const VariableDeclaration&>(
                    *exported.declaration);
            }
        }
        if (!declaration) continue;
        for (const VariableDeclaratorPtr& item : declaration->declarations) {
            if (item && item->nodeId == nodeId) return item.get();
        }
    }
    return nullptr;
}

// A DataView may only use this raw-pointer path when its backing bytes come
// from a fresh, fixed-size, ordinary typed array whose only aliases are direct
// indexed accesses and the one DataView buffer construction. This excludes
// shared buffers, escaped ArrayBuffers, buffer replacement, and unknown calls.
bool hasStableTypedArrayBacking(const Program& program, std::uint32_t binding,
                               const std::unordered_set<std::uint32_t>& exports,
                               const IdentifierWrites& writes,
                               const ArrayUseScan& uses,
                               const SemaResult& sema) {
    if (exports.count(binding) != 0 || writes.bindings.count(binding) != 0) {
        return false;
    }
    const VariableDeclarator* declaration = findDeclarator(program, binding);
    if (!declaration || !declaration->init ||
        declaration->init->kind != NodeKind::NewExpr) return false;
    const auto& allocation = static_cast<const NewExpr&>(*declaration->init);
    if (!allocation.callee || allocation.callee->kind != NodeKind::Identifier ||
        allocation.arguments.size() != 1 || !allocation.arguments.front()) {
        return false;
    }
    // The resolved declaration type identifies the concrete typed-array
    // family. Requiring a numeric length constructor rejects buffer-backed
    // views, including SharedArrayBuffer-backed views.
    if (allocation.arguments.front()->kind != NodeKind::Identifier &&
        allocation.arguments.front()->kind != NodeKind::NumberLiteral) {
        return false;
    }
    const Type* arrayType = sema.typeOf(declaration->nodeId);
    const detail::CppInfo arrayInfo = arrayType ? detail::classify(*arrayType)
                                                : detail::CppInfo{};
    if (arrayInfo.shape != detail::Shape::TypedArray) return false;
    const Type* lengthType = sema.typeOf(allocation.arguments.front()->nodeId);
    if (!lengthType ||
        (lengthType->kind != TypeKind::F64 &&
         lengthType->kind != TypeKind::Native &&
         !(lengthType->kind == TypeKind::Literal &&
           lengthType->literalBase == TypeKind::F64))) return false;
    const auto buffer = uses.bufferReads.find(binding);
    const auto indexed = uses.indexBaseReads.find(binding);
    const auto reads = uses.reads.find(binding);
    if (buffer == uses.bufferReads.end() || buffer->second.size() != 1 ||
        reads == uses.reads.end()) return false;
    std::unordered_set<std::uint32_t> allowed(buffer->second.begin(),
                                              buffer->second.end());
    if (indexed != uses.indexBaseReads.end()) {
        allowed.insert(indexed->second.begin(), indexed->second.end());
    }
    return !allowed.empty() && reads->second == allowed;
}

std::optional<ExactRange> proveExactArrayFill(
    const WhileStatement& loop, const std::string& arrayName,
    const std::string& indexName,
    const std::unordered_set<std::string>& zeroIndices,
    const std::unordered_map<std::string, double>& constants,
    const SemaResult& sema, const ArrayIndexWriteScan& writes,
    const ArrayUseScan& uses, std::uint32_t arrayBinding,
    const IndexExpr** fillTarget = nullptr) {
    if (!zeroIndices.count(indexName) || !loop.condition ||
        loop.condition->kind != NodeKind::BinaryExpr || !loop.body ||
        loop.body->kind != NodeKind::BlockStatement) return std::nullopt;
    const auto& condition = static_cast<const BinaryExpr&>(*loop.condition);
    const Identifier* bound = identifier(condition.right.get());
    if (condition.op != BinaryOp::LessThan ||
        !isName(condition.left.get(), indexName) || !bound ||
        !constants.count(bound->name)) return std::nullopt;
    const double length = constants.at(bound->name);
    if (!(length > 0.0) || std::floor(length) != length ||
        length > 9007199254740991.0) return std::nullopt;
    const auto& body = static_cast<const BlockStatement&>(*loop.body);
    if (body.body.size() != 3 || !body.body.back() ||
        body.body.back()->kind != NodeKind::expressionstatement) return std::nullopt;
    const auto& incrementStmt = static_cast<const expressionstatement&>(*body.body.back());
    if (!incrementStmt.expression ||
        incrementStmt.expression->kind != NodeKind::AssignmentExpr) return std::nullopt;
    const auto& increment = static_cast<const AssignmentExpr&>(*incrementStmt.expression);
    if (increment.op != AssignOp::Assign || !unitIncrement(increment, indexName)) {
        return std::nullopt;
    }
    const AssignmentExpr* fill = nullptr;
    for (std::size_t i = 0; i + 1 < body.body.size(); ++i) {
        if (!body.body[i] || body.body[i]->kind != NodeKind::expressionstatement) {
            return std::nullopt;
        }
        const auto& statement = static_cast<const expressionstatement&>(*body.body[i]);
        if (!statement.expression || statement.expression->kind != NodeKind::AssignmentExpr) {
            return std::nullopt;
        }
        const auto& assignment = static_cast<const AssignmentExpr&>(*statement.expression);
        if (assignment.op != AssignOp::Assign || !assignment.value ||
            !sideEffectFreeValue(*assignment.value) || !assignment.target ||
            assignment.target->kind != NodeKind::IndexExpr) return std::nullopt;
        const auto& target = static_cast<const IndexExpr&>(*assignment.target);
        const Identifier* targetArray = identifier(target.object.get());
        const Type* targetType = targetArray ? sema.typeOf(targetArray->nodeId) : nullptr;
        const detail::CppInfo targetInfo = targetType
            ? detail::classify(*targetType) : detail::CppInfo{};
        if (!targetArray || targetInfo.shape != detail::Shape::TypedArray ||
            !isName(target.index.get(), indexName)) return std::nullopt;
        if (!isName(target.object.get(), arrayName)) continue;
        if (fill) return std::nullopt;
        fill = &assignment;
    }
    if (!fill) return std::nullopt;
    if (fillTarget) *fillTarget = &static_cast<const IndexExpr&>(*fill->target);
    const auto allWrites = writes.writes.find(arrayBinding);
    if (allWrites == writes.writes.end() || allWrites->second.size() != 1 ||
        allWrites->second.front()->nodeId !=
            static_cast<const IndexExpr&>(*fill->target).nodeId) return std::nullopt;
    const auto indexReads = uses.indexReads.find(arrayBinding);
    const auto indexBaseReads = uses.indexBaseReads.find(arrayBinding);
    const auto bufferReads = uses.bufferReads.find(arrayBinding);
    const auto allReads = uses.reads.find(arrayBinding);
    if (indexReads == uses.indexReads.end() || indexReads->second.size() != 1 ||
        indexReads->second.front() != allWrites->second.front()->nodeId ||
        indexBaseReads == uses.indexBaseReads.end() ||
        indexBaseReads->second.size() != 1 ||
        bufferReads == uses.bufferReads.end() || bufferReads->second.size() != 1 ||
        allReads == uses.reads.end()) return std::nullopt;
    std::unordered_set<std::uint32_t> allowedReads{
        indexBaseReads->second.front(), bufferReads->second.front()};
    if (allowedReads.size() != 2 || allReads->second != allowedReads ||
        uses.writes.count(arrayBinding) != 0) return std::nullopt;
    const Type* indexType = sema.typeOf(condition.left->nodeId);
    if (indexType == nullptr ||
        (indexType->kind != TypeKind::Native && indexType->kind != TypeKind::F64)) {
        return std::nullopt;
    }
    return exactexpressionRange(*fill->value, indexName,
                                static_cast<long double>(length - 1.0), constants);
}

bool proveDataViewLoop(const WhileStatement& loop, const std::string& index,
                       const std::unordered_set<std::string>& zeroIndices,
                       const std::unordered_map<std::string, double>& constants,
                       const SemaResult& sema, ProvenLoop& proven) {
    if (!zeroIndices.count(index) || !loop.condition ||
        loop.condition->kind != NodeKind::BinaryExpr || !loop.body ||
        loop.body->kind != NodeKind::BlockStatement) return false;
    const auto& condition = static_cast<const BinaryExpr&>(*loop.condition);
    if (condition.op != BinaryOp::LessThan || !isName(condition.left.get(), index)) return false;
    const Identifier* boundName = identifier(condition.right.get());
    if (!boundName || !constants.count(boundName->name)) return false;
    if (constants.at(boundName->name) < 0.0 ||
        std::floor(constants.at(boundName->name)) != constants.at(boundName->name) ||
        constants.at(boundName->name) > 9007199254740991.0) return false;

    const auto& body = static_cast<const BlockStatement&>(*loop.body);
    if (body.body.size() != 2) return false;
    const AssignmentExpr* reduce = nullptr;
    const AssignmentExpr* increment = nullptr;
    if (!assignmentTo(body.body[0].get(), "", reduce)) {
        // The reduction target is discovered from its assignment node below.
        if (!body.body[0] || body.body[0]->kind != NodeKind::expressionstatement) return false;
        const auto& es = static_cast<const expressionstatement&>(*body.body[0]);
        if (!es.expression || es.expression->kind != NodeKind::AssignmentExpr) return false;
        reduce = &static_cast<const AssignmentExpr&>(*es.expression);
    }
    if (!reduce || reduce->op != AssignOp::Assign || !identifier(reduce->target.get()) ||
        !reduce->value || reduce->value->kind != NodeKind::BinaryExpr) return false;
    if (!assignmentTo(body.body[1].get(), index, increment) || !unitIncrement(*increment, index)) return false;
    const auto& sum = static_cast<const BinaryExpr&>(*reduce->value);
    if (sum.op != BinaryOp::Add || !isName(sum.left.get(), identifier(reduce->target.get())->name) ||
        !sum.right || sum.right->kind != NodeKind::CallExpr) return false;
    const auto& call = static_cast<const CallExpr&>(*sum.right);
    if (!call.callee || call.callee->kind != NodeKind::MemberExpr || call.optional) return false;
    const auto& member = static_cast<const MemberExpr&>(*call.callee);
    const Identifier* receiver = identifier(member.object.get());
    if (!receiver || member.optional || call.arguments.empty()) return false;

    std::size_t width = 0;
    bool float64 = false;
    if (member.property == "getUint8" && call.arguments.size() == 1) width = 1;
    if (member.property == "getFloat64" && call.arguments.size() == 2 &&
        call.arguments[1] && call.arguments[1]->kind == NodeKind::BoolLiteral &&
        static_cast<const BoolLiteral&>(*call.arguments[1]).value) {
        width = 8;
        float64 = true;
    }
    if (!width || !offsetForIndex(call.arguments[0].get(), index, width)) return false;

    const Type* receiverType = sema.typeOf(receiver->nodeId);
    if (!receiverType || receiverType->kind != TypeKind::Class || receiverType->name != "DataView") return false;

    // The receiver's declaration is checked in the outer sequential scan.
    proven.loop = &loop;
    proven.read = &call;
    proven.callee = &member;
    proven.offset = call.arguments[0].get();
    proven.bound = condition.right.get();
    proven.receiver = receiver->name;
    proven.width = width;
    proven.float64 = float64;
    return true;
}

// --- Exact f64 array-reduction fill scan (exported below as
// cp3::detail::proveExactF64ArrayReduction) ----------------------------------
// Fail-closed whole-program scan behind that wrapper. Every write to the
// receiver binding (`recv[i] = v`, `recv.push(v)`, `recv.fill(v)`, array
// literal / typed-array elements) is recorded for ExactRange evaluation;
// every other use of the binding (a return, a call argument, a store, a
// rebinding, a compound/update element write, any other member call, a
// `.buffer` read) rejects, because an alias could then be written through a
// path this scan cannot see. Reads are accounted by node id: the receiver
// identifier is allowed only as an index object, a `.length` object, or the
// object of a recorded push/fill call (all inserted by onNode pre-order,
// before the walk descends to the identifier).

std::optional<std::uint32_t> exactResolvedBinding(const SemaResult& sema,
                                                  std::uint32_t nodeId) {
    const auto binding = sema.resolvedBindings.find(nodeId);
    if (binding == sema.resolvedBindings.end()) return std::nullopt;
    return binding->second;
}

const Identifier* exactRootIdentifier(const Expr* expression) {
    const Expr* current = expression;
    while (current != nullptr &&
           (current->kind == NodeKind::MemberExpr ||
            current->kind == NodeKind::IndexExpr)) {
        current = current->kind == NodeKind::MemberExpr
                      ? static_cast<const MemberExpr&>(*current).object.get()
                      : static_cast<const IndexExpr&>(*current).object.get();
    }
    return identifier(current);
}

std::optional<double> exactConstNumber(const Expr* expression) {
    if (!expression) return std::nullopt;
    if (expression->kind == NodeKind::NumberLiteral) {
        return static_cast<const NumberLiteral&>(*expression).value;
    }
    if (expression->kind == NodeKind::UnaryExpr) {
        const auto& unary = static_cast<const UnaryExpr&>(*expression);
        if (unary.op == UnaryOp::Negate && unary.operand &&
            unary.operand->kind == NodeKind::NumberLiteral) {
            return -static_cast<const NumberLiteral&>(*unary.operand).value;
        }
    }
    return std::nullopt;
}

// True when a subtree contains an index expression rooted at the receiver
// binding (a destructuring/iteration write target the write accounting
// below cannot record as a value).
class ExactReceiverIndexScan final : public detail::StructuralWalk {
public:
    ExactReceiverIndexScan(const SemaResult& sema,
                           std::uint32_t receiverBinding)
        : sema_(sema), receiverBinding_(receiverBinding) {}

    bool found = false;

protected:
    bool onNode(const Node& node) override {
        if (node.kind != NodeKind::IndexExpr) return false;
        const Identifier* root = exactRootIdentifier(
            static_cast<const Expr*>(&node));
        const auto binding = root ? exactResolvedBinding(sema_, root->nodeId)
                                  : std::nullopt;
        if (binding && *binding == receiverBinding_) found = true;
        return false;
    }

private:
    const SemaResult& sema_;
    std::uint32_t receiverBinding_;
};

// Name-resolution guard for exactexpressionRange, which keys identifiers by
// NAME only: every use of the induction name must resolve to the loop
// counter binding, and every use of a registered numeric-constant name must
// resolve to that constant's declarator binding. Any other identifier is
// left to the evaluator (which rejects unknown names). This closes the
// shadowed-local hole a name-keyed evaluation would otherwise open.
class ExactNameGuard final : public detail::StructuralWalk {
public:
    ExactNameGuard(const SemaResult& sema, const std::string& induction,
                   std::uint32_t inductionBinding,
                   const std::unordered_map<std::string,
                                            std::uint32_t>& constBindings)
        : sema_(sema),
          induction_(induction),
          inductionBinding_(inductionBinding),
          constBindings_(constBindings) {}

    bool ok = true;

protected:
    void readIdentifier(const Identifier& id) override {
        if (id.name == induction_) {
            const auto binding = exactResolvedBinding(sema_, id.nodeId);
            if (!binding || *binding != inductionBinding_) ok = false;
            return;
        }
        const auto constant = constBindings_.find(id.name);
        if (constant != constBindings_.end()) {
            const auto binding = exactResolvedBinding(sema_, id.nodeId);
            if (!binding || *binding != constant->second) ok = false;
        }
    }

private:
    const SemaResult& sema_;
    std::string induction_;
    std::uint32_t inductionBinding_;
    const std::unordered_map<std::string, std::uint32_t>& constBindings_;
};

class ExactFillScan final : public detail::StructuralWalk {
public:
    ExactFillScan(const SemaResult& sema, std::uint32_t receiverBinding)
        : sema_(sema), receiverBinding_(receiverBinding) {}

    bool ok = true;
    std::unordered_set<std::uint32_t> allowedIds;
    std::vector<const Expr*> writes;
    std::vector<const WhileStatement*> loops;
    std::unordered_map<std::uint32_t, const VariableDeclarator*> declarators;
    // Numeric `const` declarators by name: value + declarator binding. A
    // name registered for two different bindings is poisoned (dropped).
    std::unordered_map<std::string, std::pair<double, std::uint32_t>> constants;
    std::unordered_set<std::string> poisonedConstants;

protected:
    bool onNode(const Node& node) override {
        switch (node.kind) {
            case NodeKind::VariableDeclaration: {
                const auto& declaration =
                    static_cast<const VariableDeclaration&>(node);
                if (declaration.kind == VarKind::Const) {
                    for (const VariableDeclaratorPtr& item :
                         declaration.declarations) {
                        if (!item || !item->id ||
                            item->id->kind != NodeKind::Identifier) {
                            continue;
                        }
                        const auto value = exactConstNumber(item->init.get());
                        if (!value) continue;
                        const std::string& name =
                            static_cast<const Identifier&>(*item->id).name;
                        if (poisonedConstants.count(name) != 0) continue;
                        const auto existing = constants.find(name);
                        if (existing != constants.end() &&
                            existing->second.second != item->nodeId) {
                            constants.erase(existing);
                            poisonedConstants.insert(name);
                            continue;
                        }
                        constants[name] = {*value, item->nodeId};
                    }
                }
                break;
            }
            case NodeKind::ClassDeclaration: {
                // The walk does not descend class bodies; walk member
                // bodies manually (the CallSiteScan pattern above) so a
                // receiver write inside a method is still recorded.
                for (const auto& member :
                     static_cast<const ClassDeclaration&>(node).members) {
                    if (!member) continue;
                    switch (member->kind) {
                        case NodeKind::MethodDeclaration: {
                            const auto& m =
                                static_cast<const MethodDeclaration&>(*member);
                            if (m.body) walk(*m.body);
                            break;
                        }
                        case NodeKind::ConstructorDeclaration: {
                            const auto& m = static_cast<
                                const ConstructorDeclaration&>(*member);
                            if (m.body) walk(*m.body);
                            break;
                        }
                        case NodeKind::AccessorDeclaration: {
                            const auto& m = static_cast<
                                const AccessorDeclaration&>(*member);
                            if (m.body) walk(*m.body);
                            break;
                        }
                        case NodeKind::PropertyDeclaration: {
                            const auto& m = static_cast<
                                const PropertyDeclaration&>(*member);
                            if (m.initializer) walk(*m.initializer);
                            break;
                        }
                        case NodeKind::StaticBlock: {
                            const auto& m =
                                static_cast<const StaticBlock&>(*member);
                            if (m.body) walk(*m.body);
                            break;
                        }
                        default:
                            break;
                    }
                }
                break;
            }
            case NodeKind::WhileStatement:
                loops.push_back(static_cast<const WhileStatement*>(&node));
                break;
            case NodeKind::ArrayPattern:
            case NodeKind::ObjectPattern: {
                ExactReceiverIndexScan indexScan(sema_, receiverBinding_);
                indexScan.walk(node);
                if (indexScan.found) ok = false;
                break;
            }
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement: {
                const Node* left =
                    node.kind == NodeKind::ForOfStatement
                        ? static_cast<const ForOfStatement&>(node).left.get()
                        : static_cast<const ForInStatement&>(node).left.get();
                if (left != nullptr &&
                    (left->kind == NodeKind::ArrayPattern ||
                     left->kind == NodeKind::ObjectPattern)) {
                    ExactReceiverIndexScan indexScan(sema_, receiverBinding_);
                    indexScan.walk(*left);
                    if (indexScan.found) ok = false;
                } else if (left != nullptr &&
                           (left->kind == NodeKind::IndexExpr ||
                            left->kind == NodeKind::MemberExpr) &&
                           resolvesToReceiver(exactRootIdentifier(
                               static_cast<const Expr*>(left)))) {
                    ok = false;
                }
                break;
            }
            case NodeKind::AssignmentExpr: {
                const auto& assignment =
                    static_cast<const AssignmentExpr&>(node);
                const Expr* target = assignment.target.get();
                if (target == nullptr) {
                    ok = false;
                    break;
                }
                if (target->kind == NodeKind::ArrayPattern ||
                    target->kind == NodeKind::ObjectPattern) {
                    ExactReceiverIndexScan indexScan(sema_, receiverBinding_);
                    indexScan.walk(*target);
                    if (indexScan.found) ok = false;
                    break;
                }
                if (target->kind == NodeKind::IndexExpr) {
                    const auto& index =
                        static_cast<const IndexExpr&>(*target);
                    if (resolvesToReceiver(identifier(index.object.get()))) {
                        if (assignment.op != AssignOp::Assign ||
                            index.optional || !assignment.value) {
                            ok = false;
                        } else {
                            writes.push_back(assignment.value.get());
                        }
                    } else if (resolvesToReceiver(
                                   exactRootIdentifier(target))) {
                        ok = false;
                    }
                    break;
                }
                if (target->kind == NodeKind::MemberExpr &&
                    resolvesToReceiver(exactRootIdentifier(target))) {
                    ok = false;
                }
                break;
            }
            case NodeKind::UpdateExpr: {
                const auto& update = static_cast<const UpdateExpr&>(node);
                const Expr* operand = update.operand.get();
                if (operand != nullptr &&
                    (operand->kind == NodeKind::IndexExpr ||
                     operand->kind == NodeKind::MemberExpr) &&
                    resolvesToReceiver(exactRootIdentifier(operand))) {
                    ok = false;
                }
                break;
            }
            case NodeKind::CallExpr: {
                const auto& call = static_cast<const CallExpr&>(node);
                if (!call.callee ||
                    call.callee->kind != NodeKind::MemberExpr) {
                    break;
                }
                const auto& member =
                    static_cast<const MemberExpr&>(*call.callee);
                const Identifier* object = identifier(member.object.get());
                if (!resolvesToReceiver(object)) break;
                if (call.optional || member.optional) {
                    ok = false;
                    break;
                }
                if (member.property == "push") {
                    allowedIds.insert(object->nodeId);
                    for (const ExprPtr& argument : call.arguments) {
                        if (!argument ||
                            argument->kind == NodeKind::SpreadElement) {
                            ok = false;
                        } else {
                            writes.push_back(argument.get());
                        }
                    }
                } else if (member.property == "fill") {
                    allowedIds.insert(object->nodeId);
                    if (call.arguments.empty() ||
                        !call.arguments.front() ||
                        call.arguments.front()->kind ==
                            NodeKind::SpreadElement) {
                        ok = false;
                    } else {
                        writes.push_back(call.arguments.front().get());
                    }
                } else {
                    ok = false;
                }
                break;
            }
            case NodeKind::UnaryExpr: {
                const auto& unary = static_cast<const UnaryExpr&>(node);
                if (unary.op == UnaryOp::Delete) {
                    ExactReceiverIndexScan indexScan(sema_, receiverBinding_);
                    indexScan.walk(node);
                    if (indexScan.found) ok = false;
                }
                break;
            }
            case NodeKind::IndexExpr: {
                const auto& index = static_cast<const IndexExpr&>(node);
                const Identifier* object = identifier(index.object.get());
                if (resolvesToReceiver(object)) {
                    if (index.optional) ok = false;
                    else allowedIds.insert(object->nodeId);
                }
                break;
            }
            case NodeKind::MemberExpr: {
                const auto& member = static_cast<const MemberExpr&>(node);
                const Identifier* object = identifier(member.object.get());
                if (resolvesToReceiver(object) &&
                    member.property == "length" && !member.optional) {
                    allowedIds.insert(object->nodeId);
                }
                break;
            }
            default:
                break;
        }
        return false;
    }

    void readIdentifier(const Identifier& id) override {
        if (resolvesToReceiver(&id) && allowedIds.count(id.nodeId) == 0) {
            ok = false;
        }
    }

    void writeIdentifier(const Identifier& id) override {
        if (resolvesToReceiver(&id)) ok = false;
    }

    void boundDeclarator(const VariableDeclarator& declaration) override {
        declarators[declaration.nodeId] = &declaration;
    }

private:
    bool resolvesToReceiver(const Identifier* id) const {
        if (id == nullptr) return false;
        const auto binding = exactResolvedBinding(sema_, id->nodeId);
        return binding && *binding == receiverBinding_;
    }

    const SemaResult& sema_;
    std::uint32_t receiverBinding_;
};

// Per-while-loop context for induction evaluation: the counter may range
// over [0, bound) at a write lexically inside the body only when the body
// cannot move it outside that range -- no other counter write than a unit
// increment, no counter-rooted member/index write, no counter argument to
// any call (a `ref` callee could write it), no nested loop, closure, class
// or pattern target, and no nested frame at all (a closure capturing the
// counter executes after the loop). Receiver writes of the recorded shapes
// are collected by value node id.
class ExactLoopContextScan final : public detail::StructuralWalk {
public:
    ExactLoopContextScan(const SemaResult& sema,
                         std::uint32_t receiverBinding,
                         std::uint32_t counterBinding)
        : sema_(sema),
          receiverBinding_(receiverBinding),
          counterBinding_(counterBinding) {}

    bool violation = false;
    std::unordered_set<std::uint32_t> writeValueIds;

protected:
    bool onNode(const Node& node) override {
        switch (node.kind) {
            case NodeKind::WhileStatement:
            case NodeKind::DoWhileStatement:
            case NodeKind::ForStatement:
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement:
            case NodeKind::ArrowFunction:
            case NodeKind::FunctionDeclaration:
            case NodeKind::ClassDeclaration:
            case NodeKind::ArrayPattern:
            case NodeKind::ObjectPattern:
                violation = true;
                break;
            case NodeKind::UnaryExpr:
                if (static_cast<const UnaryExpr&>(node).op ==
                    UnaryOp::Delete) {
                    violation = true;
                }
                break;
            case NodeKind::AssignmentExpr: {
                const auto& assignment =
                    static_cast<const AssignmentExpr&>(node);
                const Expr* target = assignment.target.get();
                if (target == nullptr) {
                    violation = true;
                    break;
                }
                const Identifier* targetId = identifier(target);
                const auto targetBinding =
                    targetId ? exactResolvedBinding(sema_, targetId->nodeId)
                             : std::nullopt;
                if (targetBinding &&
                    *targetBinding == counterBinding_) {
                    bool increment = false;
                    if (assignment.op == AssignOp::Add &&
                        numberIs(assignment.value.get(), 1.0)) {
                        increment = true;
                    } else if (assignment.op == AssignOp::Assign &&
                               assignment.value &&
                               assignment.value->kind ==
                                   NodeKind::BinaryExpr) {
                        const auto& add = static_cast<const BinaryExpr&>(
                            *assignment.value);
                        const Identifier* left =
                            identifier(add.left.get());
                        const auto leftBinding =
                            left ? exactResolvedBinding(sema_, left->nodeId)
                                 : std::nullopt;
                        increment = add.op == BinaryOp::Add && leftBinding &&
                                    *leftBinding == counterBinding_ &&
                                    numberIs(add.right.get(), 1.0);
                    }
                    if (increment) {
                        allowedCounterWrites_.insert(targetId->nodeId);
                    } else {
                        violation = true;
                    }
                    break;
                }
                const Identifier* root = exactRootIdentifier(target);
                const auto rootBinding =
                    root ? exactResolvedBinding(sema_, root->nodeId)
                         : std::nullopt;
                if (rootBinding && *rootBinding == counterBinding_) {
                    violation = true;
                    break;
                }
                if (target->kind == NodeKind::IndexExpr) {
                    const auto& index =
                        static_cast<const IndexExpr&>(*target);
                    const Identifier* object =
                        identifier(index.object.get());
                    const auto objectBinding =
                        object ? exactResolvedBinding(sema_, object->nodeId)
                               : std::nullopt;
                    if (objectBinding &&
                        *objectBinding == receiverBinding_) {
                        if (assignment.op == AssignOp::Assign &&
                            !index.optional && assignment.value) {
                            writeValueIds.insert(
                                assignment.value->nodeId);
                        } else {
                            violation = true;
                        }
                    }
                }
                break;
            }
            case NodeKind::UpdateExpr: {
                const auto& update = static_cast<const UpdateExpr&>(node);
                const Expr* operand = update.operand.get();
                const Identifier* operandId = identifier(operand);
                const auto operandBinding =
                    operandId
                        ? exactResolvedBinding(sema_, operandId->nodeId)
                        : std::nullopt;
                if (operandBinding &&
                    *operandBinding == counterBinding_) {
                    if (update.op == UpdateOp::Increment) {
                        allowedCounterWrites_.insert(operandId->nodeId);
                    } else {
                        violation = true;
                    }
                    break;
                }
                const Identifier* root = exactRootIdentifier(operand);
                const auto rootBinding =
                    root ? exactResolvedBinding(sema_, root->nodeId)
                         : std::nullopt;
                if (rootBinding &&
                    (*rootBinding == counterBinding_ ||
                     *rootBinding == receiverBinding_)) {
                    violation = true;
                }
                break;
            }
            case NodeKind::CallExpr: {
                const auto& call = static_cast<const CallExpr&>(node);
                for (const ExprPtr& argument : call.arguments) {
                    const Expr* unwrapped =
                        argument &&
                                argument->kind == NodeKind::SpreadElement
                            ? static_cast<const SpreadElement&>(*argument)
                                  .argument.get()
                            : argument.get();
                    const Identifier* argumentId = identifier(unwrapped);
                    const auto argumentBinding =
                        argumentId
                            ? exactResolvedBinding(sema_, argumentId->nodeId)
                            : std::nullopt;
                    if (argumentBinding &&
                        *argumentBinding == counterBinding_) {
                        violation = true;
                    }
                }
                if (!call.callee ||
                    call.callee->kind != NodeKind::MemberExpr) {
                    break;
                }
                const auto& member =
                    static_cast<const MemberExpr&>(*call.callee);
                const Identifier* object = identifier(member.object.get());
                const auto objectBinding =
                    object ? exactResolvedBinding(sema_, object->nodeId)
                           : std::nullopt;
                if (!objectBinding ||
                    *objectBinding != receiverBinding_) {
                    break;
                }
                if (call.optional || member.optional) {
                    violation = true;
                    break;
                }
                if (member.property == "push") {
                    for (const ExprPtr& argument : call.arguments) {
                        if (!argument ||
                            argument->kind == NodeKind::SpreadElement) {
                            violation = true;
                        } else {
                            writeValueIds.insert(argument->nodeId);
                        }
                    }
                } else if (member.property == "fill") {
                    if (!call.arguments.empty() &&
                        call.arguments.front() &&
                        call.arguments.front()->kind !=
                            NodeKind::SpreadElement) {
                        writeValueIds.insert(
                            call.arguments.front()->nodeId);
                    } else {
                        violation = true;
                    }
                } else {
                    violation = true;
                }
                break;
            }
            default:
                break;
        }
        return false;
    }

    void writeIdentifier(const Identifier& id) override {
        const auto binding = exactResolvedBinding(sema_, id.nodeId);
        if (binding && *binding == counterBinding_ &&
            allowedCounterWrites_.count(id.nodeId) == 0) {
            violation = true;
        }
    }

    void enterFrame(const Node&, const ParamList*) override {
        violation = true;
    }
    void leaveFrame() override {}

private:
    const SemaResult& sema_;
    std::uint32_t receiverBinding_;
    std::uint32_t counterBinding_;
    std::unordered_set<std::uint32_t> allowedCounterWrites_;
};

// --- Wrapper-local range evaluation for embedding-style fills --------------
// exactexpressionRange above is shared with the DataView exact-reduction
// proof (proveExactArrayFill) and is deliberately type-blind: its signature
// carries no sema, so it cannot distinguish native integer division
// (truncating, checked::div) from Number division (real), nor a builtin
// `parseTo<f64>` conversion from a user function of the same name. Widening
// it would widen the DataView proof by the same amount, so the rules below
// live here instead, used only by proveExactF64ArrayReduction as a fallback
// after the shared evaluator fails. Fail-closed throughout: any shape not
// listed returns std::nullopt and the wrapper keeps today's rejection.

bool exactParseToBuiltinShape(const SemaResult& sema, const CallExpr& call,
                              bool shadowed) {
    if (shadowed || call.optional || !call.callee ||
        call.callee->kind != NodeKind::Identifier ||
        call.typeArgs.size() != 1 || !call.typeArgs.front() ||
        call.arguments.size() != 1 || !call.arguments.front() ||
        call.arguments.front()->kind == NodeKind::SpreadElement) {
        return false;
    }
    const auto& id = static_cast<const Identifier&>(*call.callee);
    // The builtin callee is unbound; a resolved callee is a user binding
    // (the same test parallel_safety's exactIntegerConversion applies).
    return id.name == "parseTo" &&
           sema.resolvedBindings.count(id.nodeId) == 0;
}

// True when any binding in the unit shadows the `parseTo` builtin. The
// per-call resolvedBindings test above is the primary guard; this scan is
// the belt for declaration forms sema may not record at a given call site
// (imports, parameters, pattern bindings).
class ExactParseToShadowScan final : public detail::StructuralWalk {
public:
    bool shadowed = false;

protected:
    bool onNode(const Node& node) override {
        switch (node.kind) {
            case NodeKind::FunctionDeclaration:
                if (static_cast<const FunctionDeclaration&>(node).name ==
                    "parseTo") {
                    shadowed = true;
                }
                break;
            case NodeKind::ClassDeclaration:
                if (static_cast<const ClassDeclaration&>(node).name ==
                    "parseTo") {
                    shadowed = true;
                }
                break;
            case NodeKind::Parameter: {
                const auto& param = static_cast<const Parameter&>(node);
                if (param.name &&
                    param.name->kind == NodeKind::Identifier &&
                    static_cast<const Identifier&>(*param.name).name ==
                        "parseTo") {
                    shadowed = true;
                }
                break;
            }
            case NodeKind::ImportDeclaration: {
                const auto& import =
                    static_cast<const ImportDeclaration&>(node);
                if (import.defaultBinding == "parseTo" ||
                    import.namespaceBinding == "parseTo" ||
                    import.alias == "parseTo") {
                    shadowed = true;
                }
                for (const auto& specifier : import.specifiers) {
                    if (specifier && specifier->local == "parseTo") {
                        shadowed = true;
                    }
                }
                break;
            }
            default:
                break;
        }
        return false;
    }

    void bindNames(const std::vector<std::string>& names, bool) override {
        for (const std::string& name : names) {
            if (name == "parseTo") shadowed = true;
        }
    }

    void boundDeclarator(const VariableDeclarator& declaration) override {
        if (declaration.id &&
            declaration.id->kind == NodeKind::Identifier &&
            static_cast<const Identifier&>(*declaration.id).name ==
                "parseTo") {
            shadowed = true;
        }
    }
};

// Type-aware twin of exactexpressionRange for the wrapper only. It mirrors
// the shared Add/Subtract/Multiply interval rules and adds:
//   * Divide by a proven singleton positive integer, only when the sema
//     result type is a native integer (so the emitter's truncating
//     checked::div semantics apply, never real division);
//   * Modulo with a proven singleton positive integer divisor for a
//     dividend of either sign (truncating remainder: magnitude < divisor,
//     sign of the dividend -- the hull is sound for both the native
//     checked::mod and the Number fmod spellings);
//   * `parseTo<f64>(x)` of an integer-valued proven range (the builtin
//     conversion is exact on values with |v| * 2^0 <= 2^53, call.cpp);
//   * identifiers by resolved binding: the loop induction binding, numeric
//     const bindings, and `variableRanges` -- ranges for ordinary variables
//     proven separately by the wrapper (see ExactBindingWriteScan below).
class ExactLocalRangeEvaluator final {
public:
    ExactLocalRangeEvaluator(
        const SemaResult& sema, long double inductionMaximum,
        std::uint32_t inductionBinding,
        const std::unordered_map<std::string, double>& constantValues,
        const std::unordered_map<std::string, std::uint32_t>& constantBindings,
        const std::unordered_map<std::uint32_t, ExactRange>& variableRanges,
        bool parseToShadowed)
        : sema_(sema),
          inductionMaximum_(inductionMaximum),
          inductionBinding_(inductionBinding),
          constantValues_(constantValues),
          constantBindings_(constantBindings),
          variableRanges_(variableRanges),
          parseToShadowed_(parseToShadowed) {}

    std::optional<ExactRange> evaluate(const Expr& expression) {
        return rangeOf(expression);
    }

private:
    static bool singletonPositiveInteger(const ExactRange& range) {
        return range.fractionalBits == 0 &&
               range.minimum == range.maximum && range.minimum > 0.0L &&
               std::trunc(range.minimum) == range.minimum &&
               exactAtRange(range);
    }

    std::optional<ExactRange> rangeOf(const Expr& expression) {
        if (expression.kind == NodeKind::NumberLiteral) {
            const double value =
                static_cast<const NumberLiteral&>(expression).value;
            const auto bits = exactFractionalBits(value);
            if (!bits) return std::nullopt;
            return ExactRange{value, value, *bits};
        }
        if (expression.kind == NodeKind::Identifier) {
            const auto& id = static_cast<const Identifier&>(expression);
            const auto binding = exactResolvedBinding(sema_, id.nodeId);
            if (!binding) return std::nullopt;
            if (inductionBinding_ != 0 &&
                *binding == inductionBinding_) {
                return ExactRange{0.0L, inductionMaximum_, 0};
            }
            const auto variable = variableRanges_.find(*binding);
            if (variable != variableRanges_.end()) {
                if (!exactAtRange(variable->second)) return std::nullopt;
                return variable->second;
            }
            const auto constant = constantBindings_.find(id.name);
            if (constant != constantBindings_.end() &&
                constant->second == *binding) {
                const auto value = constantValues_.find(id.name);
                if (value == constantValues_.end()) return std::nullopt;
                const auto bits = exactFractionalBits(value->second);
                if (!bits) return std::nullopt;
                return ExactRange{value->second, value->second, *bits};
            }
            return std::nullopt;
        }
        if (expression.kind == NodeKind::CallExpr) {
            const auto& call = static_cast<const CallExpr&>(expression);
            if (!exactParseToBuiltinShape(sema_, call, parseToShadowed_)) {
                return std::nullopt;
            }
            const Type* targetType = sema_.typeOf(call.nodeId);
            if (targetType == nullptr) return std::nullopt;
            const Type target = targetType->literalBaseType();
            if (target.kind != TypeKind::Native || target.name != "f64") {
                return std::nullopt;
            }
            const auto argument = rangeOf(*call.arguments.front());
            if (!argument || argument->fractionalBits != 0 ||
                !exactAtRange(*argument)) {
                return std::nullopt;
            }
            return argument;
        }
        if (expression.kind != NodeKind::BinaryExpr) return std::nullopt;
        const auto& binary = static_cast<const BinaryExpr&>(expression);
        if (!binary.left || !binary.right) return std::nullopt;
        const auto left = rangeOf(*binary.left);
        const auto right = rangeOf(*binary.right);
        if (!left || !right) return std::nullopt;
        ExactRange result;
        if (binary.op == BinaryOp::Add) {
            result.minimum = left->minimum + right->minimum;
            result.maximum = left->maximum + right->maximum;
            result.fractionalBits =
                std::max(left->fractionalBits, right->fractionalBits);
        } else if (binary.op == BinaryOp::Subtract) {
            result.minimum = left->minimum - right->maximum;
            result.maximum = left->maximum - right->minimum;
            result.fractionalBits =
                std::max(left->fractionalBits, right->fractionalBits);
        } else if (binary.op == BinaryOp::Multiply) {
            const long double products[] = {
                left->minimum * right->minimum,
                left->minimum * right->maximum,
                left->maximum * right->minimum,
                left->maximum * right->maximum};
            result.minimum =
                *std::min_element(std::begin(products), std::end(products));
            result.maximum =
                *std::max_element(std::begin(products), std::end(products));
            result.fractionalBits =
                left->fractionalBits + right->fractionalBits;
        } else if (binary.op == BinaryOp::Divide) {
            // Integer division only. The sema result type distinguishes it
            // from real Number division (the shared evaluator cannot), so
            // a missing/non-native-integer result type rejects. Truncating
            // division by a positive divisor is monotone, and both sides
            // are exact integers (frac 0, |v| <= 2^53 by exactAtRange at
            // every node), so int64 division computes the endpoints
            // exactly.
            const Type* resultType = sema_.typeOf(expression.nodeId);
            if (resultType == nullptr) return std::nullopt;
            const Type resultBase = resultType->literalBaseType();
            if (resultBase.kind != TypeKind::Native ||
                !isNativeInteger(resultBase)) {
                return std::nullopt;
            }
            if (left->fractionalBits != 0 ||
                std::trunc(left->minimum) != left->minimum ||
                std::trunc(left->maximum) != left->maximum ||
                !singletonPositiveInteger(*right)) {
                return std::nullopt;
            }
            const long long divisor =
                static_cast<long long>(right->minimum);
            result.minimum = static_cast<long double>(
                static_cast<long long>(left->minimum) / divisor);
            result.maximum = static_cast<long double>(
                static_cast<long long>(left->maximum) / divisor);
            result.fractionalBits = 0;
        } else if (binary.op == BinaryOp::Modulo &&
                   left->fractionalBits == 0 &&
                   singletonPositiveInteger(*right)) {
            const long double divisor = right->minimum;
            if (left->minimum >= 0.0L) {
                result.minimum = 0.0L;
                result.maximum =
                    std::min(left->maximum, divisor - 1.0L);
            } else {
                result.minimum =
                    std::max(left->minimum, -(divisor - 1.0L));
                result.maximum =
                    std::min(left->maximum, divisor - 1.0L);
                if (result.minimum > result.maximum) {
                    // Divisor 1 with a strictly negative dividend: the
                    // true remainder is 0, outside this hull; reject
                    // rather than clamp.
                    return std::nullopt;
                }
            }
            result.fractionalBits = 0;
        } else {
            return std::nullopt;
        }
        if (!exactAtRange(result)) return std::nullopt;
        return result;
    }

    const SemaResult& sema_;
    long double inductionMaximum_;
    std::uint32_t inductionBinding_;
    const std::unordered_map<std::string, double>& constantValues_;
    const std::unordered_map<std::string, std::uint32_t>& constantBindings_;
    const std::unordered_map<std::uint32_t, ExactRange>& variableRanges_;
    bool parseToShadowed_;
};

// Collects the resolved bindings of every identifier in a subtree (writes
// count too: the walk's default writeIdentifier forwards to readIdentifier).
// Used to find which variables a fill value transitively depends on.
class ExactIdentifierBindingScan final : public detail::StructuralWalk {
public:
    explicit ExactIdentifierBindingScan(const SemaResult& sema) : sema_(sema) {}

    std::vector<std::uint32_t> bindings;

protected:
    void readIdentifier(const Identifier& id) override {
        if (const auto binding = exactResolvedBinding(sema_, id.nodeId)) {
            bindings.push_back(*binding);
        }
    }

private:
    const SemaResult& sema_;
};

// Every write to one binding in the whole unit, for the variable-range
// lemmas in the wrapper. A write is accounted only as the declarator
// initializer or a plain `=` assignment to the bare identifier; anything
// else -- a compound/update write, a member/index/pattern write rooted at
// the binding, a for-of/for-in head, passing the bare binding to any call
// except the builtin `parseTo` (a `ref` parameter could write it), calling
// it or using it as a method receiver, or any occurrence inside a nested
// function/arrow/class (captures execute outside this scan's ordering) --
// marks the binding unaccounted and no lemma is attempted for it.
struct ExactBindingWrites {
    bool unaccounted = false;
    bool hasInit = false;
    const Expr* init = nullptr;
    std::vector<const Expr*> assignValues;
};

class ExactBindingWriteScan final : public detail::StructuralWalk {
public:
    ExactBindingWriteScan(const SemaResult& sema, std::uint32_t binding,
                          bool parseToShadowed)
        : sema_(sema), binding_(binding), parseToShadowed_(parseToShadowed) {}

    ExactBindingWrites writes;

protected:
    bool onNode(const Node& node) override {
        switch (node.kind) {
            case NodeKind::AssignmentExpr: {
                const auto& assignment =
                    static_cast<const AssignmentExpr&>(node);
                const Expr* target = assignment.target.get();
                if (target != nullptr &&
                    target->kind == NodeKind::Identifier) {
                    if (resolvesToBinding(
                            static_cast<const Identifier*>(target))) {
                        if (assignment.op == AssignOp::Assign &&
                            assignment.value) {
                            writes.assignValues.push_back(
                                assignment.value.get());
                        } else {
                            writes.unaccounted = true;
                        }
                    }
                    break;
                }
                if (target != nullptr &&
                    (target->kind == NodeKind::ArrayPattern ||
                     target->kind == NodeKind::ObjectPattern)) {
                    const std::unordered_set<std::uint32_t> trackedSet{
                        binding_};
                    TrackedIdentifierScan tracked(sema_, trackedSet);
                    tracked.walk(*target);
                    if (!tracked.identifiers.empty()) {
                        writes.unaccounted = true;
                    }
                    break;
                }
                if (resolvesToBinding(exactRootIdentifier(target))) {
                    writes.unaccounted = true;
                }
                break;
            }
            case NodeKind::UpdateExpr: {
                const auto& update = static_cast<const UpdateExpr&>(node);
                const Expr* operand = update.operand.get();
                if (resolvesToBinding(identifier(operand)) ||
                    resolvesToBinding(exactRootIdentifier(operand))) {
                    writes.unaccounted = true;
                }
                break;
            }
            case NodeKind::CallExpr: {
                const auto& call = static_cast<const CallExpr&>(node);
                if (resolvesToBinding(identifier(call.callee.get()))) {
                    writes.unaccounted = true;
                }
                if (call.callee &&
                    call.callee->kind == NodeKind::MemberExpr &&
                    resolvesToBinding(
                        exactRootIdentifier(call.callee.get()))) {
                    writes.unaccounted = true;
                }
                for (const ExprPtr& argument : call.arguments) {
                    const Expr* unwrapped =
                        argument &&
                                argument->kind ==
                                    NodeKind::SpreadElement
                            ? static_cast<const SpreadElement&>(*argument)
                                  .argument.get()
                            : argument.get();
                    if (resolvesToBinding(identifier(unwrapped)) &&
                        !exactParseToBuiltinShape(sema_, call,
                                                  parseToShadowed_)) {
                        writes.unaccounted = true;
                    }
                }
                break;
            }
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement: {
                const Node* left =
                    node.kind == NodeKind::ForOfStatement
                        ? static_cast<const ForOfStatement&>(node)
                              .left.get()
                        : static_cast<const ForInStatement&>(node)
                              .left.get();
                if (left != nullptr) {
                    const std::unordered_set<std::uint32_t> trackedSet{
                        binding_};
                    TrackedIdentifierScan tracked(sema_, trackedSet);
                    tracked.walk(*left);
                    if (!tracked.identifiers.empty()) {
                        writes.unaccounted = true;
                    }
                }
                break;
            }
            case NodeKind::ArrowFunction:
            case NodeKind::FunctionDeclaration: {
                const std::unordered_set<std::uint32_t> trackedSet{binding_};
                TrackedIdentifierScan tracked(sema_, trackedSet);
                tracked.walk(node);
                if (!tracked.identifiers.empty()) {
                    writes.unaccounted = true;
                }
                break;
            }
            case NodeKind::ClassDeclaration:
                // The walk does not descend class bodies, so a write
                // inside a method would be missed; fail closed.
                writes.unaccounted = true;
                break;
            default:
                break;
        }
        return false;
    }

    void boundDeclarator(const VariableDeclarator& declaration) override {
        if (declaration.nodeId != binding_) return;
        writes.init = declaration.init.get();
        writes.hasInit = writes.init != nullptr;
        if (!declaration.id ||
            declaration.id->kind != NodeKind::Identifier) {
            writes.unaccounted = true;
        }
    }

private:
    bool resolvesToBinding(const Identifier* id) const {
        if (id == nullptr) return false;
        const auto binding = exactResolvedBinding(sema_, id->nodeId);
        return binding && *binding == binding_;
    }

    const SemaResult& sema_;
    std::uint32_t binding_;
    bool parseToShadowed_;
};

}  // namespace

void Generator::analyzeDataViewLoops(const Program& program) {
    fastDataViewReads_.clear();
    fastDataViewLoops_.clear();
    fastTypedArrayLoops_.clear();
    fastTypedArrayWriteSites_.clear();
    activeFastTypedArrays_.clear();
    activeFastDataViews_.clear();
    std::unordered_set<std::uint32_t> fixedDataViews;
    std::unordered_set<std::uint32_t> exportedBindings;
    std::unordered_map<std::uint32_t, std::uint32_t> dataViewSources;
    std::unordered_set<std::string> zeroIndices;
    std::unordered_map<std::string, double> constants;
    IdentifierWrites writes(sema_);
    ArrayUseScan arrayUses(sema_);
    ArrayIndexWriteScan arrayWrites(sema_);
    DataViewUseScan dataViewUses(sema_);
    for (const StmtPtr& statement : program.body) {
        if (statement) {
            writes.walk(*statement);
            arrayUses.walk(*statement);
            arrayWrites.walk(*statement);
            dataViewUses.walk(*statement);
        }
        if (statement && statement->kind == NodeKind::ExportDeclaration) {
            const auto& exported = static_cast<const ExportDeclaration&>(*statement);
            if (exported.declaration &&
                exported.declaration->kind == NodeKind::VariableDeclaration) {
                const auto& declaration = static_cast<const VariableDeclaration&>(
                    *exported.declaration);
                for (const VariableDeclaratorPtr& binding : declaration.declarations) {
                    if (binding) exportedBindings.insert(binding->nodeId);
                }
            }
        }
    }

    for (const StmtPtr& statement : program.body) {
        if (!statement || statement->kind != NodeKind::VariableDeclaration) continue;
        const auto& declaration = static_cast<const VariableDeclaration&>(*statement);
        for (const auto& item : declaration.declarations) {
            if (!item || !item->id || item->id->kind != NodeKind::Identifier || !item->init) continue;
            if (item->init->kind != NodeKind::NewExpr) continue;
            const auto& dv = static_cast<const NewExpr&>(*item->init);
            if (!identifier(dv.callee.get()) ||
                static_cast<const Identifier&>(*dv.callee).name != "DataView" ||
                dv.arguments.empty() || !dv.arguments[0] ||
                dv.arguments[0]->kind != NodeKind::MemberExpr) continue;
            const auto& buffer = static_cast<const MemberExpr&>(*dv.arguments[0]);
            const Type* sourceType = buffer.object ? sema_.typeOf(buffer.object->nodeId) : nullptr;
            const detail::CppInfo sourceInfo = sourceType
                ? detail::classify(*sourceType) : detail::CppInfo{};
            if (buffer.property == "buffer" &&
                sourceInfo.shape == detail::Shape::TypedArray) {
                const Identifier* source = identifier(buffer.object.get());
                const auto resolvedSource = source
                    ? sema_.resolvedBindings.find(source->nodeId)
                    : sema_.resolvedBindings.end();
                if (source && resolvedSource != sema_.resolvedBindings.end() &&
                    exportedBindings.count(item->nodeId) == 0 &&
                    !writes.bindings.count(item->nodeId) &&
                    hasStableTypedArrayBacking(program, resolvedSource->second,
                                               exportedBindings, writes,
                                               arrayUses, sema_)) {
                    fixedDataViews.insert(item->nodeId);
                    dataViewSources[item->nodeId] = resolvedSource->second;
                }
            }
        }
    }

    std::unordered_map<std::uint32_t, ExactRange> exactArrayContents;

    const auto analyzeList = [&](const StmtList& statements, auto&& self,
                                 std::unordered_set<std::string>& zero,
                                 std::unordered_map<std::string, double>& numbers) -> void {
        for (const StmtPtr& statement : statements) {
            if (!statement) continue;
            if (statement->kind == NodeKind::VariableDeclaration) {
                const auto& declaration = static_cast<const VariableDeclaration&>(*statement);
                for (const auto& item : declaration.declarations) {
                    if (!item || !item->id || item->id->kind != NodeKind::Identifier || !item->init) continue;
                    const std::string name = static_cast<const Identifier&>(*item->id).name;
                    if (item->init->kind == NodeKind::NumberLiteral) {
                        const double value = static_cast<const NumberLiteral&>(*item->init).value;
                        if (declaration.kind == VarKind::Const) numbers[name] = value;
                        if (value == 0.0) zero.insert(name);
                        else zero.erase(name);
                    } else {
                        zero.erase(name);
                    }
                }
                continue;
            }
            if (statement->kind == NodeKind::expressionstatement) {
                const auto& es = static_cast<const expressionstatement&>(*statement);
                if (es.expression && es.expression->kind == NodeKind::AssignmentExpr) {
                    const auto& assignment = static_cast<const AssignmentExpr&>(*es.expression);
                    const Identifier* target = identifier(assignment.target.get());
                    if (target && assignment.op == AssignOp::Assign && numberIs(assignment.value.get(), 0.0)) {
                        zero.insert(target->name);
                    } else if (target) {
                        zero.erase(target->name);
                    }
                }
                continue;
            }
            if (statement->kind == NodeKind::BlockStatement) {
                const auto& block = static_cast<const BlockStatement&>(*statement);
                self(block.body, self, zero, numbers);
                continue;
            }
            if (statement->kind != NodeKind::WhileStatement) continue;

            const auto& loop = static_cast<const WhileStatement&>(*statement);
            const Identifier* index = loop.condition && loop.condition->kind == NodeKind::BinaryExpr
                ? identifier(static_cast<const BinaryExpr&>(*loop.condition).left.get()) : nullptr;
            if (index) {
                for (const auto& source : dataViewSources) {
                    const std::uint32_t sourceBinding = source.second;
                    if (exportedBindings.count(sourceBinding) != 0) continue;
                    const VariableDeclarator* arrayDecl =
                        findDeclarator(program, sourceBinding);
                    if (!arrayDecl || !arrayDecl->init ||
                        arrayDecl->init->kind != NodeKind::NewExpr) continue;
                    const auto& allocation = static_cast<const NewExpr&>(*arrayDecl->init);
                    const Identifier* constructor = identifier(allocation.callee.get());
                    const detail::FamilyClass* family = constructor
                        ? detail::familyClass(constructor->name) : nullptr;
                    if (!family || family->tag[0] == '\0' ||
                        allocation.arguments.size() != 1 ||
                        !identifier(allocation.arguments.front().get())) continue;
                    const std::string& lengthName = static_cast<const Identifier&>(
                        *allocation.arguments.front()).name;
                    const auto length = numbers.find(lengthName);
                    if (length == numbers.end()) continue;
                    const Identifier* arrayName = arrayDecl->id
                        ? identifier(arrayDecl->id.get()) : nullptr;
                    if (!arrayName) continue;
                    const IndexExpr* fillTarget = nullptr;
                    const auto exact = proveExactArrayFill(
                        loop, arrayName->name, index->name, zero, numbers, sema_,
                        arrayWrites, arrayUses, sourceBinding, &fillTarget);
                    if (!exact || !fillTarget) continue;
                    const double rangeLength = length->second;
                    const auto* condition = static_cast<const BinaryExpr*>(
                        loop.condition.get());
                    const Identifier* loopBound = identifier(condition->right.get());
                    if (!loopBound || !numbers.count(loopBound->name) ||
                        numbers.at(loopBound->name) != rangeLength) continue;
                    FastTypedArrayWrite write{
                        sourceBinding, arrayName->name, fillTarget->index.get(),
                        static_cast<std::size_t>(family->bytes), family->tag};
                    FastTypedArrayLoop& fastLoop = fastTypedArrayLoops_[loop.nodeId];
                    fastLoop.bound = condition->right.get();
                    fastLoop.writes.push_back(write);
                    fastTypedArrayWriteSites_[fillTarget->nodeId] = write;
                    const bool exactStoredValues =
                        constructor->name == "Float64Array" ||
                        (constructor->name == "Uint8Array" &&
                         exact->fractionalBits == 0 &&
                         exact->minimum >= 0.0L && exact->maximum <= 255.0L);
                    if (exactStoredValues) {
                        exactArrayContents[sourceBinding] = *exact;
                    }
                }
                ProvenLoop proof;
                if (proveDataViewLoop(loop, index->name, zero, numbers, sema_, proof)) {
                    const Identifier* viewUse = identifier(proof.callee->object.get());
                    const auto viewBinding = viewUse
                        ? sema_.resolvedBindings.find(viewUse->nodeId)
                        : sema_.resolvedBindings.end();
                    if (viewUse && viewBinding != sema_.resolvedBindings.end() &&
                        fixedDataViews.count(viewBinding->second) != 0) {
                        const auto viewReads = dataViewUses.reads.find(viewBinding->second);
                        const auto viewCalls = dataViewUses.calls.find(viewBinding->second);
                        const bool isolatedRead =
                            viewReads != dataViewUses.reads.end() &&
                            viewReads->second.size() == 1 &&
                            viewReads->second.count(viewUse->nodeId) != 0 &&
                            viewCalls != dataViewUses.calls.end() &&
                            viewCalls->second.size() == 1 &&
                            viewCalls->second.front() == proof.read;
                        if (isolatedRead) {
                            bool exactReduction = false;
                            const auto sourceBinding =
                                dataViewSources.find(viewBinding->second);
                            if (sourceBinding != dataViewSources.end()) {
                                const VariableDeclarator* sourceDecl =
                                    findDeclarator(program, sourceBinding->second);
                                const auto* allocation = sourceDecl && sourceDecl->init &&
                                    sourceDecl->init->kind == NodeKind::NewExpr
                                    ? static_cast<const NewExpr*>(sourceDecl->init.get())
                                    : nullptr;
                                const Identifier* sourceType = allocation
                                    ? identifier(allocation->callee.get()) : nullptr;
                                const bool matchingType = sourceType &&
                                    ((proof.float64 && sourceType->name == "Float64Array") ||
                                     (!proof.float64 && sourceType->name == "Uint8Array"));
                                const auto values = exactArrayContents.find(
                                    sourceBinding->second);
                                const auto boundName = identifier(proof.bound);
                                if (matchingType && values != exactArrayContents.end() &&
                                    boundName && numbers.count(boundName->name)) {
                                    const long double count =
                                        numbers.at(boundName->name);
                                    const long double maxValue = std::max(
                                        std::fabs(values->second.minimum),
                                        std::fabs(values->second.maximum));
                                    const long double units = std::ldexp(
                                        count * maxValue,
                                        static_cast<int>(values->second.fractionalBits));
                                    exactReduction =
                                        std::isfinite(static_cast<double>(units)) &&
                                        units <= 9007199254740992.0L;
                                }
                            }
                            fastDataViewLoops_[loop.nodeId] = {
                                proof.receiver, proof.bound, proof.width,
                                exactReduction};
                            fastDataViewReads_[proof.read->nodeId] = {
                                loop.nodeId, proof.receiver, proof.offset,
                                proof.width, proof.float64};
                        }
                    }
                }
                // A while may change its induction variable regardless of
                // whether the fast-path proof succeeds.
                zero.erase(index->name);
            }
            if (loop.body && loop.body->kind == NodeKind::BlockStatement) {
                auto nestedZero = zero;
                auto nestedNumbers = numbers;
                const auto& block = static_cast<const BlockStatement&>(*loop.body);
                self(block.body, self, nestedZero, nestedNumbers);
            }
        }
    };
    analyzeList(program.body, analyzeList, zeroIndices, constants);
}

// -----------------------------------------------------------------------------
// DP rolling-rows plans (#30): a flat `H x W` numeric table declared `[]`,
// zero-filled by a `while (z < H * W) push(0)` loop directly after the
// declaration, driven by one outer/inner nest whose only candidate sites
// are `row * W + col` with row `outer` (written) or `outer - 1` (read;
// current-row reads only at `col == inner - 1` before the current-row
// write on their path), plus post-reads of row `bound - 1`. The whole
// proof is fail-closed: the whole-binding use scan below classifies every
// use of the candidate in the unit (init push, nest sites, post-reads) and
// rejects anything else - alias, call argument, return, capture (a use in
// another frame), export, `.length`, any other method, spread, for-of, or
// a compound/update write - before the plan is recorded. Nest v1 admits
// no calls at all (the dp-algorithms nest has none), no break/continue/
// return/throw, and no loop below the inner one.
// -----------------------------------------------------------------------------

namespace {

std::optional<std::uint32_t> rollingBindingOf(const SemaResult& sema,
                                              std::uint32_t nodeId) {
    const auto found = sema.resolvedBindings.find(nodeId);
    if (found == sema.resolvedBindings.end()) return std::nullopt;
    return found->second;
}

const Identifier* rollingIdentifier(const Expr* e) {
    return e != nullptr && e->kind == NodeKind::Identifier
        ? &static_cast<const Identifier&>(*e)
        : nullptr;
}

std::optional<std::int64_t> rollingLitInt(const Expr* e) {
    if (e == nullptr) return std::nullopt;
    double value = 0.0;
    if (e->kind == NodeKind::NumberLiteral) {
        value = static_cast<const NumberLiteral&>(*e).value;
    } else if (e->kind == NodeKind::UnaryExpr) {
        const auto& unary = static_cast<const UnaryExpr&>(*e);
        if (unary.op != UnaryOp::Negate || unary.operand == nullptr ||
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

// Local constant environment: `collectNumericConstants` only sees
// top-level const declarators, so block-local widths (`const WA = 701`
// inside a phase block) need this whole-unit evaluator. Single-purpose:
// literal/identifier/+-* expressions over const declarators, values kept
// inside +-4e12 so the int64 arithmetic below cannot overflow.
class RollingConstEnv final : public detail::StructuralWalk {
public:
    explicit RollingConstEnv(const SemaResult& sema) : sema_(sema) {}

    std::unordered_map<std::uint32_t, const VariableDeclarator*> byBinding;
    std::unordered_map<std::uint32_t, VarKind> kindByBinding;
    // Unit-wide write accounting owned by analyzeRollingRows (RollingWriteScan
    // is defined below): eval only trusts const bindings never written
    // anywhere in the unit - a mutable `let` read through its initializer
    // would go stale before the loop runs.
    const std::unordered_set<std::uint32_t>* writtenBindings = nullptr;
    const std::unordered_set<std::string>* writtenNames = nullptr;

    void collect(const Program& program) {
        for (const StmtPtr& statement : program.body) {
            if (statement) walk(*statement);
        }
    }

    bool eval(const Expr* e, std::int64_t& out, int depth = 0) const {
        if (e == nullptr || depth > 8) return false;
        if (const auto lit = rollingLitInt(e)) {
            out = *lit;
            return true;
        }
        if (e->kind == NodeKind::Identifier) {
            const auto binding =
                rollingBindingOf(sema_, e->nodeId);
            if (!binding) return false;
            const auto kind = kindByBinding.find(*binding);
            if (kind == kindByBinding.end() || kind->second != VarKind::Const) {
                return false;
            }
            if (writtenBindings != nullptr &&
                writtenBindings->count(*binding) != 0) {
                return false;
            }
            if (writtenNames != nullptr &&
                writtenNames->count(
                    static_cast<const Identifier&>(*e).name) != 0) {
                return false;
            }
            const auto decl = byBinding.find(*binding);
            if (decl == byBinding.end() || decl->second == nullptr ||
                !decl->second->init) {
                return false;
            }
            return eval(decl->second->init.get(), out, depth + 1);
        }
        if (e->kind != NodeKind::BinaryExpr) return false;
        const auto& binary = static_cast<const BinaryExpr&>(*e);
        if (binary.op != BinaryOp::Add && binary.op != BinaryOp::Subtract &&
            binary.op != BinaryOp::Multiply) {
            return false;
        }
        std::int64_t left = 0;
        std::int64_t right = 0;
        if (!eval(binary.left.get(), left, depth + 1) ||
            !eval(binary.right.get(), right, depth + 1)) {
            return false;
        }
        const std::int64_t lim = 4000000000000LL;
        if (binary.op == BinaryOp::Multiply) {
            if (left != 0 && (right > lim / (left < 0 ? -left : left) ||
                              right < -lim / (left < 0 ? -left : left))) {
                return false;
            }
            out = left * right;
        } else {
            if (left > lim || left < -lim || right > lim || right < -lim) {
                return false;
            }
            out = binary.op == BinaryOp::Add ? left + right : left - right;
        }
        return out <= lim && out >= -lim;
    }

protected:
    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::VariableDeclaration) {
            const auto& declaration =
                static_cast<const VariableDeclaration&>(node);
            for (const VariableDeclaratorPtr& item :
                 declaration.declarations) {
                if (!item) continue;
                byBinding[item->nodeId] = item.get();
                kindByBinding[item->nodeId] = declaration.kind;
            }
        }
        return false;
    }

private:
    const SemaResult& sema_;
};

// Interval range proof for expression values (rolling-rows invariant
// obligation): known=false means "unproven". Only the lower bound ever
// gates anything; the upper bound exists so +/-/* composition stays
// sound. Caps at 2^62; overflow of the interval arithmetic itself is
// unknown, never a wrap.
struct NonNegRange {
    bool known = false;
    std::int64_t lo = 0;
    std::int64_t hi = 0;
};

inline bool nativeIntRangeOf(const Type& t, std::int64_t& lo,
                             std::int64_t& hi) {
    if (t.kind != TypeKind::Native) return false;
    const std::string& n = t.name;
    const std::int64_t cap = std::int64_t{1} << 62;
    if (n == "u8") { lo = 0; hi = 255; }
    else if (n == "u16") { lo = 0; hi = 65535; }
    else if (n == "u32") { lo = 0; hi = 4294967295LL; }
    else if (n == "u64" || n == "usize") { lo = 0; hi = cap; }
    else if (n == "i8") { lo = -128; hi = 127; }
    else if (n == "i16") { lo = -32768; hi = 32767; }
    else if (n == "i32") { lo = -2147483648LL; hi = 2147483647LL; }
    else if (n == "i64" || n == "isize") { lo = -cap; hi = cap; }
    else return false;
    return true;
}

NonNegRange evalNonNegRange(const Expr* e, const SemaResult& sema,
                            const RollingConstEnv& constEnv,
                            bool parseToShadowed, int depth) {
    NonNegRange out;
    if (e == nullptr || depth > 8) return out;
    const std::int64_t cap = std::int64_t{1} << 62;
    switch (e->kind) {
        case NodeKind::NumberLiteral: {
            const double v = static_cast<const NumberLiteral&>(*e).value;
            if (!std::isfinite(v) || v > 9.3e18 || v < -9.3e18) return out;
            const double fl = std::floor(v);
            const double ce = std::ceil(v);
            if (fl < -static_cast<double>(cap) || ce > static_cast<double>(cap)) {
                return out;
            }
            out.known = true;
            out.lo = static_cast<std::int64_t>(fl);
            out.hi = static_cast<std::int64_t>(ce);
            return out;
        }
        case NodeKind::BoolLiteral:
            out.known = true;
            out.lo = out.hi = static_cast<const BoolLiteral&>(*e).value ? 1 : 0;
            return out;
        case NodeKind::Identifier: {
            std::int64_t v = 0;
            if (constEnv.eval(e, v)) {
                out.known = true;
                out.lo = out.hi = v;
                return out;
            }
            const Type* t = sema.typeOf(e->nodeId);
            if (t != nullptr) {
                std::int64_t lo = 0, hi = 0;
                if (nativeIntRangeOf(t->literalBaseType(), lo, hi) &&
                    lo >= 0) {
                    out.known = true;
                    out.lo = lo;
                    out.hi = hi;
                }
            }
            return out;
        }
        case NodeKind::MemberExpr: {
            const auto& m = static_cast<const MemberExpr&>(*e);
            if (!m.optional && m.property == "length") {
                out.known = true;
                out.lo = 0;
                out.hi = cap;
            }
            return out;
        }
        case NodeKind::UnaryExpr: {
            const auto& u = static_cast<const UnaryExpr&>(*e);
            if (u.op != UnaryOp::Negate && u.op != UnaryOp::Plus) return out;
            const NonNegRange inner =
                evalNonNegRange(u.operand.get(), sema, constEnv,
                                parseToShadowed, depth + 1);
            if (!inner.known) return out;
            out.known = true;
            if (u.op == UnaryOp::Negate) {
                out.lo = -inner.hi;
                out.hi = -inner.lo;
            } else {
                out.lo = inner.lo;
                out.hi = inner.hi;
            }
            return out;
        }
        case NodeKind::BinaryExpr: {
            const auto& b = static_cast<const BinaryExpr&>(*e);
            const NonNegRange x =
                evalNonNegRange(b.left.get(), sema, constEnv,
                                parseToShadowed, depth + 1);
            if (b.op == BinaryOp::Modulo) {
                std::int64_t k = 0;
                if (x.known && x.lo >= 0 &&
                    constEnv.eval(b.right.get(), k) && k > 0) {
                    out.known = true;
                    out.lo = 0;
                    out.hi = k - 1;
                }
                return out;
            }
            const NonNegRange y =
                evalNonNegRange(b.right.get(), sema, constEnv,
                                parseToShadowed, depth + 1);
            if (!x.known || !y.known) return out;
            const __int128 cap128 = static_cast<__int128>(cap);
            if (b.op == BinaryOp::Add) {
                const __int128 lo = static_cast<__int128>(x.lo) + y.lo;
                const __int128 hi = static_cast<__int128>(x.hi) + y.hi;
                if (lo < -cap128 || hi > cap128) return out;
                out.known = true;
                out.lo = static_cast<std::int64_t>(lo);
                out.hi = static_cast<std::int64_t>(hi);
            } else if (b.op == BinaryOp::Subtract) {
                const __int128 lo = static_cast<__int128>(x.lo) - y.hi;
                const __int128 hi = static_cast<__int128>(x.hi) - y.lo;
                if (lo < -cap128 || hi > cap128) return out;
                out.known = true;
                out.lo = static_cast<std::int64_t>(lo);
                out.hi = static_cast<std::int64_t>(hi);
            } else if (b.op == BinaryOp::Multiply) {
                const __int128 p[4] = {static_cast<__int128>(x.lo) * y.lo,
                                      static_cast<__int128>(x.lo) * y.hi,
                                      static_cast<__int128>(x.hi) * y.lo,
                                      static_cast<__int128>(x.hi) * y.hi};
                __int128 lo = p[0], hi = p[0];
                for (int i = 1; i < 4; ++i) {
                    if (p[i] < lo) lo = p[i];
                    if (p[i] > hi) hi = p[i];
                }
                if (lo < -cap128 || hi > cap128) return out;
                out.known = true;
                out.lo = static_cast<std::int64_t>(lo);
                out.hi = static_cast<std::int64_t>(hi);
            }
            return out;
        }
        case NodeKind::ConditionalExpr: {
            const auto& c = static_cast<const ConditionalExpr&>(*e);
            const NonNegRange a = evalNonNegRange(c.whenTrue.get(), sema,
                                                  constEnv, parseToShadowed,
                                                  depth + 1);
            const NonNegRange b = evalNonNegRange(c.whenFalse.get(), sema,
                                                  constEnv, parseToShadowed,
                                                  depth + 1);
            if (a.known && b.known) {
                out.known = true;
                out.lo = a.lo < b.lo ? a.lo : b.lo;
                out.hi = a.hi > b.hi ? a.hi : b.hi;
            }
            return out;
        }
        case NodeKind::CallExpr: {
            // parseTo<T>(e): landed values lie in arg-range intersected
            // with the target range (out-of-range throws, never lands).
            if (parseToShadowed) return out;
            const auto& call = static_cast<const CallExpr&>(*e);
            if (call.optional || !call.callee ||
                call.callee->kind != NodeKind::Identifier ||
                static_cast<const Identifier&>(*call.callee).name !=
                    "parseTo" ||
                call.arguments.size() != 1 || !call.arguments.front()) {
                return out;
            }
            NonNegRange inner = evalNonNegRange(call.arguments.front().get(),
                                                sema, constEnv,
                                                parseToShadowed, depth + 1);
            if (!inner.known) return out;
            const Type* target = sema.typeOf(e->nodeId);
            if (target == nullptr) return out;
            std::int64_t lo = 0, hi = 0;
            if (!nativeIntRangeOf(target->literalBaseType(), lo, hi)) {
                return inner;  // float target: range passes through
            }
            out.known = true;
            out.lo = inner.lo > lo ? inner.lo : lo;
            out.hi = inner.hi < hi ? inner.hi : hi;
            if (out.lo > out.hi) out.known = false;
            return out;
        }
        default:
            return out;
    }
}

// Whole-unit classification for one array binding: every element write
// must carry a provably non-negative value, and every other use must be
// a plain read (index read, length, index-read declarator). Anything
// else -- other methods, element updates, rebinding the handle, whole
// array escapes (call arguments, returns, aliases) -- rejects.
class ArrayElementRangeScan final : public detail::StructuralWalk {
public:
    ArrayElementRangeScan(
        const SemaResult& sema, std::uint32_t binding, std::string name,
        const std::function<bool(const Expr&)>& nonNegative)
        : sema_(sema),
          binding_(binding),
          name_(std::move(name)),
          nonNegative_(nonNegative) {}

    bool ok = true;

protected:
    std::optional<std::uint32_t> bindingOf(const Identifier& id) const {
        if (const auto b = sema_.resolvedBindings.find(id.nodeId);
            b != sema_.resolvedBindings.end()) {
            return b->second;
        }
        if (id.name == name_) return binding_;  // unrecorded write target
        return std::nullopt;
    }

    bool onNode(const Node& node) override {
        if (!ok) return true;
        switch (node.kind) {
            case NodeKind::CallExpr: {
                const auto& call = static_cast<const CallExpr&>(node);
                for (const auto& arg : call.arguments) {
                    if (arg && arg->kind == NodeKind::Identifier &&
                        bindingOf(static_cast<const Identifier&>(*arg)) ==
                            binding_) {
                        ok = false;
                        return true;
                    }
                }
                if (call.callee &&
                    call.callee->kind == NodeKind::MemberExpr) {
                    const auto& m =
                        static_cast<const MemberExpr&>(*call.callee);
                    if (m.object &&
                        m.object->kind == NodeKind::Identifier &&
                        bindingOf(static_cast<const Identifier&>(*m.object)) ==
                            binding_) {
                        const bool isPush =
                            !m.optional && m.property == "push" &&
                            call.arguments.size() == 1 &&
                            call.arguments.front() &&
                            nonNegative_(*call.arguments.front());
                        if (!isPush) ok = false;
                        return !ok;
                    }
                }
                break;
            }
            case NodeKind::AssignmentExpr: {
                const auto& a = static_cast<const AssignmentExpr&>(node);
                if (a.target && a.target->kind == NodeKind::IndexExpr) {
                    const auto& ix =
                        static_cast<const IndexExpr&>(*a.target);
                    if (ix.object &&
                        ix.object->kind == NodeKind::Identifier &&
                        bindingOf(static_cast<const Identifier&>(*ix.object)) ==
                            binding_) {
                        if (a.op != AssignOp::Assign || !a.value ||
                            !nonNegative_(*a.value)) {
                            ok = false;
                        }
                        return !ok;
                    }
                }
                if (a.target && a.target->kind == NodeKind::MemberExpr) {
                    const auto& m =
                        static_cast<const MemberExpr&>(*a.target);
                    if (m.object &&
                        m.object->kind == NodeKind::Identifier &&
                        bindingOf(static_cast<const Identifier&>(*m.object)) ==
                            binding_) {
                        ok = false;
                        return true;
                    }
                }
                break;
            }
            case NodeKind::UpdateExpr: {
                const auto& u = static_cast<const UpdateExpr&>(node);
                if (u.operand &&
                    u.operand->kind == NodeKind::IndexExpr) {
                    const auto& ix =
                        static_cast<const IndexExpr&>(*u.operand);
                    if (ix.object &&
                        ix.object->kind == NodeKind::Identifier &&
                        bindingOf(static_cast<const Identifier&>(*ix.object)) ==
                            binding_) {
                        ok = false;
                        return true;
                    }
                }
                break;
            }
            case NodeKind::VariableDeclarator: {
                const auto& d =
                    static_cast<const VariableDeclarator&>(node);
                if (d.init && d.init->kind == NodeKind::Identifier &&
                    bindingOf(static_cast<const Identifier&>(*d.init)) ==
                        binding_) {
                    ok = false;
                    return true;
                }
                break;
            }
            case NodeKind::ReturnStatement: {
                const auto& r = static_cast<const ReturnStatement&>(node);
                if (r.argument && r.argument->kind == NodeKind::Identifier &&
                    bindingOf(static_cast<const Identifier&>(*r.argument)) ==
                        binding_) {
                    ok = false;
                    return true;
                }
                break;
            }
            case NodeKind::UnaryExpr: {
                const auto& u = static_cast<const UnaryExpr&>(node);
                if (u.op == UnaryOp::Delete && u.operand &&
                    u.operand->kind == NodeKind::IndexExpr) {
                    const auto& ix =
                        static_cast<const IndexExpr&>(*u.operand);
                    if (ix.object &&
                        ix.object->kind == NodeKind::Identifier &&
                        bindingOf(static_cast<const Identifier&>(*ix.object)) ==
                            binding_) {
                        ok = false;
                        return true;
                    }
                }
                break;
            }
            default:
                break;
        }
        return false;
    }

    void writeIdentifier(const Identifier& id) override {
        if (bindingOf(id) == binding_) ok = false;  // handle rebinding
    }

private:
    const SemaResult& sema_;
    std::uint32_t binding_;
    std::string name_;
    const std::function<bool(const Expr&)> nonNegative_;
};

// True when every element that can ever land in `arrayBinding` is
// provably >= 0: literal-initializer elements (or an empty literal) plus
// a whole-unit classification of every write (pushes and plain element
// assignments with provably non-negative values; reads unrestricted).
bool arrayElementsNonNegative(const Program& program, const SemaResult& sema,
                              const RollingConstEnv& constEnv,
                              std::uint32_t arrayBinding,
                              const std::string& arrayName,
                              bool parseToShadowed) {
    const auto declIt = constEnv.byBinding.find(arrayBinding);
    if (declIt == constEnv.byBinding.end() || declIt->second == nullptr ||
        declIt->second->init == nullptr ||
        declIt->second->init->kind != NodeKind::ArrayLiteral) {
        return false;
    }
    const auto nonNegative = [&](const Expr& e) {
        const NonNegRange r =
            evalNonNegRange(&e, sema, constEnv, parseToShadowed, 0);
        return r.known && r.lo >= 0;
    };
    for (const auto& el :
         static_cast<const ArrayLiteral&>(*declIt->second->init).elements) {
        if (!el || el->kind == NodeKind::SpreadElement || !nonNegative(*el)) {
            return false;
        }
    }
    ArrayElementRangeScan scan(sema, arrayBinding, arrayName, nonNegative);
    for (const StmtPtr& stmt : program.body) {
        if (stmt) scan.walk(*stmt);
    }
    return scan.ok;
}

// Every binding written in a subtree (assignment/update identifier
// targets and declarator bindings), by sema binding id.
class RollingWriteScan final : public detail::StructuralWalk {
public:
    explicit RollingWriteScan(const SemaResult& sema) : sema_(sema) {}

    std::unordered_set<std::uint32_t> written;
    // Assignment/update identifier targets only (declarators excluded):
    // the W-unwritten check must not count W's own declaration.
    std::unordered_set<std::uint32_t> assignedWritten;
    std::unordered_map<std::uint32_t, std::uint32_t> targetIdByBinding;
    // Sema publishes no binding for write targets (snapshot scans fall
    // back to the name, fail-closed): unresolved writes are kept by
    // name and by target node so queries stay exact for the shapes
    // that matter and over-approximate only toward rejection.
    std::unordered_set<std::string> writtenNames;
    std::unordered_set<std::string> assignedWrittenNames;
    std::unordered_map<std::string, std::uint32_t> targetIdByName;

    bool writesBinding(std::uint32_t binding, const std::string& name) const {
        return written.count(binding) != 0 ||
               writtenNames.count(name) != 0;
    }
    bool assignsBinding(std::uint32_t binding,
                        const std::string& name) const {
        return assignedWritten.count(binding) != 0 ||
               assignedWrittenNames.count(name) != 0;
    }

    void run(const Node& node) { walk(node); }

protected:
    void writeIdentifier(const Identifier& id) override {
        record(id);
    }

    void boundDeclarator(const VariableDeclarator& declaration) override {
        written.insert(declaration.nodeId);
        targetIdByBinding[declaration.nodeId] = declaration.nodeId;
    }

    bool onNode(const Node& node) override {
        const Expr* target = nullptr;
        if (node.kind == NodeKind::AssignmentExpr) {
            target = static_cast<const AssignmentExpr&>(node).target.get();
        } else if (node.kind == NodeKind::UpdateExpr) {
            target = static_cast<const UpdateExpr&>(node).operand.get();
        }
        if (target != nullptr &&
            target->kind == NodeKind::Identifier) {
            record(static_cast<const Identifier&>(*target));
        }
        return false;
    }

private:
    void record(const Identifier& id) {
        if (const auto binding = rollingBindingOf(sema_, id.nodeId)) {
            written.insert(*binding);
            assignedWritten.insert(*binding);
            targetIdByBinding[*binding] = id.nodeId;
        } else {
            writtenNames.insert(id.name);
            assignedWrittenNames.insert(id.name);
            targetIdByName[id.name] = id.nodeId;
        }
    }

    const SemaResult& sema_;
};

// Candidate index/member/call events and plain identifier reads/writes in
// a subtree, frame-tagged like EscapeScan (enterFrame ++).
class RollingUseScan final : public detail::StructuralWalk {
public:
    RollingUseScan(const SemaResult& sema, std::uint32_t binding,
                   std::string candidateName)
        : sema_(sema), binding_(binding),
          candidateName_(std::move(candidateName)) {}

    struct ReadUse {
        std::uint32_t idNode = 0;
        int frame = 0;
    };
    struct IndexUse {
        std::uint32_t indexNode = 0;
        std::uint32_t receiverId = 0;
        int frame = 0;
    };
    struct MemberUse {
        std::uint32_t memberNode = 0;
        std::uint32_t receiverId = 0;
        int frame = 0;
    };
    struct CallUse {
        std::uint32_t callNode = 0;
        std::uint32_t memberNode = 0;
    };

    std::vector<ReadUse> reads;
    std::vector<std::uint32_t> writeIdNodes;
    std::vector<IndexUse> indexUses;
    std::vector<std::uint32_t> indexWriteNodes;
    std::vector<MemberUse> memberUses;
    std::vector<CallUse> callUses;

protected:
    bool onNode(const Node& node) override {
        switch (node.kind) {
            case NodeKind::IndexExpr: {
                const auto& index = static_cast<const IndexExpr&>(node);
                if (const Identifier* id = rollingIdentifier(
                        index.object.get());
                    id != nullptr && isCandidate(*id)) {
                    indexUses.push_back({index.nodeId, id->nodeId, frame_});
                }
                break;
            }
            case NodeKind::MemberExpr: {
                const auto& member = static_cast<const MemberExpr&>(node);
                if (const Identifier* id = rollingIdentifier(
                        member.object.get());
                    id != nullptr && isCandidate(*id)) {
                    memberUses.push_back(
                        {member.nodeId, id->nodeId, frame_});
                }
                break;
            }
            case NodeKind::CallExpr: {
                const auto& call = static_cast<const CallExpr&>(node);
                if (call.callee != nullptr &&
                    call.callee->kind == NodeKind::MemberExpr) {
                    const auto& member =
                        static_cast<const MemberExpr&>(*call.callee);
                    if (const Identifier* id = rollingIdentifier(
                            member.object.get());
                        id != nullptr && isCandidate(*id)) {
                        callUses.push_back({call.nodeId, member.nodeId});
                    }
                }
                break;
            }
            case NodeKind::AssignmentExpr: {
                const auto& assignment =
                    static_cast<const AssignmentExpr&>(node);
                if (assignment.target != nullptr &&
                    assignment.target->kind == NodeKind::IndexExpr) {
                    const auto& index =
                        static_cast<const IndexExpr&>(*assignment.target);
                    if (const Identifier* id = rollingIdentifier(
                            index.object.get());
                        id != nullptr && isCandidate(*id)) {
                        indexWriteNodes.push_back(index.nodeId);
                    }
                }
                break;
            }
            case NodeKind::UpdateExpr: {
                const auto& update = static_cast<const UpdateExpr&>(node);
                if (update.operand != nullptr &&
                    update.operand->kind == NodeKind::IndexExpr) {
                    const auto& index =
                        static_cast<const IndexExpr&>(*update.operand);
                    if (const Identifier* id = rollingIdentifier(
                            index.object.get());
                        id != nullptr && isCandidate(*id)) {
                        indexWriteNodes.push_back(index.nodeId);
                    }
                }
                break;
            }
            default:
                break;
        }
        return false;
    }

    void readIdentifier(const Identifier& id) override {
        if (isCandidate(id)) reads.push_back({id.nodeId, frame_});
    }

    void writeIdentifier(const Identifier& id) override {
        // Write targets carry no sema binding: an unresolved target
        // spelled like the candidate is a candidate write (reject).
        const auto binding = rollingBindingOf(sema_, id.nodeId);
        if ((binding.has_value() && *binding == binding_) ||
            (!binding.has_value() && id.name == candidateName_)) {
            writeIdNodes.push_back(id.nodeId);
        }
    }

    void enterFrame(const Node&, const ParamList*) override { ++frame_; }
    void leaveFrame() override { --frame_; }

private:
    bool isCandidate(const Identifier& id) const {
        const auto binding = rollingBindingOf(sema_, id.nodeId);
        return binding.has_value() && *binding == binding_;
    }

    const SemaResult& sema_;
    std::uint32_t binding_ = 0;
    std::string candidateName_;
    int frame_ = 0;
};

// Statement lists (blocks) in the unit, with each declarator's frame.
class RollingBlockScan final : public detail::StructuralWalk {
public:
    std::vector<const StmtList*> blocks;
    std::unordered_map<std::uint32_t, int> declFrame;

protected:
    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::BlockStatement) {
            blocks.push_back(
                &static_cast<const BlockStatement&>(node).body);
        }
        return false;
    }

    void boundDeclarator(const VariableDeclarator& declaration) override {
        declFrame[declaration.nodeId] = frame_;
    }

    void enterFrame(const Node&, const ParamList*) override { ++frame_; }
    void leaveFrame() override { --frame_; }

private:
    int frame_ = 0;
};

// Candidate index events inside one expression subtree, in preorder;
// assignment targets are recorded separately so statement-level writes
// can be ordered after their value reads.
struct RollingIndexEvent {
    const IndexExpr* expr = nullptr;
    std::uint32_t receiverId = 0;
};
class RollingIndexScan final : public detail::StructuralWalk {
public:
    RollingIndexScan(const SemaResult& sema, std::uint32_t binding)
        : sema_(sema), binding_(binding) {}

    std::vector<RollingIndexEvent> events;
    std::unordered_set<std::uint32_t> writeIndexNodes;
    bool sawCompoundWrite = false;

    void run(const Expr* e) {
        if (e != nullptr) walk(*e);
    }

protected:
    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::IndexExpr) {
            const auto& index = static_cast<const IndexExpr&>(node);
            if (const Identifier* id =
                    rollingIdentifier(index.object.get())) {
                const auto binding =
                    rollingBindingOf(sema_, id->nodeId);
                if (binding.has_value() && *binding == binding_) {
                    events.push_back({&index, id->nodeId});
                }
            }
        } else if (node.kind == NodeKind::AssignmentExpr) {
            const auto& assignment =
                static_cast<const AssignmentExpr&>(node);
            if (assignment.target != nullptr &&
                assignment.target->kind == NodeKind::IndexExpr &&
                assignment.target->nodeId != 0) {
                const auto& index =
                    static_cast<const IndexExpr&>(*assignment.target);
                if (const Identifier* id = rollingIdentifier(
                        index.object.get())) {
                    const auto binding =
                        rollingBindingOf(sema_, id->nodeId);
                    if (binding.has_value() && *binding == binding_) {
                        writeIndexNodes.insert(index.nodeId);
                        if (assignment.op != AssignOp::Assign) {
                            sawCompoundWrite = true;
                        }
                    }
                }
            }
        } else if (node.kind == NodeKind::UpdateExpr) {
            const auto& update = static_cast<const UpdateExpr&>(node);
            if (update.operand != nullptr &&
                update.operand->kind == NodeKind::IndexExpr) {
                const auto& index =
                    static_cast<const IndexExpr&>(*update.operand);
                if (const Identifier* id =
                        rollingIdentifier(index.object.get())) {
                    const auto binding =
                        rollingBindingOf(sema_, id->nodeId);
                    if (binding.has_value() && *binding == binding_) {
                        writeIndexNodes.insert(index.nodeId);
                        sawCompoundWrite = true;
                    }
                }
            }
        }
        return false;
    }

private:
    const SemaResult& sema_;
    std::uint32_t binding_ = 0;
};

struct RollingNestInfo {
    std::uint32_t outerBinding = 0;
    const Identifier* outerId = nullptr;
    std::uint32_t innerBinding = 0;
    std::int64_t innerInit = 0;
    std::uint32_t wBinding = 0;
    const Identifier* wId = nullptr;
    std::int64_t boundValue = 0;
    std::int64_t outerStart = 0;
    const WhileStatement* innerWhile = nullptr;
    std::unordered_set<std::uint32_t> nestIndexNodes;
    std::unordered_set<std::uint32_t> nestWriteNodes;
    std::unordered_set<std::uint32_t> nestReceiverIds;
};

bool rollingIsIncrement(const Expr* e, const SemaResult& sema,
                        std::uint32_t binding,
                        const std::string& bindingName) {
    if (e == nullptr || e->kind != NodeKind::AssignmentExpr) return false;
    const auto& assignment = static_cast<const AssignmentExpr&>(*e);
    if (assignment.op != AssignOp::Assign || !assignment.target ||
        !assignment.value) {
        return false;
    }
    // Write targets carry no sema binding (see RollingWriteScan): an
    // unresolved target spelled `bindingName` counts, fail-closed.
    const auto onBinding = [&sema, binding, &bindingName](
                               const Identifier* id) {
        if (id == nullptr) return false;
        const auto b = rollingBindingOf(sema, id->nodeId);
        return (b.has_value() && *b == binding) ||
               (!b.has_value() && id->name == bindingName);
    };
    const Identifier* target = rollingIdentifier(assignment.target.get());
    if (!onBinding(target)) return false;
    if (assignment.value->kind != NodeKind::BinaryExpr) return false;
    const auto& binary =
        static_cast<const BinaryExpr&>(*assignment.value);
    if (binary.op != BinaryOp::Add) return false;
    const Identifier* lhs = rollingIdentifier(binary.left.get());
    return onBinding(lhs) &&
           rollingLitInt(binary.right.get()).value_or(-1) == 1;
}

// The nearest preceding statement in `list` (before `beforeIdx`) that
// writes `binding`, or nullptr. Scans backwards statement by statement.
const Stmt* rollingLastWriteStmt(const StmtList& list, std::size_t beforeIdx,
                                 const SemaResult& sema,
                                 std::uint32_t binding,
                                 const std::string& bindingName) {
    for (std::size_t i = beforeIdx; i > 0; --i) {
        const Stmt* stmt = list[i - 1].get();
        if (stmt == nullptr) continue;
        RollingWriteScan scan(sema);
        scan.run(*stmt);
        if (scan.writesBinding(binding, bindingName)) return stmt;
    }
    return nullptr;
}

}  // namespace

void GeneratorState::analyzeRollingRows(const Program& program) {
    rollingPlans_.clear();
    rollingShrunkBindings_.clear();
    activeRollingPlans_.clear();

    RollingConstEnv constEnv(sema_);
    constEnv.collect(program);
    // Unit-wide write accounting for const-eval staleness: eval trusts
    // only const bindings never written anywhere (finding: mutable `let`
    // bounds/H/post columns went stale).
    RollingWriteScan unitWriteScan(sema_);
    for (const StmtPtr& statement : program.body) {
        if (statement) unitWriteScan.run(*statement);
    }
    constEnv.writtenBindings = &unitWriteScan.assignedWritten;
    constEnv.writtenNames = &unitWriteScan.assignedWrittenNames;
    // A user `parseTo` function would invalidate the interval proof's
    // parseTo case; any function-unit declaration of that name shadows.
    bool parseToShadowed = false;
    for (const auto& entry : sema_.functions) {
        if (entry.second.name == "parseTo") parseToShadowed = true;
    }

    RollingBlockScan blockScan;
    for (const StmtPtr& statement : program.body) {
        if (statement) blockScan.walk(*statement);
    }

    // Exported bindings (named exports by frame-0 name, declaration
    // exports by declarator id): any export rejects the candidate.
    std::unordered_set<std::uint32_t> exportedBindings;
    std::unordered_set<std::string> exportedNames;
    for (const StmtPtr& statement : program.body) {
        if (!statement ||
            statement->kind != NodeKind::ExportDeclaration) {
            continue;
        }
        const auto& exported =
            static_cast<const ExportDeclaration&>(*statement);
        for (const ExportSpecifierPtr& specifier : exported.specifiers) {
            if (specifier) exportedNames.insert(specifier->local);
        }
        if (exported.declaration != nullptr &&
            exported.declaration->kind ==
                NodeKind::VariableDeclaration) {
            const auto& declaration =
                static_cast<const VariableDeclaration&>(*exported.declaration);
            for (const VariableDeclaratorPtr& item :
                 declaration.declarations) {
                if (item) exportedBindings.insert(item->nodeId);
            }
        }
    }

    const auto numericElemArray = [this](const VariableDeclarator& decl) {
        const std::uint32_t keys[] = {decl.nodeId,
                                      decl.id ? decl.id->nodeId : 0,
                                      decl.init ? decl.init->nodeId : 0};
        for (const std::uint32_t key : keys) {
            if (key == 0) continue;
            const auto found = sema_.nodeTypes.find(key);
            if (found == sema_.nodeTypes.end()) continue;
            const Type& type = found->second;
            if (type.kind != TypeKind::Array || type.isUnion() ||
                type.isNullable() || type.parts.size() != 1) {
                return false;
            }
            const Type& elem = type.parts.front();
            return elem.kind == TypeKind::F64 ||
                   (elem.kind == TypeKind::Native &&
                    isNativeInteger(elem));
        }
        return false;
    };

    for (const StmtList* listPtr : blockScan.blocks) {
        const StmtList& list = *listPtr;
        for (std::size_t declIdx = 0; declIdx < list.size(); ++declIdx) {
            const Stmt* stmt = list[declIdx].get();
            if (stmt == nullptr ||
                stmt->kind != NodeKind::VariableDeclaration) {
                continue;
            }
            const auto& varDecl =
                static_cast<const VariableDeclaration&>(*stmt);
            for (const VariableDeclaratorPtr& declPtr :
                 varDecl.declarations) {
                if (!declPtr || !declPtr->id || !declPtr->init ||
                    declPtr->id->kind != NodeKind::Identifier ||
                    declPtr->init->kind != NodeKind::ArrayLiteral ||
                    !static_cast<const ArrayLiteral&>(*declPtr->init)
                         .elements.empty()) {
                    continue;
                }
                const VariableDeclarator& decl = *declPtr;
                const std::uint32_t candidate = decl.nodeId;
                if (narrowU8ArrayDecls_.count(candidate) != 0 ||
                    stackValueArrayDecls_.count(candidate) != 0 ||
                    exportedBindings.count(candidate) != 0 ||
                    constEnv.kindByBinding.count(candidate) == 0) {
                    continue;
                }
                {
                    const auto declFrame =
                        blockScan.declFrame.find(candidate);
                    if (declFrame == blockScan.declFrame.end()) continue;
                    if (declFrame->second == 0 &&
                        exportedNames.count(
                            static_cast<const Identifier&>(*decl.id)
                                .name) != 0) {
                        continue;
                    }
                }
                if (!numericElemArray(decl)) continue;

                // --- init push loop immediately after the declaration:
                // at most the counter's `let z = 0` between them. ---
                std::uint32_t zBinding = 0;
                std::string zName;
                std::size_t initIdx = list.size();
                bool initShape = true;
                for (std::size_t j = declIdx + 1; j < list.size(); ++j) {
                    const Stmt* next = list[j].get();
                    if (next == nullptr) {
                        initShape = false;
                        break;
                    }
                    if (next->kind == NodeKind::WhileStatement) {
                        initIdx = j;
                        break;
                    }
                    if (next->kind != NodeKind::VariableDeclaration ||
                        zBinding != 0) {
                        initShape = false;
                        break;
                    }
                    const auto& counterDecl =
                        static_cast<const VariableDeclaration&>(*next);
                    if (counterDecl.declarations.size() != 1 ||
                        !counterDecl.declarations.front() ||
                        !counterDecl.declarations.front()->id ||
                        counterDecl.declarations.front()->id->kind !=
                            NodeKind::Identifier ||
                        !counterDecl.declarations.front()->init ||
                        rollingLitInt(counterDecl.declarations.front()
                                          ->init.get())
                                .value_or(-1) != 0) {
                        initShape = false;
                        break;
                    }
                    zBinding =
                        counterDecl.declarations.front()->nodeId;
                    zName = static_cast<const Identifier&>(
                                *counterDecl.declarations.front()->id)
                                .name;
                }
                if (!initShape || zBinding == 0 ||
                    initIdx >= list.size()) {
                    continue;
                }
                const auto* initWhile =
                    static_cast<const WhileStatement*>(list[initIdx].get());
                std::uint32_t wBinding = 0;
                const Identifier* wId = nullptr;
                const Expr* initBoundExpr = nullptr;
                std::uint32_t pushMemberNode = 0;
                std::uint32_t pushCallNode = 0;
                std::uint32_t pushReceiverId = 0;
                bool initOk = false;
                {
                    const Expr* condition = initWhile->condition.get();
                    const Stmt* body = initWhile->body.get();
                    if (condition != nullptr &&
                        condition->kind == NodeKind::BinaryExpr &&
                        body != nullptr &&
                        body->kind == NodeKind::BlockStatement) {
                        const auto& cond =
                            static_cast<const BinaryExpr&>(*condition);
                        const Identifier* counterId =
                            rollingIdentifier(cond.left.get());
                        const auto counterBinding = counterId
                            ? rollingBindingOf(sema_, counterId->nodeId)
                            : std::nullopt;
                        if (cond.op == BinaryOp::LessThan &&
                            counterBinding.has_value() &&
                            *counterBinding == zBinding &&
                            cond.right != nullptr &&
                            cond.right->kind == NodeKind::BinaryExpr) {
                            const auto& bound =
                                static_cast<const BinaryExpr&>(*cond.right);
                            if (bound.op == BinaryOp::Multiply) {
                                // Either order: one side W, the other H.
                                const Expr* sides[2] = {bound.left.get(),
                                                        bound.right.get()};
                                for (int side = 0; side < 2 && !initOk;
                                     ++side) {
                                    const Identifier* maybeW =
                                        rollingIdentifier(sides[side]);
                                    const auto maybeWBinding = maybeW
                                        ? rollingBindingOf(
                                              sema_, maybeW->nodeId)
                                        : std::nullopt;
                                    if (!maybeWBinding) continue;
                                    const auto kind =
                                        constEnv.kindByBinding.find(
                                            *maybeWBinding);
                                    if (kind == constEnv.kindByBinding.end() ||
                                        kind->second != VarKind::Const) {
                                        continue;
                                    }
                                    std::int64_t wValue = 0;
                                    std::int64_t hValue = 0;
                                    if (!constEnv.eval(sides[side],
                                                       wValue) ||
                                        wValue < 1 ||
                                        !constEnv.eval(sides[1 - side],
                                                       hValue) ||
                                        hValue < 1) {
                                        continue;
                                    }
                                    // W must be unwritten unit-wide
                                    // (assignment targets only; its own
                                    // const declaration does not count).
                                    RollingWriteScan wWrites(sema_);
                                    for (const StmtPtr& top :
                                         program.body) {
                                        if (top) wWrites.run(*top);
                                    }
                                    if (wWrites.assignsBinding(
                                            *maybeWBinding,
                                            maybeW->name)) {
                                        continue;
                                    }
                                    wBinding = *maybeWBinding;
                                    wId = maybeW;
                                    initBoundExpr = cond.right.get();
                                    initOk = true;
                                }
                            }
                        }
                    }
                    if (initOk && body != nullptr) {
                        const auto& block =
                            static_cast<const BlockStatement&>(*body);
                        if (block.body.size() == 2 &&
                            block.body[0] != nullptr &&
                            block.body[0]->kind ==
                                NodeKind::expressionstatement &&
                            block.body[1] != nullptr &&
                            block.body[1]->kind ==
                                NodeKind::expressionstatement) {
                            const auto& pushStmt =
                                static_cast<const expressionstatement&>(
                                    *block.body[0]);
                            const auto& incStmt =
                                static_cast<const expressionstatement&>(
                                    *block.body[1]);
                            const Expr* callExpr =
                                pushStmt.expression.get();
                            if (callExpr != nullptr &&
                                callExpr->kind == NodeKind::CallExpr) {
                                const auto& call =
                                    static_cast<const CallExpr&>(*callExpr);
                                if (!call.optional &&
                                    call.callee != nullptr &&
                                    call.callee->kind ==
                                        NodeKind::MemberExpr &&
                                    call.arguments.size() == 1 &&
                                    call.arguments.front() != nullptr &&
                                    call.arguments.front()->kind ==
                                        NodeKind::NumberLiteral &&
                                    static_cast<const NumberLiteral&>(
                                        *call.arguments.front())
                                            .value == 0.0) {
                                    const auto& member =
                                        static_cast<const MemberExpr&>(
                                            *call.callee);
                                    const Identifier* receiver =
                                        rollingIdentifier(
                                            member.object.get());
                                    const auto receiverBinding = receiver
                                        ? rollingBindingOf(
                                              sema_, receiver->nodeId)
                                        : std::nullopt;
                                    if (!member.optional &&
                                        member.property == "push" &&
                                        receiverBinding.has_value() &&
                                        *receiverBinding == candidate) {
                                        pushMemberNode = member.nodeId;
                                        pushCallNode = call.nodeId;
                                        pushReceiverId = receiver->nodeId;
                                    }
                                }
                            }
                            if (pushMemberNode == 0 ||
                                !rollingIsIncrement(
                                    incStmt.expression.get(), sema_,
                                    zBinding, zName)) {
                                initOk = false;
                            }
                        } else {
                            initOk = false;
                        }
                    } else {
                        initOk = false;
                    }
                }
                if (!initOk) continue;

                // --- outer nest search: first later While in this block
                // whose nest proof passes. ---
                std::optional<RollingPlan> plan;
                for (std::size_t outerIdx = initIdx + 1;
                     outerIdx < list.size() && !plan.has_value();
                     ++outerIdx) {
                    const Stmt* outerStmt = list[outerIdx].get();
                    if (outerStmt == nullptr ||
                        outerStmt->kind != NodeKind::WhileStatement) {
                        continue;
                    }
                    const auto* outerWhile =
                        static_cast<const WhileStatement*>(outerStmt);
                    RollingNestInfo nest;
                    bool nestOk = true;
                    const Expr* oCond = outerWhile->condition.get();
                    const Identifier* outerId =
                        oCond != nullptr &&
                                oCond->kind == NodeKind::BinaryExpr
                            ? rollingIdentifier(
                                  static_cast<const BinaryExpr&>(*oCond)
                                      .left.get())
                            : nullptr;
                    const auto outerBinding = outerId
                        ? rollingBindingOf(sema_, outerId->nodeId)
                        : std::nullopt;
                    std::int64_t boundValue = 0;
                    if (oCond == nullptr ||
                        oCond->kind != NodeKind::BinaryExpr ||
                        !outerBinding.has_value()) {
                        continue;
                    }
                    {
                        const auto& cond =
                            static_cast<const BinaryExpr&>(*oCond);
                        if (cond.op != BinaryOp::LessThan ||
                            !constEnv.eval(cond.right.get(),
                                           boundValue) ||
                            boundValue < 1) {
                            continue;
                        }
                        // A single-identifier bound must be a const,
                        // unwritten binding (mirrors the W check): a
                        // `let` bound could change between the proof
                        // here and delivery. Literal/const-expr bounds
                        // are already pinned by the eval above.
                        if (const Identifier* boundId =
                                rollingIdentifier(cond.right.get())) {
                            const auto boundBinding = rollingBindingOf(
                                sema_, boundId->nodeId);
                            const auto boundKind =
                                boundBinding.has_value()
                                    ? constEnv.kindByBinding.find(
                                          *boundBinding)
                                    : constEnv.kindByBinding.end();
                            if (!boundBinding.has_value() ||
                                boundKind ==
                                    constEnv.kindByBinding.end() ||
                                boundKind->second != VarKind::Const) {
                                continue;
                            }
                            RollingWriteScan boundWrites(sema_);
                            for (const StmtPtr& top : program.body) {
                                if (top) boundWrites.run(*top);
                            }
                            if (boundWrites.assignsBinding(
                                    *boundBinding, boundId->name)) {
                                continue;
                            }
                        }
                    }
                    nest.outerBinding = *outerBinding;
                    nest.outerId = outerId;
                    nest.boundValue = boundValue;
                    nest.wBinding = wBinding;
                    nest.wId = wId;
                    // H (the init bound's other factor) must cover the
                    // outer bound: the table has only H rows, so
                    // boundValue rows must exist within it. A
                    // single-identifier H must be const and unwritten
                    // unit-wide, like W and the bound above.
                    {
                        const Expr* hExpr = nullptr;
                        if (initBoundExpr != nullptr &&
                            initBoundExpr->kind ==
                                NodeKind::BinaryExpr) {
                            const auto& initBound =
                                static_cast<const BinaryExpr&>(
                                    *initBoundExpr);
                            if (initBound.op == BinaryOp::Multiply) {
                                const Expr* hSides[2] = {
                                    initBound.left.get(),
                                    initBound.right.get()};
                                for (int side = 0; side < 2; ++side) {
                                    if (hSides[side] !=
                                        static_cast<const Expr*>(wId)) {
                                        hExpr = hSides[side];
                                    }
                                }
                            }
                        }
                        std::int64_t hValue = 0;
                        bool hOk = wId != nullptr && hExpr != nullptr &&
                                   constEnv.eval(hExpr, hValue) &&
                                   hValue >= boundValue;
                        if (hOk) {
                            if (const Identifier* hId =
                                    rollingIdentifier(hExpr)) {
                                const auto hBinding = rollingBindingOf(
                                    sema_, hId->nodeId);
                                const auto hKind =
                                    hBinding.has_value()
                                        ? constEnv.kindByBinding.find(
                                              *hBinding)
                                        : constEnv.kindByBinding.end();
                                if (!hBinding.has_value() ||
                                    hKind ==
                                        constEnv.kindByBinding.end() ||
                                    hKind->second != VarKind::Const) {
                                    hOk = false;
                                } else {
                                    RollingWriteScan hWrites(sema_);
                                    for (const StmtPtr& top :
                                         program.body) {
                                        if (top) hWrites.run(*top);
                                    }
                                    hOk = !hWrites.assignsBinding(
                                        *hBinding, hId->name);
                                }
                            }
                        }
                        if (!hOk) continue;
                    }
                    // Preceding assignment: nearest preceding write of
                    // the outer binding in this block is a literal >= 1.
                    {
                        const Stmt* prev = rollingLastWriteStmt(
                            list, outerIdx, sema_, *outerBinding,
                            outerId->name);
                        std::int64_t start = -1;
                        if (prev != nullptr &&
                            prev->kind ==
                                NodeKind::expressionstatement) {
                            const Expr* e =
                                static_cast<const expressionstatement&>(
                                    *prev)
                                    .expression.get();
                            if (e != nullptr &&
                                e->kind == NodeKind::AssignmentExpr) {
                                const auto& assign =
                                    static_cast<const AssignmentExpr&>(*e);
                                const Identifier* target =
                                    rollingIdentifier(
                                        assign.target.get());
                                const auto targetBinding = target
                                    ? rollingBindingOf(
                                          sema_, target->nodeId)
                                    : std::nullopt;
                                if (assign.op == AssignOp::Assign &&
                                    ((targetBinding.has_value() &&
                                      *targetBinding == *outerBinding) ||
                                     (!targetBinding.has_value() &&
                                      target != nullptr &&
                                      target->name == outerId->name))) {
                                    start = rollingLitInt(
                                                assign.value.get())
                                                .value_or(-1);
                                }
                            }
                        }
                        if (start < 1) continue;
                        nest.outerStart = start;
                    }
                    if (outerWhile->body == nullptr ||
                        outerWhile->body->kind !=
                            NodeKind::BlockStatement) {
                        continue;
                    }
                    const auto& outerBody =
                        static_cast<const BlockStatement&>(
                            *outerWhile->body);
                    if (outerBody.body.empty()) continue;
                    // Designated +1 increment must be the last statement
                    // and the sole outer write in the body.
                    {
                        const Stmt* last =
                            outerBody.body.back().get();
                        if (last == nullptr ||
                            last->kind !=
                                NodeKind::expressionstatement ||
                            !rollingIsIncrement(
                                static_cast<const expressionstatement&>(
                                    *last)
                                    .expression.get(),
                                sema_, *outerBinding, outerId->name)) {
                            continue;
                        }
                        const Identifier* incTarget = nullptr;
                        {
                            const Expr* e =
                                static_cast<const expressionstatement&>(
                                    *last)
                                    .expression.get();
                            const auto& assign =
                                static_cast<const AssignmentExpr&>(*e);
                            incTarget = rollingIdentifier(
                                assign.target.get());
                        }
                        if (incTarget == nullptr) continue;
                        // Sole outer write: count write targets on the
                        // binding (name fallback for unresolved write
                        // targets, as in RollingWriteScan).
                        struct OuterWriteCount final
                            : detail::StructuralWalk {
                            const SemaResult& sema;
                            std::uint32_t binding = 0;
                            std::string bindingName;
                            int count = 0;
                            std::uint32_t onlyNode = 0;
                            explicit OuterWriteCount(
                                const SemaResult& s)
                                : sema(s) {}
                            void writeIdentifier(
                                const Identifier& id) override {
                                const auto b = rollingBindingOf(
                                    sema, id.nodeId);
                                if ((b.has_value() && *b == binding) ||
                                    (!b.has_value() &&
                                     id.name == bindingName)) {
                                    ++count;
                                    onlyNode = id.nodeId;
                                }
                            }
                        };
                        OuterWriteCount counter(sema_);
                        counter.binding = *outerBinding;
                        counter.bindingName = outerId->name;
                        counter.walk(*outerWhile->body);
                        if (counter.count != 1 ||
                            counter.onlyNode != incTarget->nodeId) {
                            continue;
                        }
                    }
                    // Exactly one inner While, a direct outer-body
                    // statement; inner init is its nearest preceding
                    // write of the inner binding.
                    const WhileStatement* innerWhile = nullptr;
                    std::size_t innerIdx = outerBody.body.size();
                    for (std::size_t k = 0; k < outerBody.body.size();
                         ++k) {
                        const Stmt* innerStmt = outerBody.body[k].get();
                        if (innerStmt != nullptr &&
                            innerStmt->kind ==
                                NodeKind::WhileStatement) {
                            if (innerWhile != nullptr) {
                                nestOk = false;
                                break;
                            }
                            innerWhile =
                                static_cast<const WhileStatement*>(
                                    innerStmt);
                            innerIdx = k;
                        }
                    }
                    if (!nestOk || innerWhile == nullptr) continue;
                    {
                        struct LoopCount final : detail::StructuralWalk {
                            int whiles = 0;
                            bool onNode(const Node& node) override {
                                switch (node.kind) {
                                    case NodeKind::WhileStatement:
                                    case NodeKind::DoWhileStatement:
                                    case NodeKind::ForStatement:
                                    case NodeKind::ForOfStatement:
                                    case NodeKind::ForInStatement:
                                        ++whiles;
                                        break;
                                    default:
                                        break;
                                }
                                return false;
                            }
                        };
                        LoopCount loops;
                        loops.walk(*outerWhile->body);
                        if (loops.whiles != 1) continue;
                    }
                    // Inner init + condition.
                    std::uint32_t innerBinding = 0;
                    std::string innerName;
                    std::int64_t innerInit = -1;
                    {
                        // Find the inner binding from the inner
                        // condition first, then its init.
                        const Expr* iCond =
                            innerWhile->condition.get();
                        const Identifier* innerId =
                            iCond != nullptr &&
                                    iCond->kind ==
                                        NodeKind::BinaryExpr
                                ? rollingIdentifier(
                                      static_cast<const BinaryExpr&>(
                                          *iCond)
                                          .left.get())
                                : nullptr;
                        const auto innerB = innerId
                            ? rollingBindingOf(sema_, innerId->nodeId)
                            : std::nullopt;
                        if (!innerB.has_value()) continue;
                        innerBinding = *innerB;
                        innerName = innerId->name;
                        const Stmt* prev = rollingLastWriteStmt(
                            outerBody.body, innerIdx, sema_,
                            innerBinding, innerId->name);
                        if (prev == nullptr) continue;
                        if (prev->kind ==
                            NodeKind::VariableDeclaration) {
                            const auto& vd =
                                static_cast<const VariableDeclaration&>(
                                    *prev);
                            // Single-declarator only: a sibling initializer
                            // (`let j = 0, q = (j = -999)`) would rewrite
                            // the counter before the loop (init range proof).
                            if (vd.declarations.size() == 1) {
                                for (const VariableDeclaratorPtr& item :
                                     vd.declarations) {
                                    if (item &&
                                        item->nodeId == innerBinding &&
                                        item->init) {
                                        innerInit = rollingLitInt(
                                                        item->init.get())
                                                        .value_or(-1);
                                    }
                                }
                            }
                        } else if (prev->kind ==
                                   NodeKind::expressionstatement) {
                            const Expr* e =
                                static_cast<const expressionstatement&>(
                                    *prev)
                                    .expression.get();
                            if (e != nullptr &&
                                e->kind == NodeKind::AssignmentExpr) {
                                const auto& assign =
                                    static_cast<const AssignmentExpr&>(
                                        *e);
                                innerInit = rollingLitInt(
                                                assign.value.get())
                                                .value_or(-1);
                            }
                        }
                        if (innerInit < 0) continue;
                        // Inner condition: inner < W (same W binding).
                        if (iCond == nullptr ||
                            iCond->kind != NodeKind::BinaryExpr) {
                            continue;
                        }
                        const auto& cond =
                            static_cast<const BinaryExpr&>(*iCond);
                        const Identifier* wSide =
                            rollingIdentifier(cond.right.get());
                        const auto wSideBinding = wSide
                            ? rollingBindingOf(sema_, wSide->nodeId)
                            : std::nullopt;
                        if (cond.op != BinaryOp::LessThan ||
                            !wSideBinding.has_value() ||
                            *wSideBinding != wBinding) {
                            continue;
                        }
                    }
                    nest.innerBinding = innerBinding;
                    nest.innerInit = innerInit;
                    nest.innerWhile = innerWhile;
                    if (innerWhile->body == nullptr ||
                        innerWhile->body->kind !=
                            NodeKind::BlockStatement) {
                        continue;
                    }
                    const auto& innerBody =
                        static_cast<const BlockStatement&>(
                            *innerWhile->body);
                    if (innerBody.body.empty()) continue;
                    {
                        const Stmt* last =
                            innerBody.body.back().get();
                        if (last == nullptr ||
                            last->kind !=
                                NodeKind::expressionstatement ||
                            !rollingIsIncrement(
                                static_cast<const expressionstatement&>(
                                    *last)
                                    .expression.get(),
                                sema_, innerBinding, innerName)) {
                            continue;
                        }
                        // Sole inner write: the designated increment
                        // must be the ONLY write of the inner binding
                        // in the body. Binding-resolved, with name
                        // fallback for unrecorded write targets;
                        // pattern targets and sibling-declarator inits
                        // (`let q = (j = 999)`) reach writeIdentifier
                        // via StructuralWalk, and declarator/catch
                        // shadows are counted by name. Any other write
                        // breaks the [innerInit, W) range proof.
                        const Identifier* incTarget = nullptr;
                        {
                            const Expr* e =
                                static_cast<const expressionstatement&>(
                                    *last)
                                    .expression.get();
                            const auto& assign =
                                static_cast<const AssignmentExpr&>(*e);
                            incTarget = rollingIdentifier(
                                assign.target.get());
                        }
                        if (incTarget == nullptr) continue;
                        struct InnerWriteCount final
                            : detail::StructuralWalk {
                            const SemaResult& sema;
                            std::uint32_t binding = 0;
                            std::string bindingName;
                            int count = 0;
                            std::uint32_t onlyNode = 0;
                            explicit InnerWriteCount(
                                const SemaResult& s)
                                : sema(s) {}
                            void writeIdentifier(
                                const Identifier& id) override {
                                const auto b = rollingBindingOf(
                                    sema, id.nodeId);
                                if ((b.has_value() && *b == binding) ||
                                    (!b.has_value() &&
                                     id.name == bindingName)) {
                                    ++count;
                                    onlyNode = id.nodeId;
                                }
                            }
                            void boundDeclarator(
                                const VariableDeclarator&
                                    declaration) override {
                                if (!declaration.id) return;
                                std::vector<std::string> names;
                                detail::collectPatternNames(
                                    *declaration.id, names);
                                for (const std::string& name : names) {
                                    if (name == bindingName) {
                                        ++count;
                                        onlyNode = declaration.nodeId;
                                    }
                                }
                            }
                            void bindNames(
                                const std::vector<std::string>& names,
                                bool) override {
                                for (const std::string& name : names) {
                                    if (name == bindingName) {
                                        ++count;
                                        onlyNode = 0;
                                    }
                                }
                            }
                        };
                        InnerWriteCount counter(sema_);
                        counter.binding = innerBinding;
                        counter.bindingName = innerName;
                        counter.walk(*innerWhile->body);
                        if (counter.count != 1 ||
                            counter.onlyNode != incTarget->nodeId) {
                            continue;
                        }
                    }
                    // Forbidden constructs in the nest (v1: no calls).
                    {
                        struct Forbidden final : detail::StructuralWalk {
                            bool bad = false;
                            std::uint32_t outerNode = 0;
                            std::uint32_t innerNode = 0;
                            bool onNode(const Node& node) override {
                                switch (node.kind) {
                                    case NodeKind::BreakStatement:
                                    case NodeKind::ContinueStatement:
                                    case NodeKind::ReturnStatement:
                                    case NodeKind::ThrowStatement:
                                    case NodeKind::DoWhileStatement:
                                    case NodeKind::ForStatement:
                                    case NodeKind::ForOfStatement:
                                    case NodeKind::ForInStatement:
                                    case NodeKind::ArrowFunction:
                                    case NodeKind::FunctionDeclaration:
                                    case NodeKind::ClassDeclaration:
                                    case NodeKind::NewExpr:
                                    case NodeKind::AwaitExpr:
                                    case NodeKind::TemplateLiteral:
                                    case NodeKind::AsExpr:
                                    case NodeKind::NonNullExpr:
                                    case NodeKind::CallExpr:
                                    case NodeKind::UpdateExpr:
                                    case NodeKind::SpreadElement:
                                        bad = true;
                                        return true;
                                    case NodeKind::WhileStatement:
                                        if (node.nodeId != outerNode &&
                                            node.nodeId != innerNode) {
                                            bad = true;
                                            return true;
                                        }
                                        break;
                                    case NodeKind::AssignmentExpr: {
                                        const auto& assign =
                                            static_cast<
                                                const AssignmentExpr&>(
                                                node);
                                        if (assign.op !=
                                            AssignOp::Assign) {
                                            bad = true;
                                            return true;
                                        }
                                        break;
                                    }
                                    case NodeKind::UnaryExpr: {
                                        const auto& unary =
                                            static_cast<const UnaryExpr&>(
                                                node);
                                        if (unary.op ==
                                            UnaryOp::Delete) {
                                            bad = true;
                                            return true;
                                        }
                                        break;
                                    }
                                    default:
                                        break;
                                }
                                return false;
                            }
                        };
                        Forbidden forbidden;
                        forbidden.outerNode = outerWhile->nodeId;
                        forbidden.innerNode = innerWhile->nodeId;
                        forbidden.walk(*outerWhile);
                        if (forbidden.bad) continue;
                    }
                    // Inner-body bindings written anywhere (for the
                    // invariant-col guard check).
                    RollingWriteScan innerWriteScan(sema_);
                    innerWriteScan.run(*innerWhile->body);
                    // Unit-wide write scan for the invariant-column
                    // proof below: an invariant pinned only by its
                    // declarator init must actually keep that value.
                    RollingWriteScan unitWriteScan(sema_);
                    for (const StmtPtr& top : program.body) {
                        if (top) unitWriteScan.run(*top);
                    }
                    // W's proven value, for literal-column upper
                    // bounds in classifyCol.
                    std::int64_t wValueForCols = 0;
                    const bool wValueKnown =
                        wId != nullptr &&
                        constEnv.eval(static_cast<const Expr*>(wId),
                                      wValueForCols) &&
                        wValueForCols >= 1;
                    // Branch-aware classified site scan of the inner
                    // body. `currWritten` threads sequential blocks;
                    // if-branches fork it and merge with AND, so a
                    // write in one branch never taints a read in its
                    // sibling (the LCS if/else shape).
                    const auto decompose = [&](const Expr* index,
                                               int& rowKind,
                                               const Expr*& colExpr) {
                        // rowKind: 0 curr, 1 prev. Returns false when
                        // the index is not `row * W + col` with the
                        // plan's W and a curr/prev row.
                        rowKind = -1;
                        colExpr = nullptr;
                        if (index == nullptr ||
                            index->kind != NodeKind::BinaryExpr) {
                            return false;
                        }
                        const auto& add =
                            static_cast<const BinaryExpr&>(*index);
                        if (add.op != BinaryOp::Add) return false;
                        const Expr* sides[2] = {add.left.get(),
                                                add.right.get()};
                        for (int side = 0; side < 2; ++side) {
                            const Expr* mulExpr = sides[side];
                            if (mulExpr == nullptr ||
                                mulExpr->kind !=
                                    NodeKind::BinaryExpr) {
                                continue;
                            }
                            const auto& mul =
                                static_cast<const BinaryExpr&>(*mulExpr);
                            if (mul.op != BinaryOp::Multiply) continue;
                            const Expr* rowSides[2] = {mul.left.get(),
                                                       mul.right.get()};
                            for (int r = 0; r < 2; ++r) {
                                const Identifier* maybeW =
                                    rollingIdentifier(rowSides[r]);
                                const auto maybeWBinding = maybeW
                                    ? rollingBindingOf(
                                          sema_, maybeW->nodeId)
                                    : std::nullopt;
                                if (!maybeWBinding.has_value() ||
                                    *maybeWBinding != wBinding) {
                                    continue;
                                }
                                const Expr* rowExpr = rowSides[1 - r];
                                const Identifier* rowId =
                                    rollingIdentifier(rowExpr);
                                const auto rowBinding = rowId
                                    ? rollingBindingOf(
                                          sema_, rowId->nodeId)
                                    : std::nullopt;
                                if (rowBinding.has_value() &&
                                    *rowBinding == *outerBinding) {
                                    rowKind = 0;
                                } else if (rowExpr != nullptr &&
                                           rowExpr->kind ==
                                               NodeKind::BinaryExpr) {
                                    const auto& sub =
                                        static_cast<const BinaryExpr&>(
                                            *rowExpr);
                                    const Identifier* subId =
                                        rollingIdentifier(
                                            sub.left.get());
                                    const auto subBinding = subId
                                        ? rollingBindingOf(
                                              sema_, subId->nodeId)
                                        : std::nullopt;
                                    if (sub.op ==
                                            BinaryOp::Subtract &&
                                        subBinding.has_value() &&
                                        *subBinding == *outerBinding &&
                                        rollingLitInt(sub.right.get())
                                                .value_or(-1) == 1) {
                                        rowKind = 1;
                                    }
                                }
                                if (rowKind >= 0) {
                                    colExpr = sides[1 - side];
                                    return colExpr != nullptr;
                                }
                            }
                        }
                        return false;
                    };
                    struct ColVerdict {
                        bool ok = false;
                        bool innerMinusOne = false;
                    };
                    const auto classifyCol =
                        [&](const Expr* col,
                            const std::unordered_set<std::uint32_t>&
                                guards) {
                            ColVerdict verdict;
                            if (col == nullptr) return verdict;
                            if (const auto lit = rollingLitInt(col)) {
                                verdict.ok = *lit >= 0 && wValueKnown &&
                                             *lit < wValueForCols;
                                return verdict;
                            }
                            const Identifier* id =
                                rollingIdentifier(col);
                            if (id != nullptr) {
                                const auto b = rollingBindingOf(
                                    sema_, id->nodeId);
                                // Range [innerInit, W): the loop
                                // condition (inner < W) and F1's sole
                                // write bound the top; the init pins
                                // the bottom.
                                verdict.ok = b.has_value() &&
                                             *b == innerBinding &&
                                             innerInit >= 0;
                                return verdict;
                            }
                            if (col->kind != NodeKind::BinaryExpr) {
                                return verdict;
                            }
                            const auto& binary =
                                static_cast<const BinaryExpr&>(*col);
                            const auto innerSide =
                                [&](const Expr* e) {
                                    const Identifier* sideId =
                                        rollingIdentifier(e);
                                    const auto b = sideId
                                        ? rollingBindingOf(
                                              sema_, sideId->nodeId)
                                        : std::nullopt;
                                    return b.has_value() &&
                                           *b == innerBinding;
                                };
                            if (binary.op == BinaryOp::Add) {
                                if (innerSide(binary.left.get())) {
                                    const auto k = rollingLitInt(
                                        binary.right.get());
                                    verdict.ok = k.has_value() &&
                                                 *k <= 0 &&
                                                 innerInit + *k >= 0;
                                    return verdict;
                                }
                                if (innerSide(binary.right.get())) {
                                    const auto k = rollingLitInt(
                                        binary.left.get());
                                    verdict.ok = k.has_value() &&
                                                 *k <= 0 &&
                                                 innerInit + *k >= 0;
                                    return verdict;
                                }
                                return verdict;
                            }
                            if (binary.op == BinaryOp::Subtract) {
                                if (innerSide(binary.left.get())) {
                                    if (const auto k = rollingLitInt(
                                            binary.right.get())) {
                                        verdict.ok = *k >= 0 &&
                                                     innerInit - *k >= 0;
                                        verdict.innerMinusOne =
                                            *k == 1;
                                        return verdict;
                                    }
                                    const Identifier* invId =
                                        rollingIdentifier(
                                            binary.right.get());
                                    const auto inv = invId
                                        ? rollingBindingOf(
                                              sema_, invId->nodeId)
                                        : std::nullopt;
                                    // inner - invariant under a
                                    // dominating `invariant <= inner`
                                    // guard, invariant unwritten in
                                    // the inner body. Column >= 0
                                    // follows from the guard. The
                                    // upper bound needs invariant
                                    // >= 0 PROVEN: the invariant must
                                    // const-evaluate (RollingConstEnv)
                                    // to a non-negative value and
                                    // keep it (unwritten unit-wide), OR
                                    // be a plain load from an array
                                    // whose every element is proven
                                    // >= 0 (arrayElementsNonNegative).
                                    bool invNonNegative = false;
                                    {
                                        std::int64_t invValue = 0;
                                        if (constEnv.eval(
                                                binary.right.get(),
                                                invValue) &&
                                            invValue >= 0) {
                                            invNonNegative = true;
                                        } else if (inv.has_value()) {
                                            const Expr* loadExpr =
                                                binary.right.get();
                                            if (const auto dit =
                                                    constEnv.byBinding.find(
                                                        *inv);
                                                dit != constEnv.byBinding.end() &&
                                                dit->second != nullptr &&
                                                dit->second->init) {
                                                loadExpr =
                                                    dit->second->init.get();
                                            }
                                            if (loadExpr->kind ==
                                                NodeKind::IndexExpr) {
                                                const auto& ix =
                                                    static_cast<
                                                        const IndexExpr&>(
                                                        *loadExpr);
                                                if (ix.object &&
                                                    ix.object->kind ==
                                                        NodeKind::Identifier) {
                                                    const auto& arrId =
                                                        static_cast<
                                                            const Identifier&>(
                                                            *ix.object);
                                                    if (const auto arrBinding =
                                                            rollingBindingOf(
                                                                sema_,
                                                                arrId.nodeId)) {
                                                        invNonNegative =
                                                            arrayElementsNonNegative(
                                                                program, sema_,
                                                                constEnv,
                                                                *arrBinding,
                                                                arrId.name,
                                                                parseToShadowed);
                                                    }
                                                }
                                            }
                                        }
                                    }
                                    verdict.ok =
                                        inv.has_value() &&
                                        *inv != innerBinding &&
                                        *inv != *outerBinding &&
                                        *inv != wBinding &&
                                        *inv != candidate &&
                                        !innerWriteScan.writesBinding(
                                            *inv, invId->name) &&
                                        guards.count(*inv) != 0 &&
                                        invNonNegative &&
                                        !unitWriteScan.assignsBinding(
                                            *inv, invId->name);
                                    return verdict;
                                }
                            }
                            return verdict;
                        };
                    bool sitesOk = true;
                    std::unordered_set<std::uint32_t> nestIndexNodes;
                    std::unordered_set<std::uint32_t> nestWriteNodes;
                    std::unordered_set<std::uint32_t> nestReceiverIds;
                    const auto classifyWriteEvent =
                        [&](const IndexExpr& ev,
                            const std::unordered_set<std::uint32_t>& guards) {
                            int rowKind = -1;
                            const Expr* colExpr = nullptr;
                            if (ev.optional ||
                                !decompose(ev.index.get(), rowKind,
                                           colExpr) ||
                                rowKind != 0) {
                                return false;
                            }
                            return classifyCol(colExpr, guards).ok;
                        };
                    // Classify every candidate read in `e` (no writes
                    // allowed): decomposer + column verdict, with a
                    // current-row read legal only at col == inner - 1
                    // before any current-row write on this path.
                    const auto classifyReadsIn =
                        [&](const Expr* e, bool currWrittenNow,
                            const std::unordered_set<std::uint32_t>& guards) {
                            if (e == nullptr) return true;
                            RollingIndexScan scan(sema_, candidate);
                            scan.run(e);
                            if (scan.sawCompoundWrite ||
                                !scan.writeIndexNodes.empty()) {
                                return false;
                            }
                            for (const RollingIndexEvent& ev : scan.events) {
                                if (ev.expr == nullptr || ev.expr->optional) {
                                    return false;
                                }
                                int rowKind = -1;
                                const Expr* colExpr = nullptr;
                                if (!decompose(ev.expr->index.get(), rowKind,
                                               colExpr)) {
                                    return false;
                                }
                                const ColVerdict col =
                                    classifyCol(colExpr, guards);
                                if (!col.ok) return false;
                                if (rowKind == 0 &&
                                    !(col.innerMinusOne && !currWrittenNow)) {
                                    return false;
                                }
                                nestIndexNodes.insert(ev.expr->nodeId);
                                nestReceiverIds.insert(ev.receiverId);
                            }
                            return true;
                        };
                    std::function<void(const Stmt*, bool&,
                                       std::unordered_set<std::uint32_t>)>
                        scanStmt;
                    scanStmt = [&](const Stmt* stmt, bool& currWritten,
                                   std::unordered_set<std::uint32_t> guards) {
                        if (!sitesOk || stmt == nullptr) return;
                        switch (stmt->kind) {
                            case NodeKind::BlockStatement: {
                                const auto& block =
                                    static_cast<const BlockStatement&>(*stmt);
                                for (const StmtPtr& inner : block.body) {
                                    scanStmt(inner.get(), currWritten,
                                             guards);
                                    if (!sitesOk) return;
                                }
                                return;
                            }
                            case NodeKind::expressionstatement: {
                                const Expr* expr =
                                    static_cast<const expressionstatement&>(
                                        *stmt)
                                        .expression.get();
                                if (expr == nullptr) return;
                                if (expr->kind ==
                                    NodeKind::AssignmentExpr) {
                                    const auto& assign =
                                        static_cast<const AssignmentExpr&>(
                                            *expr);
                                    if (assign.target != nullptr &&
                                        assign.target->kind ==
                                            NodeKind::IndexExpr) {
                                        const auto& targetIndex =
                                            static_cast<const IndexExpr&>(
                                                *assign.target);
                                        const Identifier* targetId =
                                            rollingIdentifier(
                                                targetIndex.object.get());
                                        const auto targetBinding = targetId
                                            ? rollingBindingOf(
                                                  sema_, targetId->nodeId)
                                            : std::nullopt;
                                        if (targetBinding.has_value() &&
                                            *targetBinding == candidate) {
                                            if (assign.op !=
                                                    AssignOp::Assign ||
                                                targetIndex.optional ||
                                                !classifyReadsIn(
                                                    assign.value.get(),
                                                    currWritten, guards) ||
                                                !classifyReadsIn(
                                                    targetIndex.index.get(),
                                                    currWritten, guards) ||
                                                !classifyWriteEvent(
                                                    targetIndex, guards)) {
                                                sitesOk = false;
                                                return;
                                            }
                                            nestIndexNodes.insert(
                                                targetIndex.nodeId);
                                            nestWriteNodes.insert(
                                                targetIndex.nodeId);
                                            nestReceiverIds.insert(
                                                targetId->nodeId);
                                            currWritten = true;
                                            return;
                                        }
                                    }
                                }
                                if (!classifyReadsIn(expr, currWritten,
                                                     guards)) {
                                    sitesOk = false;
                                }
                                return;
                            }
                            case NodeKind::VariableDeclaration: {
                                const auto& varDecl =
                                    static_cast<const VariableDeclaration&>(
                                        *stmt);
                                for (const VariableDeclaratorPtr& item :
                                     varDecl.declarations) {
                                    if (item && item->init &&
                                        !classifyReadsIn(item->init.get(),
                                                         currWritten,
                                                         guards)) {
                                        sitesOk = false;
                                        return;
                                    }
                                }
                                return;
                            }
                            case NodeKind::IfStatement: {
                                const auto& ifStmt =
                                    static_cast<const IfStatement&>(*stmt);
                                if (!classifyReadsIn(ifStmt.condition.get(),
                                                     currWritten, guards)) {
                                    sitesOk = false;
                                    return;
                                }
                                std::unordered_set<std::uint32_t> thenGuards =
                                    guards;
                                const Expr* cond =
                                    ifStmt.condition.get();
                                if (cond != nullptr &&
                                    cond->kind == NodeKind::BinaryExpr) {
                                    const auto& binary =
                                        static_cast<const BinaryExpr&>(
                                            *cond);
                                    const Identifier* invId =
                                        rollingIdentifier(
                                            binary.left.get());
                                    const Identifier* innerSide =
                                        rollingIdentifier(
                                            binary.right.get());
                                    const auto inv = invId
                                        ? rollingBindingOf(
                                              sema_, invId->nodeId)
                                        : std::nullopt;
                                    const auto innerSideBinding = innerSide
                                        ? rollingBindingOf(
                                              sema_, innerSide->nodeId)
                                        : std::nullopt;
                                    if (binary.op ==
                                            BinaryOp::LessThanEqual &&
                                        inv.has_value() &&
                                        innerSideBinding.has_value() &&
                                        *innerSideBinding == innerBinding) {
                                        thenGuards.insert(*inv);
                                    }
                                }
                                bool thenWritten = currWritten;
                                bool elseWritten = currWritten;
                                scanStmt(ifStmt.thenBranch.get(),
                                         thenWritten, thenGuards);
                                if (!sitesOk) return;
                                if (ifStmt.elseBranch != nullptr) {
                                    scanStmt(ifStmt.elseBranch.get(),
                                             elseWritten, guards);
                                    if (!sitesOk) return;
                                }
                                currWritten = thenWritten && elseWritten;
                                return;
                            }
                            default: {
                                // Any other statement shape (switch,
                                // try, ...) is admitted only when it
                                // contains no candidate site at all.
                                RollingIndexScan scan(sema_, candidate);
                                scan.walk(*stmt);
                                if (!scan.events.empty() ||
                                    !scan.writeIndexNodes.empty()) {
                                    sitesOk = false;
                                }
                                return;
                            }
                        }
                    };
                    {
                        bool innerCurrWritten = false;
                        scanStmt(innerWhile->body.get(), innerCurrWritten,
                                 std::unordered_set<std::uint32_t>{});
                    }
                    if (!sitesOk) continue;
                    nest.nestIndexNodes = std::move(nestIndexNodes);
                    nest.nestWriteNodes = std::move(nestWriteNodes);
                    nest.nestReceiverIds = std::move(nestReceiverIds);
                    // Post-reads: statements after the outer loop in
                    // this block. Each candidate read must decompose
                    // with row literal == boundValue - 1 and an
                    // evaluable column in [0, W).
                    std::unordered_set<std::uint32_t> postReadNodes;
                    std::unordered_set<std::uint32_t> postReceiverIds;
                    bool postOk = true;
                    std::int64_t wValueNow = 0;
                    if (!constEnv.eval(wId != nullptr
                                           ? static_cast<const Expr*>(wId)
                                           : nullptr,
                                       wValueNow) ||
                        wValueNow < 1) {
                        postOk = false;
                    }
                    for (std::size_t postIdx = outerIdx + 1;
                         postOk && postIdx < list.size(); ++postIdx) {
                        const Stmt* postStmt = list[postIdx].get();
                        if (postStmt == nullptr) continue;
                        // Any write to the outer binding after the
                        // nest in this block (binding-resolved, name
                        // fallback for unrecorded targets; pattern
                        // targets and sibling-declarator inits reach
                        // writeIdentifier via StructuralWalk, and
                        // declarator/catch shadows are caught by
                        // name) rejects the plan: the post-read
                        // proofs assume the outer binding is untouched
                        // once the nest completes. This over-rejects
                        // reuse-after-reads, which is acceptable.
                        {
                            struct OuterPostWriteScan final
                                : detail::StructuralWalk {
                                const SemaResult& sema;
                                std::uint32_t binding = 0;
                                std::string bindingName;
                                bool bad = false;
                                explicit OuterPostWriteScan(
                                    const SemaResult& s)
                                    : sema(s) {}
                                void writeIdentifier(
                                    const Identifier& id) override {
                                    const auto b = rollingBindingOf(
                                        sema, id.nodeId);
                                    if ((b.has_value() &&
                                         *b == binding) ||
                                        (!b.has_value() &&
                                         id.name == bindingName)) {
                                        bad = true;
                                    }
                                }
                                void boundDeclarator(
                                    const VariableDeclarator&
                                        declaration) override {
                                    if (!declaration.id) return;
                                    std::vector<std::string> names;
                                    detail::collectPatternNames(
                                        *declaration.id, names);
                                    for (const std::string& name :
                                         names) {
                                        if (name == bindingName) {
                                            bad = true;
                                        }
                                    }
                                }
                                void bindNames(
                                    const std::vector<std::string>&
                                        names,
                                    bool) override {
                                    for (const std::string& name :
                                         names) {
                                        if (name == bindingName) {
                                            bad = true;
                                        }
                                    }
                                }
                            };
                            OuterPostWriteScan postWrites(sema_);
                            postWrites.binding = *outerBinding;
                            postWrites.bindingName = outerId->name;
                            postWrites.walk(*postStmt);
                            if (postWrites.bad) {
                                postOk = false;
                                break;
                            }
                        }
                        RollingIndexScan scan(sema_, candidate);
                        scan.walk(*postStmt);
                        if (!scan.writeIndexNodes.empty() ||
                            scan.sawCompoundWrite) {
                            postOk = false;
                            break;
                        }
                        for (const RollingIndexEvent& ev : scan.events) {
                            if (ev.expr == nullptr || ev.expr->optional) {
                                postOk = false;
                                break;
                            }
                            const Expr* indexExpr = ev.expr->index.get();
                            if (indexExpr == nullptr ||
                                indexExpr->kind !=
                                    NodeKind::BinaryExpr) {
                                postOk = false;
                                break;
                            }
                            const auto& add =
                                static_cast<const BinaryExpr&>(*indexExpr);
                            if (add.op != BinaryOp::Add) {
                                postOk = false;
                                break;
                            }
                            const Expr* sides[2] = {add.left.get(),
                                                    add.right.get()};
                            bool siteOk = false;
                            for (int side = 0; side < 2 && !siteOk; ++side) {
                                const Expr* mulExpr = sides[side];
                                if (mulExpr == nullptr ||
                                    mulExpr->kind !=
                                        NodeKind::BinaryExpr) {
                                    continue;
                                }
                                const auto& mul =
                                    static_cast<const BinaryExpr&>(
                                        *mulExpr);
                                if (mul.op != BinaryOp::Multiply) {
                                    continue;
                                }
                                const Expr* rowSides[2] = {mul.left.get(),
                                                           mul.right.get()};
                                for (int r = 0; r < 2 && !siteOk; ++r) {
                                    const Identifier* maybeW =
                                        rollingIdentifier(rowSides[r]);
                                    const auto maybeWBinding = maybeW
                                        ? rollingBindingOf(
                                              sema_, maybeW->nodeId)
                                        : std::nullopt;
                                    if (!maybeWBinding.has_value() ||
                                        *maybeWBinding != wBinding) {
                                        continue;
                                    }
                                    const auto rowLit = rollingLitInt(
                                        rowSides[1 - r]);
                                    std::int64_t colValue = 0;
                                    siteOk =
                                        rowLit.has_value() &&
                                        *rowLit == boundValue - 1 &&
                                        constEnv.eval(sides[1 - side],
                                                    colValue) &&
                                        colValue >= 0 &&
                                        colValue < wValueNow;
                                }
                            }
                            if (!siteOk) {
                                postOk = false;
                                break;
                            }
                            postReadNodes.insert(ev.expr->nodeId);
                            postReceiverIds.insert(ev.receiverId);
                        }
                    }
                    if (!postOk) continue;
                    // Whole-binding classification: every use in the
                    // unit must be the init push, a classified nest
                    // site, or a classified post-read, in the
                    // declaration frame, with no binding writes.
                    {
                        RollingUseScan useScan(
                            sema_, candidate,
                            static_cast<const Identifier&>(*decl.id).name);
                        for (const StmtPtr& top : program.body) {
                            if (top) useScan.walk(*top);
                        }
                        const auto declFrameIt =
                            blockScan.declFrame.find(candidate);
                        const int declFrame =
                            declFrameIt == blockScan.declFrame.end()
                                ? -1
                                : declFrameIt->second;
                        std::unordered_set<std::uint32_t> allowedReceivers =
                            nest.nestReceiverIds;
                        allowedReceivers.insert(postReceiverIds.begin(),
                                                postReceiverIds.end());
                        allowedReceivers.insert(pushReceiverId);
                        bool useOk = declFrame >= 0 &&
                                     useScan.writeIdNodes.empty();
                        for (const auto& read : useScan.reads) {
                            if (read.frame != declFrame ||
                                allowedReceivers.count(read.idNode) == 0) {
                                useOk = false;
                                break;
                            }
                        }
                        for (const auto& indexUse : useScan.indexUses) {
                            if (indexUse.frame != declFrame ||
                                (nest.nestIndexNodes.count(
                                     indexUse.indexNode) == 0 &&
                                 postReadNodes.count(indexUse.indexNode) ==
                                     0)) {
                                useOk = false;
                                break;
                            }
                        }
                        for (const std::uint32_t writeNode :
                             useScan.indexWriteNodes) {
                            if (nest.nestWriteNodes.count(writeNode) == 0) {
                                useOk = false;
                                break;
                            }
                        }
                        for (const auto& memberUse : useScan.memberUses) {
                            if (memberUse.frame != declFrame ||
                                memberUse.memberNode != pushMemberNode) {
                                useOk = false;
                                break;
                            }
                        }
                        for (const auto& callUse : useScan.callUses) {
                            if (callUse.callNode != pushCallNode) {
                                useOk = false;
                                break;
                            }
                        }
                        if (!useOk) continue;
                    }
                    RollingPlan newPlan;
                    newPlan.binding = candidate;
                    newPlan.wBinding = wBinding;
                    newPlan.wId = wId;
                    newPlan.outerId = outerId;
                    newPlan.outerWhileNode = outerWhile->nodeId;
                    newPlan.initWhileNode = initWhile->nodeId;
                    newPlan.initBoundExpr = initBoundExpr;
                    newPlan.initPushMemberNode = pushMemberNode;
                    newPlan.initPushCallNode = pushCallNode;
                    newPlan.outerBoundValue = boundValue;
                    {
                        std::int64_t wVal = 0;
                        newPlan.wValue =
                            wId != nullptr &&
                                    constEnv.eval(
                                        static_cast<const Expr*>(wId), wVal)
                                ? wVal
                                : 0;
                    }
                    newPlan.nestIndexNodes = nest.nestIndexNodes;
                    newPlan.postReadNodes = std::move(postReadNodes);
                    plan = std::move(newPlan);
                }
                if (!plan.has_value()) continue;
                rollingPlans_[candidate] = std::move(*plan);
            }
        }
    }
}

namespace detail {

// Exact-reduction proof for one f64 array receiver, exported for the
// snapshot-loop emitter (emit/control/control.cpp, #29b). Proves:
//   (i)  every element write to `receiverBinding` in the whole unit --
//        its array-literal/typed-array initialization, index writes,
//        `push` arguments and `fill` value -- is an integer-valued exact
//        expression (ExactRange with fractionalBits == 0, evaluated by
//        exactexpressionRange over numeric consts and, for writes
//        lexically inside a proven `while (i < bound)` body, that loop's
//        counter in [0, bound); failing that, by the wrapper-local
//        type-aware evaluator over identifiers with proven variable
//        ranges -- a builtin `parseTo<f64>` of a proven integer range,
//        native-integer division/modulo by a proven positive literal
//        divisor, and mod-invariant/derived variable lemmas such as the
//        embedding LCG state in [0, 2^32) with components in [-16, 15]),
//        and records B = max |value| over them in `elementBoundOut`; and
//   (ii) maxTrips * B <= 2^53, so a sequential sum of at most `maxTrips`
//        receiver elements (each an exact integer with |v| <= B) stays
//        exactly representable under any reassociation.
// Fail-closed: any unproven write, any escape of the receiver binding
// (return, call argument, store, rebinding, `.buffer`, other member
// calls), an exported or non-declarator receiver, a non-array/typed-array
// receiver, or a non-positive/over-2^53 `maxTrips` returns false. The trip
// bound is the CALLER's proof obligation: control.cpp passes a proven cap
// (a literal/const loop bound); a runtime `.length` bound it cannot cap
// must pass a sentinel <= 0 and get false. This proves the single-receiver
// sum (term == element); a product of two receivers needs both bounds and
// is not modeled here. On false `elementBoundOut` is left 0.
namespace {

bool proveExactF64ElementBound(const Program& program,
                               const SemaResult& sema,
                               std::uint32_t receiverBinding,
                               std::int64_t loopBoundCap,
                               long double& elementBoundOut) {
    elementBoundOut = 0.0L;
    if (receiverBinding == 0 || loopBoundCap <= 0) return false;
    if (static_cast<long double>(loopBoundCap) > 9007199254740992.0L) {
        return false;
    }
    ExactFillScan scan(sema, receiverBinding);
    for (const StmtPtr& statement : program.body) {
        if (statement) scan.walk(*statement);
    }
    if (!scan.ok) return false;
    const auto declaratorEntry = scan.declarators.find(receiverBinding);
    if (declaratorEntry == scan.declarators.end()) return false;
    const VariableDeclarator* declaration = declaratorEntry->second;
    if (declaration == nullptr || declaration->init == nullptr) return false;
    // An exported receiver can be written from another unit, where this
    // scan cannot see the writes.
    for (const StmtPtr& statement : program.body) {
        if (!statement || statement->kind != NodeKind::ExportDeclaration) {
            continue;
        }
        const auto& exported =
            static_cast<const ExportDeclaration&>(*statement);
        if (!exported.declaration ||
            exported.declaration->kind != NodeKind::VariableDeclaration) {
            continue;
        }
        const auto& exportedDecl =
            static_cast<const VariableDeclaration&>(*exported.declaration);
        for (const VariableDeclaratorPtr& item : exportedDecl.declarations) {
            if (item && item->nodeId == receiverBinding) return false;
        }
    }
    // Specifier/default exports of the receiver (`export { arr }`,
    // `export default arr`, `export default [arr]`): an importer could
    // write arbitrary values through them, unseen by the fill scan.
    {
        std::string receiverName;
        if (declaration->id &&
            declaration->id->kind == NodeKind::Identifier) {
            receiverName =
                static_cast<const Identifier&>(*declaration->id).name;
        }
        for (const StmtPtr& statement : program.body) {
            if (!statement ||
                statement->kind != NodeKind::ExportDeclaration) {
                continue;
            }
            const auto& exported =
                static_cast<const ExportDeclaration&>(*statement);
            for (const auto& spec : exported.specifiers) {
                if (!spec) continue;
                const std::string& local =
                    spec->local.empty() ? spec->exported : spec->local;
                if (!receiverName.empty() && local == receiverName) {
                    return false;
                }
            }
            if (exported.defaultExpr) {
                ExactIdentifierBindingScan collector(sema);
                collector.walk(*exported.defaultExpr);
                for (const std::uint32_t binding : collector.bindings) {
                    if (binding == receiverBinding) return false;
                }
            }
        }
    }
    const Type* receiverType = sema.typeOf(declaration->nodeId);
    if (receiverType == nullptr) return false;
    const CppInfo receiverInfo = classify(*receiverType);
    if (!receiverInfo.representable ||
        (receiverInfo.shape != Shape::Array &&
         receiverInfo.shape != Shape::TypedArray)) {
        return false;
    }
    std::unordered_map<std::string, double> constantValues;
    std::unordered_map<std::string, std::uint32_t> constantBindings;
    for (const auto& entry : scan.constants) {
        constantValues[entry.first] = entry.second.first;
        constantBindings[entry.first] = entry.second.second;
    }
    // Variable ranges for the wrapper-local evaluator, proven for the
    // variables the fill values transitively reference. Two lemmas, both
    // requiring complete write accounting (ExactBindingWriteScan), a
    // top-level non-exported declarator, and no read of the binding in an
    // earlier top-level statement:
    //   * mod invariant: every write is `... % M` for one proven positive
    //     integer M and the initializer lies in H = [0, M) (or, failing
    //     that, H = (-M, M)); every write re-evaluated under the hypothesis
    //     that the binding already lies in H lands back in H -- the usual
    //     fixpoint step, sound by induction over the execution-ordered
    //     writes (a trapping dividend stores nothing). This is the LCG
    //     state shape: `state = (1664525 * state + 1013904223) % 4294967296`
    //     with init 424242: under [0, 2^32) the dividend lies in
    //     [1013904223, ~7.15e15], hence is non-negative and the remainder
    //     in [0, 2^32).
    //   * derived: the initializer and every write value evaluate (under
    //     already-proven ranges of *other* bindings, never the binding
    //     itself) to ranges whose hull is the binding's range. This is the
    //     component shape: `c = ((state / 134217728) % 32) - 16` over the
    //     proven state range gives [0, 31] % 32 = [0, 31], minus 16 gives
    //     exactly [-16, 15].
    // A fixpoint over dependency order closes the (acyclic, apart from the
    // mod self-reference) graph; anything unproven simply never enters the
    // map and the local evaluator rejects reads of it.
    bool parseToShadowed = false;
    for (const auto& entry : sema.functions) {
        if (entry.second.name == "parseTo") parseToShadowed = true;
    }
    {
        ExactParseToShadowScan shadowScan;
        for (const StmtPtr& statement : program.body) {
            if (statement) shadowScan.walk(*statement);
            if (shadowScan.shadowed) parseToShadowed = true;
        }
    }
    std::unordered_map<std::uint32_t, std::size_t> topLevelDeclarators;
    std::unordered_map<std::string, std::uint32_t> topDeclaratorByName;
    std::unordered_set<std::uint32_t> exportedTopLevel;
    for (std::size_t i = 0; i < program.body.size(); ++i) {
        const StmtPtr& statement = program.body[i];
        if (!statement) continue;
        const VariableDeclaration* topDeclaration = nullptr;
        bool exported = false;
        if (statement->kind == NodeKind::VariableDeclaration) {
            topDeclaration =
                &static_cast<const VariableDeclaration&>(*statement);
        } else if (statement->kind == NodeKind::ExportDeclaration) {
            const auto& exportStatement =
                static_cast<const ExportDeclaration&>(*statement);
            if (exportStatement.declaration &&
                exportStatement.declaration->kind ==
                    NodeKind::VariableDeclaration) {
                topDeclaration = &static_cast<const VariableDeclaration&>(
                    *exportStatement.declaration);
                exported = true;
            }
        }
        if (topDeclaration == nullptr) continue;
        for (const VariableDeclaratorPtr& item :
             topDeclaration->declarations) {
            if (!item) continue;
            topLevelDeclarators[item->nodeId] = i;
            if (item->id && item->id->kind == NodeKind::Identifier) {
                topDeclaratorByName
                    .emplace(static_cast<const Identifier&>(*item->id).name,
                             item->nodeId);
            }
            if (exported) exportedTopLevel.insert(item->nodeId);
        }
    }
    // Specifier/default exports (`export { arr }`, `export default arr`)
    // carry no declaration: match them by local name against the top-level
    // declarators collected above (an importing unit could push arbitrary
    // values through them, unseen by the fill scan).
    for (const StmtPtr& statement : program.body) {
        if (!statement || statement->kind != NodeKind::ExportDeclaration) {
            continue;
        }
        const auto& ex = static_cast<const ExportDeclaration&>(*statement);
        if (ex.declaration) continue;
        for (const auto& spec : ex.specifiers) {
            if (!spec) continue;
            const std::string& local =
                spec->local.empty() ? spec->exported : spec->local;
            const auto found = topDeclaratorByName.find(local);
            if (found != topDeclaratorByName.end()) {
                exportedTopLevel.insert(found->second);
            }
        }
        if (ex.defaultExpr &&
            ex.defaultExpr->kind == NodeKind::Identifier) {
            const auto& id =
                static_cast<const Identifier&>(*ex.defaultExpr);
            const auto found = topDeclaratorByName.find(id.name);
            if (found != topDeclaratorByName.end()) {
                exportedTopLevel.insert(found->second);
            }
        }
        if (ex.defaultExpr) {
            // `export default [arr]` / `{x: arr}`: every identifier read
            // inside the expression is exported, not only a bare one.
            ExactIdentifierBindingScan collector(sema);
            collector.walk(*ex.defaultExpr);
            for (const std::uint32_t binding : collector.bindings) {
                exportedTopLevel.insert(binding);
            }
        }
    }
    std::unordered_map<std::uint32_t, ExactBindingWrites> bindingWrites;
    std::unordered_set<std::uint32_t> wantedVariables;
    {
        std::vector<std::uint32_t> queue;
        const auto enqueueExpression = [&](const Expr* expression) {
            if (expression == nullptr) return;
            ExactIdentifierBindingScan collector(sema);
            collector.walk(*expression);
            for (const std::uint32_t binding : collector.bindings) {
                if (binding != receiverBinding &&
                    scan.declarators.count(binding) != 0 &&
                    wantedVariables.count(binding) == 0) {
                    queue.push_back(binding);
                }
            }
        };
        for (const Expr* value : scan.writes) enqueueExpression(value);
        for (std::size_t next = 0; next < queue.size(); ++next) {
            const std::uint32_t binding = queue[next];
            if (!wantedVariables.insert(binding).second) continue;
            ExactBindingWriteScan writeScan(sema, binding, parseToShadowed);
            for (const StmtPtr& statement : program.body) {
                if (statement) writeScan.walk(*statement);
            }
            bindingWrites[binding] = writeScan.writes;
            enqueueExpression(writeScan.writes.init);
            for (const Expr* assigned : writeScan.writes.assignValues) {
                enqueueExpression(assigned);
            }
        }
    }
    std::unordered_map<std::uint32_t, ExactRange> provenVariableRanges;
    const auto evaluateWithRanges =
        [&](const Expr& expression, long double inductionMaximum,
            std::uint32_t inductionBinding,
            const std::unordered_map<std::uint32_t, ExactRange>& ranges)
        -> std::optional<ExactRange> {
        ExactLocalRangeEvaluator evaluator(
            sema, inductionMaximum, inductionBinding, constantValues,
            constantBindings, ranges, parseToShadowed);
        return evaluator.evaluate(expression);
    };
    const auto variableEligible = [&](std::uint32_t binding) -> bool {
        const auto declaratorEntry = scan.declarators.find(binding);
        if (declaratorEntry == scan.declarators.end() ||
            declaratorEntry->second == nullptr) {
            return false;
        }
        const VariableDeclarator* declarator = declaratorEntry->second;
        if (!declarator->id ||
            declarator->id->kind != NodeKind::Identifier ||
            declarator->init == nullptr) {
            return false;
        }
        const Type* declaredType = sema.typeOf(declarator->nodeId);
        if (declaredType == nullptr) return false;
        const Type baseType = declaredType->literalBaseType();
        const bool numericType =
            baseType.kind == TypeKind::F64 ||
            (baseType.kind == TypeKind::Native &&
             (isNativeInteger(baseType) || baseType.name == "f32" ||
              baseType.name == "f64"));
        if (!numericType) return false;
        const auto topEntry = topLevelDeclarators.find(binding);
        if (topEntry == topLevelDeclarators.end() ||
            exportedTopLevel.count(binding) != 0) {
            return false;
        }
        // A sole declarator in its statement (the exported case returned
        // above, so the statement is a plain VariableDeclaration): with
        // siblings, an earlier sibling initializer in the same statement
        // could read this binding before it ran, which the scan below --
        // over strictly earlier statements -- would not see.
        const auto& topDeclaration = static_cast<const VariableDeclaration&>(
            *program.body[topEntry->second]);
        if (topDeclaration.declarations.size() != 1) return false;
        const auto writesEntry = bindingWrites.find(binding);
        if (writesEntry == bindingWrites.end() ||
            writesEntry->second.unaccounted ||
            !writesEntry->second.hasInit) {
            return false;
        }
        // A read in an earlier top-level statement would observe the
        // binding before its initializer ran; the lemmas only cover
        // reads at or after the declarator statement.
        const std::unordered_set<std::uint32_t> trackedSet{binding};
        for (std::size_t i = 0; i < topEntry->second; ++i) {
            if (!program.body[i]) continue;
            TrackedIdentifierScan tracked(sema, trackedSet);
            tracked.walk(*program.body[i]);
            if (!tracked.identifiers.empty()) return false;
        }
        return true;
    };
    const auto tryModInvariant =
        [&](std::uint32_t binding, const ExactBindingWrites& writes)
        -> std::optional<ExactRange> {
        if (writes.assignValues.empty()) return std::nullopt;
        std::optional<long double> modulus;
        for (const Expr* value : writes.assignValues) {
            if (value == nullptr ||
                value->kind != NodeKind::BinaryExpr) {
                return std::nullopt;
            }
            const auto& modulo = static_cast<const BinaryExpr&>(*value);
            if (modulo.op != BinaryOp::Modulo || !modulo.left ||
                !modulo.right) {
                return std::nullopt;
            }
            const auto divisor = evaluateWithRanges(
                *modulo.right, 0.0L, 0, provenVariableRanges);
            if (!divisor || divisor->fractionalBits != 0 ||
                divisor->minimum != divisor->maximum ||
                !(divisor->minimum > 0.0L) ||
                std::trunc(divisor->minimum) != divisor->minimum) {
                return std::nullopt;
            }
            if (!modulus) {
                modulus = divisor->minimum;
            } else if (*modulus != divisor->minimum) {
                return std::nullopt;
            }
        }
        const ExactRange hypotheses[] = {
            ExactRange{0.0L, *modulus - 1.0L, 0},
            ExactRange{-(*modulus - 1.0L), *modulus - 1.0L, 0}};
        for (const ExactRange& hypothesis : hypotheses) {
            if (!exactAtRange(hypothesis)) continue;
            const auto initial = evaluateWithRanges(
                *writes.init, 0.0L, 0, provenVariableRanges);
            if (!initial || initial->fractionalBits != 0 ||
                initial->minimum < hypothesis.minimum ||
                initial->maximum > hypothesis.maximum) {
                continue;
            }
            std::unordered_map<std::uint32_t, ExactRange> assumed =
                provenVariableRanges;
            assumed[binding] = hypothesis;
            bool holds = true;
            for (const Expr* value : writes.assignValues) {
                const auto assigned =
                    evaluateWithRanges(*value, 0.0L, 0, assumed);
                if (!assigned || assigned->fractionalBits != 0 ||
                    assigned->minimum < hypothesis.minimum ||
                    assigned->maximum > hypothesis.maximum) {
                    holds = false;
                    break;
                }
            }
            if (holds) return hypothesis;
        }
        return std::nullopt;
    };
    const auto tryDerivedRange =
        [&](const ExactBindingWrites& writes)
        -> std::optional<ExactRange> {
        const auto initial = evaluateWithRanges(
            *writes.init, 0.0L, 0, provenVariableRanges);
        if (!initial) return std::nullopt;
        ExactRange hull = *initial;
        for (const Expr* value : writes.assignValues) {
            const auto assigned = evaluateWithRanges(
                *value, 0.0L, 0, provenVariableRanges);
            if (!assigned) return std::nullopt;
            hull.minimum = std::min(hull.minimum, assigned->minimum);
            hull.maximum = std::max(hull.maximum, assigned->maximum);
            hull.fractionalBits =
                std::max(hull.fractionalBits, assigned->fractionalBits);
        }
        if (!exactAtRange(hull)) return std::nullopt;
        return hull;
    };
    // Eligibility does not depend on proven ranges, so compute it once
    // instead of rescanning earlier statements on every fixpoint pass.
    std::unordered_set<std::uint32_t> eligibleVariables;
    for (const std::uint32_t binding : wantedVariables) {
        if (variableEligible(binding)) eligibleVariables.insert(binding);
    }
    for (std::size_t pass = 0; pass <= wantedVariables.size(); ++pass) {
        bool progress = false;
        for (const std::uint32_t binding : wantedVariables) {
            if (provenVariableRanges.count(binding) != 0 ||
                eligibleVariables.count(binding) == 0) {
                continue;
            }
            const ExactBindingWrites& writes = bindingWrites.at(binding);
            if (const auto invariant = tryModInvariant(binding, writes)) {
                provenVariableRanges[binding] = *invariant;
                progress = true;
                continue;
            }
            if (const auto derived = tryDerivedRange(writes)) {
                provenVariableRanges[binding] = *derived;
                progress = true;
            }
        }
        if (!progress) break;
    }
    long double maxAbs = 0.0L;
    const auto evaluate = [&](const Expr& expression,
                              const std::string& induction,
                              long double inductionMaximum,
                              std::uint32_t inductionBinding,
                              ExactRange& range) -> bool {
        ExactNameGuard guard(sema, induction, inductionBinding,
                             constantBindings);
        guard.walk(expression);
        if (!guard.ok) return false;
        const auto evaluated = exactexpressionRange(
            expression, induction, inductionMaximum, constantValues);
        if (evaluated && evaluated->fractionalBits == 0 &&
            exactAtRange(*evaluated)) {
            range = *evaluated;
            return true;
        }
        // Wrapper-local fallback (shared evaluator untouched, so every
        // verdict it already produced -- literal fills, induction fills,
        // the DataView proof -- is preserved bit-for-bit above): only the
        // shapes it cannot express are retried here, namely a builtin
        // `parseTo<f64>` of a proven integer range, native-integer
        // division by a literal, and identifiers with lemma-proven
        // variable ranges (the LCG state/component shape).
        ExactLocalRangeEvaluator localEvaluator(
            sema, inductionMaximum, inductionBinding, constantValues,
            constantBindings, provenVariableRanges, parseToShadowed);
        const auto localEvaluated = localEvaluator.evaluate(expression);
        if (!localEvaluated || localEvaluated->fractionalBits != 0 ||
            !exactAtRange(*localEvaluated)) {
            return false;
        }
        range = *localEvaluated;
        return true;
    };
    // A name no identifier can carry: the const-only evaluation context.
    const std::string noInduction = "\x01exact-no-induction";
    const auto foldRange = [&](const ExactRange& range) {
        maxAbs = std::max(maxAbs,
                          std::max(std::fabs(range.minimum),
                                   std::fabs(range.maximum)));
    };
    const auto foldLiteralElements = [&](const ArrayLiteral& literal) -> bool {
        for (const ExprPtr& element : literal.elements) {
            if (!element || element->kind == NodeKind::SpreadElement) {
                return false;
            }
            ExactRange range;
            if (!evaluate(*element, noInduction, 0.0L, 0, range)) {
                return false;
            }
            foldRange(range);
        }
        return true;
    };
    bool initialized = false;
    if (declaration->init->kind == NodeKind::ArrayLiteral) {
        if (!foldLiteralElements(
                static_cast<const ArrayLiteral&>(*declaration->init))) {
            return false;
        }
        initialized = true;
    } else if (declaration->init->kind == NodeKind::NewExpr) {
        const auto& construction =
            static_cast<const NewExpr&>(*declaration->init);
        const Identifier* constructor =
            identifier(construction.callee.get());
        const FamilyClass* family =
            constructor ? familyClass(constructor->name) : nullptr;
        if (family == nullptr || family->tag[0] == '\0') return false;
        if (construction.arguments.size() != 1) return false;
        // A fresh typed array is zero-filled; only the literal-elements
        // constructor contributes values to bound.
        if (construction.arguments.front() &&
            construction.arguments.front()->kind ==
                NodeKind::ArrayLiteral) {
            if (!foldLiteralElements(static_cast<const ArrayLiteral&>(
                    *construction.arguments.front()))) {
                return false;
            }
        }
        initialized = true;
    }
    if (!initialized) return false;
    struct LoopContext {
        std::string counterName;
        std::uint32_t counterBinding = 0;
        long double boundMaximum = 0.0L;
        bool valid = false;
        std::unordered_set<std::uint32_t> writeValueIds;
    };
    std::vector<LoopContext> contexts;
    for (const WhileStatement* loop : scan.loops) {
        LoopContext context;
        bool parsed = false;
        if (loop->condition &&
            loop->condition->kind == NodeKind::BinaryExpr) {
            const auto& condition =
                static_cast<const BinaryExpr&>(*loop->condition);
            const Identifier* counter = identifier(condition.left.get());
            const auto counterBinding =
                counter ? exactResolvedBinding(sema, counter->nodeId)
                        : std::nullopt;
            std::optional<double> bound;
            if (counter && condition.op == BinaryOp::LessThan &&
                counterBinding) {
                bound = exactConstNumber(condition.right.get());
                if (!bound && condition.right &&
                    condition.right->kind == NodeKind::Identifier) {
                    const auto& boundId = static_cast<const Identifier&>(
                        *condition.right);
                    const auto registered =
                        constantBindings.find(boundId.name);
                    const auto boundBinding =
                        exactResolvedBinding(sema, boundId.nodeId);
                    if (registered != constantBindings.end() && boundBinding &&
                        *boundBinding == registered->second) {
                        bound = constantValues.at(boundId.name);
                    }
                }
            }
            if (counter && counterBinding && bound && *bound > 0.0 &&
                std::trunc(*bound) == *bound &&
                static_cast<long double>(*bound) <=
                    static_cast<long double>(loopBoundCap)) {
                context.counterName = counter->name;
                context.counterBinding = *counterBinding;
                context.boundMaximum =
                    static_cast<long double>(*bound) - 1.0L;
                parsed = true;
            }
        }
        if (!parsed || !loop->body) continue;
        ExactLoopContextScan contextScan(sema, receiverBinding,
                                         context.counterBinding);
        contextScan.walk(*loop->body);
        context.valid = !contextScan.violation;
        context.writeValueIds = std::move(contextScan.writeValueIds);
        contexts.push_back(std::move(context));
    }
    for (const Expr* value : scan.writes) {
        if (value == nullptr) return false;
        ExactRange range;
        if (evaluate(*value, noInduction, 0.0L, 0, range)) {
            foldRange(range);
            continue;
        }
        bool proven = false;
        for (const LoopContext& context : contexts) {
            if (!context.valid ||
                context.writeValueIds.count(value->nodeId) == 0) {
                continue;
            }
            ExactRange contextRange;
            if (evaluate(*value, context.counterName, context.boundMaximum,
                         context.counterBinding, contextRange)) {
                foldRange(contextRange);
                proven = true;
                break;
            }
        }
        if (!proven) return false;
    }
    const long double units =
        static_cast<long double>(loopBoundCap) * maxAbs;
    if (!std::isfinite(static_cast<double>(units)) ||
        units > 9007199254740992.0L) {
        return false;
    }
    elementBoundOut = static_cast<double>(maxAbs);
    return std::isfinite(elementBoundOut);
}

}  // namespace

bool proveExactF64ArrayReduction(const Program& program,
                                 const SemaResult& sema,
                                 std::uint32_t receiverBinding,
                                 std::int64_t maxTrips,
                                 double& elementBoundOut) {
    long double bound = 0.0L;
    if (!proveExactF64ElementBound(program, sema, receiverBinding, maxTrips,
                                   bound)) {
        elementBoundOut = 0.0;
        return false;
    }
    elementBoundOut = static_cast<double>(bound);
    return std::isfinite(elementBoundOut);
}

}  // namespace detail

}  // namespace cp3
