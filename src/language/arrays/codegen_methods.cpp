// =============================================================================
// src/language/arrays/codegen_methods.cpp - the regular-array method surface
// (docs/language-spec/09-arrays-strings.md): mutation, callback iteration,
// searching, slicing, the in-place mutators, `for...of` and `for await`.
//
// detail::ArrayEmitter (generator.h) holds the static entry points; Generator
// friends it for the private emitters it drives. The lowering calls the
// runtime extras in cp3/array_extras.hpp with the element type from sema;
// callback methods lower the arrow with the element type as its parameter
// context. A callback may also be a named function (the runtime takes any
// callable), and a type the element or the result has no C++ spelling is
// reported as a type error instead of being lowered.
// =============================================================================
#include "detail/generator/generator.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "detail/generator/cpp_writer.h"
#include "detail/generator/family.h"
#include "detail/generator/mangle.h"
#include "detail/parallel/parallel.h"
#include "detail/expr/pattern_emitter.h"
#include "detail/generator/type_map.h"
#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_types.hpp"

namespace cp3 {

using namespace detail;

namespace {

// The arrow argument at `index`, or null: the caller reports the unsupported
// non-arrow form (a named function callback is not lowered).
const ArrowFunction* arrowArg(const CallExpr& c, std::size_t index) {
    if (index >= c.arguments.size() || !c.arguments[index]) return nullptr;
    const Expr* arg = c.arguments[index].get();
    if (arg->kind != NodeKind::ArrowFunction) return nullptr;
    return static_cast<const ArrowFunction*>(arg);
}

bool isOneOf(const std::string& prop, const char* const* names,
             std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        if (prop == names[i]) return true;
    }
    return false;
}

template <std::size_t N>
bool isOneOf(const std::string& prop, const char* const (&names)[N]) {
    return isOneOf(prop, names, N);
}

bool numericValueType(const Type& type) {
    return type.kind == TypeKind::F64 || isNativeType(type);
}

bool pureNumericExpr(const SemaResult& sema,
                     const std::unordered_map<std::uint32_t, double>& constants,
                     const Expr& expr,
                     const std::unordered_set<std::uint32_t>& parameters) {
    switch (expr.kind) {
        case NodeKind::NumberLiteral:
            return true;
        case NodeKind::Identifier: {
            const auto binding = sema.resolvedBindings.find(expr.nodeId);
            if (binding == sema.resolvedBindings.end()) return false;
            return parameters.contains(binding->second) ||
                   constants.contains(binding->second);
        }
        case NodeKind::UnaryExpr: {
            const auto& unary = static_cast<const UnaryExpr&>(expr);
            return (unary.op == UnaryOp::Negate || unary.op == UnaryOp::Plus) &&
                   unary.operand &&
                   pureNumericExpr(sema, constants, *unary.operand, parameters);
        }
        case NodeKind::BinaryExpr: {
            const auto& binary = static_cast<const BinaryExpr&>(expr);
            switch (binary.op) {
                case BinaryOp::Add: case BinaryOp::Subtract:
                case BinaryOp::Multiply: case BinaryOp::Divide:
                case BinaryOp::Modulo: case BinaryOp::Equal:
                case BinaryOp::NotEqual: case BinaryOp::StrictEqual:
                case BinaryOp::StrictNotEqual: case BinaryOp::LessThan:
                case BinaryOp::GreaterThan: case BinaryOp::LessThanEqual:
                case BinaryOp::GreaterThanEqual: case BinaryOp::BitAnd:
                case BinaryOp::BitOr: case BinaryOp::BitXor:
                case BinaryOp::ShiftLeft: case BinaryOp::ShiftRight:
                case BinaryOp::UnsignedShiftRight:
                    return binary.left && binary.right &&
                           pureNumericExpr(sema, constants, *binary.left, parameters) &&
                           pureNumericExpr(sema, constants, *binary.right, parameters);
                default:
                    return false;
            }
        }
        default:
            return false;
    }
}

bool pureArrow(const SemaResult& sema,
               const std::unordered_map<std::uint32_t, double>& constants,
               const ArrowFunction& arrow,
               std::size_t arity) {
    if (arrow.isAsync || !arrow.body || arrow.params.size() != arity)
        return false;
    std::unordered_set<std::uint32_t> parameters;
    for (const auto& param : arrow.params) {
        if (!param || param->isRest || param->optional || param->defaultValue ||
            !param->name || param->name->kind != NodeKind::Identifier)
            return false;
        parameters.insert(param->nodeId);
    }
    // The result expression: the body itself for an expression arrow, or the
    // single `return <expr>;` of a block arrow. Either form lowers to the
    // same templated lambda at the fused call site, and the fused runtime's
    // deferred-throw machinery preserves eager exception order for both, so
    // admitting the one-statement block costs no observable behavior.
    const Expr* result = nullptr;
    if (arrow.expressionBody) {
        if (arrow.body->kind == NodeKind::BlockStatement) return false;
        result = static_cast<const Expr*>(arrow.body.get());
    } else {
        if (arrow.body->kind != NodeKind::BlockStatement) return false;
        const auto& block = static_cast<const BlockStatement&>(*arrow.body);
        if (block.body.size() != 1 || !block.body.front() ||
            block.body.front()->kind != NodeKind::ReturnStatement)
            return false;
        const auto& ret =
            static_cast<const ReturnStatement&>(*block.body.front());
        if (!ret.argument) return false;
        result = ret.argument.get();
    }
    return pureNumericExpr(sema, constants, *result, parameters);
}

bool pureMapFilterReduce(const SemaResult& sema,
                         const std::unordered_map<std::uint32_t, double>& constants,
                         const CallExpr& reduce,
                         const MemberExpr& reduceMember,
                         const CallExpr*& filter, const MemberExpr*& filterMember,
                         const CallExpr*& map, const MemberExpr*& mapMember,
                         const ArrowFunction*& mapFn,
                         const ArrowFunction*& filterFn,
                         const ArrowFunction*& reduceFn) {
    if (reduceMember.property != "reduce" || reduce.arguments.size() != 2 ||
        !reduce.arguments[1]) return false;
    // A fused call evaluates its seed before visiting the input. Only admit
    // a literal or a known numeric constant, whose read cannot have effects.
    const Expr& seed = *reduce.arguments[1];
    if (seed.kind != NodeKind::NumberLiteral &&
        (seed.kind != NodeKind::Identifier ||
         !pureNumericExpr(sema, constants, seed, {}))) return false;
    const Expr* filterExpr = reduceMember.object.get();
    if (!filterExpr || filterExpr->kind != NodeKind::CallExpr) return false;
    filter = static_cast<const CallExpr*>(filterExpr);
    if (!filter->callee || filter->callee->kind != NodeKind::MemberExpr)
        return false;
    filterMember = static_cast<const MemberExpr*>(filter->callee.get());
    if (filterMember->property != "filter" || !filterMember->object) return false;
    const Expr* mapExpr = filterMember->object.get();
    if (!mapExpr || mapExpr->kind != NodeKind::CallExpr) return false;
    map = static_cast<const CallExpr*>(mapExpr);
    if (!map->callee || map->callee->kind != NodeKind::MemberExpr)
        return false;
    mapMember = static_cast<const MemberExpr*>(map->callee.get());
    if (mapMember->property != "map" || !mapMember->object ||
        map->arguments.size() != 1 || filter->arguments.size() != 1)
        return false;
    mapFn = arrowArg(*map, 0);
    filterFn = arrowArg(*filter, 0);
    reduceFn = arrowArg(reduce, 0);
    if (!mapFn || !filterFn || !reduceFn ||
        !pureArrow(sema, constants, *mapFn, 1) ||
        !pureArrow(sema, constants, *filterFn, 1) ||
        !pureArrow(sema, constants, *reduceFn, 2))
        return false;
    const Type* sourceType = sema.typeOf(mapMember->object->nodeId);
    const Type* mappedType = sema.typeOf(map->nodeId);
    const Type* accumulatorType = sema.typeOf(reduce.nodeId);
    const Type* initialType = sema.typeOf(reduce.arguments[1]->nodeId);
    if (!sourceType || !mappedType || !accumulatorType || !initialType)
        return false;
    const Type& source = *sourceType;
    const Type& mapped = *mappedType;
    const Type& accumulator = *accumulatorType;
    const Type& initial = *initialType;
    return source.kind == TypeKind::Array && mapped.kind == TypeKind::Array &&
           !source.parts.empty() && !mapped.parts.empty() &&
           numericValueType(source.parts.front()) &&
           numericValueType(mapped.parts.front()) &&
           numericValueType(accumulator) && numericValueType(initial);
}

// -----------------------------------------------------------------------------
// Conservative purity scan for the generic fused chains below. This is a
// fail-closed whitelist over the arrow body (expression body, or a block
// holding the single `return <expr>;`): literals, parameters and const
// bindings, pure operators, reads through non-class values, object/array/
// template construction from pure parts, and calls to the pure `Math.*`
// surface only (src/std/math/codegen.cpp's list minus `random`). Anything
// else - assignments or updates anywhere (captured state included), any
// other call, `new`, `await`, nested arrows, `this`, member/index reads on
// class-typed values (accessors could run user code), spread, weak links -
// rejects the callback, so the chain keeps today's unfused emission.
// Reads are limited to the arrow's parameters, numeric const bindings,
// folded static initializers, enum namespaces and `const` symbols: a
// callback therefore cannot read (let alone write) the receiver array or
// any other mutable state, which is what makes the fused one-pass callback
// order unobservable. A sema FunctionEffects entry, when present, is an
// additional veto (`!pure` rejects) on top of this scan.
// -----------------------------------------------------------------------------
bool fusePureMathFn(const std::string& name) {
    static const char* const kPureMath[] = {
        "sqrt", "abs", "floor", "ceil", "round", "trunc", "cbrt", "log",
        "log2", "log10", "sin", "cos", "tan", "asin", "acos", "atan", "sinh",
        "cosh", "tanh", "asinh", "acosh", "atanh", "exp", "log1p", "sign",
        "pow", "min", "max", "gcd", "lcm", "clamp", "lerp", "atan2", "hypot"};
    return isOneOf(name, kPureMath);
}

bool fuseReadableObjectType(const Type* type) {
    if (!type) return false;
    switch (type->kind) {
        case TypeKind::Array:
        case TypeKind::Boolean:
        case TypeKind::Enum:
        case TypeKind::Literal:
        case TypeKind::Native:
        case TypeKind::F64:
        case TypeKind::Nullable:
        case TypeKind::Object:
        case TypeKind::String:
        case TypeKind::TypeParam:
        case TypeKind::Union:
            return true;
        default:
            return false;
    }
}

bool fusePureExpr(const SemaResult& sema,
                  const std::unordered_map<std::uint32_t, double>& constants,
                  const Expr& expr,
                  const std::unordered_set<std::uint32_t>& parameters) {
    switch (expr.kind) {
        case NodeKind::NumberLiteral:
        case NodeKind::StringLiteral:
        case NodeKind::BoolLiteral:
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
        case NodeKind::RegExpLiteral:
            return true;
        case NodeKind::Identifier: {
            const auto binding = sema.resolvedBindings.find(expr.nodeId);
            if (binding == sema.resolvedBindings.end()) return false;
            const std::uint32_t decl = binding->second;
            if (parameters.contains(decl) || constants.contains(decl) ||
                sema.staticInitializers.contains(decl) ||
                sema.constEnums.contains(decl))
                return true;
            const auto sym = sema.symbols.find(decl);
            return sym != sema.symbols.end() && sym->second.isConst;
        }
        case NodeKind::MemberExpr: {
            const auto& member = static_cast<const MemberExpr&>(expr);
            if (member.optional || !member.object) return false;
            if (member.object->kind == NodeKind::Identifier &&
                static_cast<const Identifier&>(*member.object).name == "Math" &&
                sema.resolvedBindings.find(member.object->nodeId) ==
                    sema.resolvedBindings.end())
                return true;  // unbound Math namespace const reads (calls are checked below); a bound/shadowed `Math` is user code
            if (!fuseReadableObjectType(sema.typeOf(member.object->nodeId)))
                return false;
            return fusePureExpr(sema, constants, *member.object, parameters);
        }
        case NodeKind::IndexExpr: {
            const auto& index = static_cast<const IndexExpr&>(expr);
            if (index.optional || !index.object || !index.index) return false;
            if (!fuseReadableObjectType(sema.typeOf(index.object->nodeId)))
                return false;
            return fusePureExpr(sema, constants, *index.object, parameters) &&
                   fusePureExpr(sema, constants, *index.index, parameters);
        }
        case NodeKind::CallExpr: {
            const auto& call = static_cast<const CallExpr&>(expr);
            if (call.optional || !call.callee || !call.typeArgs.empty() ||
                call.callee->kind != NodeKind::MemberExpr)
                return false;
            const auto& member = static_cast<const MemberExpr&>(*call.callee);
            if (member.optional || !member.object ||
                member.object->kind != NodeKind::Identifier ||
                static_cast<const Identifier&>(*member.object).name != "Math" ||
                sema.resolvedBindings.find(member.object->nodeId) !=
                    sema.resolvedBindings.end() ||
                !fusePureMathFn(member.property))
                return false;
            for (const auto& arg : call.arguments) {
                if (!arg || arg->kind == NodeKind::SpreadElement ||
                    !fusePureExpr(sema, constants, *arg, parameters))
                    return false;
            }
            return true;
        }
        case NodeKind::UnaryExpr: {
            const auto& unary = static_cast<const UnaryExpr&>(expr);
            return unary.op != UnaryOp::Delete && unary.operand &&
                   fusePureExpr(sema, constants, *unary.operand, parameters);
        }
        case NodeKind::BinaryExpr: {
            const auto& binary = static_cast<const BinaryExpr&>(expr);
            return binary.left && binary.right &&
                   fusePureExpr(sema, constants, *binary.left, parameters) &&
                   fusePureExpr(sema, constants, *binary.right, parameters);
        }
        case NodeKind::LogicalExpr: {
            const auto& logical = static_cast<const LogicalExpr&>(expr);
            return logical.left && logical.right &&
                   fusePureExpr(sema, constants, *logical.left, parameters) &&
                   fusePureExpr(sema, constants, *logical.right, parameters);
        }
        case NodeKind::ConditionalExpr: {
            const auto& cond = static_cast<const ConditionalExpr&>(expr);
            return cond.condition && cond.whenTrue && cond.whenFalse &&
                   fusePureExpr(sema, constants, *cond.condition, parameters) &&
                   fusePureExpr(sema, constants, *cond.whenTrue, parameters) &&
                   fusePureExpr(sema, constants, *cond.whenFalse, parameters);
        }
        case NodeKind::TemplateLiteral: {
            const auto& tpl = static_cast<const TemplateLiteral&>(expr);
            for (const auto& part : tpl.expressions) {
                if (!part) return false;
                const Type* partType = sema.typeOf(part->nodeId);
                if (!partType || partType->kind == TypeKind::Class ||
                    partType->kind == TypeKind::Function)
                    return false;
                if (!fusePureExpr(sema, constants, *part, parameters))
                    return false;
            }
            return true;
        }
        case NodeKind::ArrayLiteral: {
            const auto& array = static_cast<const ArrayLiteral&>(expr);
            for (const auto& element : array.elements) {
                if (!element || element->kind == NodeKind::SpreadElement ||
                    !fusePureExpr(sema, constants, *element, parameters))
                    return false;
            }
            return true;
        }
        case NodeKind::ObjectLiteral: {
            const auto& object = static_cast<const ObjectLiteral&>(expr);
            for (const auto& prop : object.properties) {
                if (!prop || prop->isMethod || !prop->value) return false;
                if (prop->computed &&
                    (!prop->key ||
                     !fusePureExpr(sema, constants, *prop->key, parameters)))
                    return false;
                if (!fusePureExpr(sema, constants, *prop->value, parameters))
                    return false;
            }
            return true;
        }
        case NodeKind::AsExpr: {
            const auto& cast = static_cast<const AsExpr&>(expr);
            return cast.expression &&
                   fusePureExpr(sema, constants, *cast.expression, parameters);
        }
        case NodeKind::NonNullExpr: {
            const auto& nonNull = static_cast<const NonNullExpr&>(expr);
            return nonNull.expression &&
                   fusePureExpr(sema, constants, *nonNull.expression, parameters);
        }
        default:
            return false;
    }
}

bool fusePureArrow(const SemaResult& sema,
                   const std::unordered_map<std::uint32_t, double>& constants,
                   const ArrowFunction& arrow, std::size_t minParams,
                   std::size_t maxParams) {
    if (arrow.isAsync || !arrow.body || !arrow.typeParams.empty()) return false;
    if (arrow.params.size() < minParams || arrow.params.size() > maxParams)
        return false;
    if (const FunctionEffects* effects = sema.effectsOf(arrow.nodeId);
        effects && !effects->pure)
        return false;
    std::unordered_set<std::uint32_t> parameters;
    for (const auto& param : arrow.params) {
        if (!param || param->isRest || param->optional || param->defaultValue ||
            param->isRef || !param->name ||
            param->name->kind != NodeKind::Identifier)
            return false;
        parameters.insert(param->nodeId);
    }
    const Expr* result = nullptr;
    if (arrow.expressionBody) {
        if (arrow.body->kind == NodeKind::BlockStatement) return false;
        result = static_cast<const Expr*>(arrow.body.get());
    } else {
        if (arrow.body->kind != NodeKind::BlockStatement) return false;
        const auto& block = static_cast<const BlockStatement&>(*arrow.body);
        if (block.body.size() != 1 || !block.body.front() ||
            block.body.front()->kind != NodeKind::ReturnStatement)
            return false;
        const auto& ret =
            static_cast<const ReturnStatement&>(*block.body.front());
        if (!ret.argument) return false;
        result = ret.argument.get();
    }
    return result && fusePureExpr(sema, constants, *result, parameters);
}

// One pre-final chain link (a `map` or `filter` call) after fusion checks.
struct FusedStage {
    const CallExpr* call = nullptr;
    const MemberExpr* member = nullptr;
    const ArrowFunction* fn = nullptr;
    bool filter = false;
};

// The `prop(...)` call at `e`, or null (including any optional link).
const CallExpr* fusedChainCall(const Expr* e, const char* prop,
                               const MemberExpr*& member) {
    member = nullptr;
    if (!e || e->kind != NodeKind::CallExpr) return nullptr;
    const auto& call = static_cast<const CallExpr&>(*e);
    if (call.optional || !call.callee ||
        call.callee->kind != NodeKind::MemberExpr)
        return nullptr;
    const auto& mem = static_cast<const MemberExpr&>(*call.callee);
    if (mem.optional || mem.property != prop || !mem.object) return nullptr;
    member = &mem;
    return &call;
}

// A `map`/`filter` stage whose callback passes the purity scan. The
// callback may declare at most (value, index): an array parameter would
// observe the intermediate array, which fusion does not materialize.
bool fusedStage(const SemaResult& sema,
                const std::unordered_map<std::uint32_t, double>& constants,
                const Expr* e, const char* prop, FusedStage& stage) {
    const MemberExpr* member = nullptr;
    const CallExpr* call = fusedChainCall(e, prop, member);
    if (!call || call->arguments.size() != 1) return false;
    const ArrowFunction* fn = arrowArg(*call, 0);
    if (!fn || !fusePureArrow(sema, constants, *fn, 0, 2)) return false;
    stage.call = call;
    stage.member = member;
    stage.fn = fn;
    stage.filter = std::string(prop) == "filter";
    return true;
}

// A fused-loop seed must evaluate without effects of its own: a literal or
// a plain identifier read (pure callbacks cannot write a captured seed
// binding, so reading it before the loop is unobservable either way).
bool fuseSeedExpr(const Expr& seed) {
    switch (seed.kind) {
        case NodeKind::NumberLiteral:
        case NodeKind::StringLiteral:
        case NodeKind::BoolLiteral:
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
        case NodeKind::Identifier:
            return true;
        default:
            return false;
    }
}

struct FusedReduceChain {
    const Expr* source = nullptr;
    std::vector<FusedStage> pre;
    const ArrowFunction* reduceFn = nullptr;
    const Expr* seed = nullptr;
};

// `src.map(f).reduce(g, seed)` / `src.filter(p).reduce(g, seed)` /
// `src.map(f).filter(p).reduce(g, seed)`. A receiver link that does not
// itself fuse (an impure inner map/filter) simply stays the `source`
// expression: it is emitted unfused, once, and the fused tail runs over
// its elements. The reduce callback may declare (acc, value) or
// (acc, value, index); an array parameter rejects, as above. A reduce
// without an initial value never matches (its empty-input throw lives in
// the unfused runtime helper).
bool fusedReduceChain(const SemaResult& sema,
                      const std::unordered_map<std::uint32_t, double>& constants,
                      const CallExpr& c, const MemberExpr& m,
                      FusedReduceChain& out) {
    if (m.property != "reduce" || m.optional || c.optional ||
        c.arguments.size() != 2 || !c.arguments[1] || !m.object ||
        !fuseSeedExpr(*c.arguments[1]))
        return false;
    const ArrowFunction* reduceFn = arrowArg(c, 0);
    if (!reduceFn || !fusePureArrow(sema, constants, *reduceFn, 2, 3))
        return false;
    out.reduceFn = reduceFn;
    out.seed = c.arguments[1].get();
    FusedStage nearest;
    if (fusedStage(sema, constants, m.object.get(), "filter", nearest)) {
        FusedStage inner;
        if (fusedStage(sema, constants, nearest.member->object.get(), "map",
                       inner)) {
            out.pre = {inner, nearest};
            out.source = inner.member->object.get();
        } else {
            out.pre = {nearest};
            out.source = nearest.member->object.get();
        }
        return out.source != nullptr;
    }
    if (fusedStage(sema, constants, m.object.get(), "map", nearest)) {
        out.pre = {nearest};
        out.source = nearest.member->object.get();
        return out.source != nullptr;
    }
    return false;
}

const VariableDeclarator* singleBinding(const Stmt* statement, VarKind kind) {
    if (!statement || statement->kind != NodeKind::VariableDeclaration) return nullptr;
    const auto& declaration = static_cast<const VariableDeclaration&>(*statement);
    if (declaration.kind != kind || declaration.declarations.size() != 1) return nullptr;
    const auto* binding = declaration.declarations.front().get();
    return binding && binding->id && binding->id->kind == NodeKind::Identifier &&
           binding->init ? binding : nullptr;
}

std::uint32_t bindingOf(const SemaResult& sema, const Expr* expr) {
    if (!expr || expr->kind != NodeKind::Identifier) return 0;
    const auto binding = sema.resolvedBindings.find(expr->nodeId);
    return binding == sema.resolvedBindings.end() ? 0 : binding->second;
}

bool nativeI64(const Type* type) {
    return type && type->kind == TypeKind::Native && type->name == "i64";
}

const Expr* statementExpr(const StmtPtr& stmt) {
    return stmt && stmt->kind == NodeKind::expressionstatement
               ? static_cast<const expressionstatement&>(*stmt).expression.get()
               : nullptr;
}

// A single widening add, optionally after a same-width bitwise operation.
// Restrict the map to the bound element and a plain invariant scalar. In
// particular, a function call, a store or a narrowing conversion could
// throw or observe a partial sum, so none can enter the unguarded loop.
struct WideningSum {
    const Identifier* total;
    const Expr* term;
    const Identifier* mask;
    const Type* result;
};

std::optional<WideningSum> wideningSum(const SemaResult& sema,
                                       const VariableDeclaration& vd,
                                       const StmtPtr& body, const Type& elem) {
    if (vd.kind == VarKind::Var || vd.declarations.size() != 1 || !body ||
        !isNativeInteger(elem)) return {};
    const auto* item = vd.declarations.front().get();
    if (!item || !item->id || item->id->kind != NodeKind::Identifier ||
        item->type || item->init) return {};
    const Expr* expr = statementExpr(body);
    if (body->kind == NodeKind::BlockStatement) {
        const auto& statements = static_cast<const BlockStatement&>(*body).body;
        if (statements.size() != 1) return {};
        expr = statementExpr(statements.front());
    }
    if (!expr || expr->kind != NodeKind::AssignmentExpr) return {};
    const auto& assign = static_cast<const AssignmentExpr&>(*expr);
    // Assignment targets don't have a resolved read binding. The loop
    // introduces just one name and its body has no nested declarations.
    if (!assign.target || assign.target->kind != NodeKind::Identifier) return {};
    const auto& target = static_cast<const Identifier&>(*assign.target);
    if (target.name == static_cast<const Identifier&>(*item->id).name) return {};
    const Expr* rhs = assign.value.get();
    if (assign.op == AssignOp::Assign) {
        if (!rhs || rhs->kind != NodeKind::BinaryExpr) return {};
        const auto& add = static_cast<const BinaryExpr&>(*rhs);
        if (add.op != BinaryOp::Add || !bindingOf(sema, add.left.get()) ||
            static_cast<const Identifier&>(*add.left).name != target.name)
            return {};
        rhs = add.right.get();
    } else if (assign.op != AssignOp::Add) {
        return {};
    }
    if (!rhs || rhs->kind != NodeKind::CallExpr) return {};
    const auto& cast = static_cast<const CallExpr&>(*rhs);
    if (cast.optional || !cast.callee || cast.callee->kind != NodeKind::Identifier ||
        static_cast<const Identifier&>(*cast.callee).name != "parseTo" ||
        cast.typeArgs.size() != 1 || !cast.typeArgs.front() ||
        cast.arguments.size() != 1 || !cast.arguments.front()) return {};
    const auto* result = sema.typeOf(cast.nodeId);
    if (!result || !isNativeInteger(*result)) return {};
    const auto* from = nativeById(elem.name);
    const auto* to = nativeById(result->name);
    if (!from || !to || from->bits >= to->bits || to->bits < 32 ||
        to->bits > 64 || (from->isSigned && !to->isSigned)) return {};

    const Expr* term = cast.arguments.front().get();
    const Identifier* mask = nullptr;
    if (term->kind == NodeKind::BinaryExpr) {
        const auto& op = static_cast<const BinaryExpr&>(*term);
        if (op.op != BinaryOp::BitAnd && op.op != BinaryOp::BitOr &&
            op.op != BinaryOp::BitXor) return {};
        if (bindingOf(sema, op.left.get()) != item->nodeId ||
            !bindingOf(sema, op.right.get()) ||
            bindingOf(sema, op.right.get()) == item->nodeId) return {};
        mask = static_cast<const Identifier*>(op.right.get());
        const auto* type = sema.typeOf(mask->nodeId);
        if (!type || !isNativeInteger(*type) || type->name != elem.name) return {};
    } else if (bindingOf(sema, term) != item->nodeId) {
        return {};
    }
    return WideningSum{&target, term, mask, result};
}

const BinaryExpr* countedPipelineRange(
    const SemaResult& sema, const std::unordered_map<std::uint32_t, double>& constants,
    const VariableDeclarator& array, const VariableDeclarator& counter,
    const WhileStatement& loop, const VariableDeclarator& result) {
    if (!loop.condition || loop.condition->kind != NodeKind::BinaryExpr ||
        !loop.body || loop.body->kind != NodeKind::BlockStatement) return nullptr;
    const auto& limit = static_cast<const BinaryExpr&>(*loop.condition);
    if (limit.op != BinaryOp::LessThan || !limit.left || !limit.right ||
        bindingOf(sema, limit.left.get()) != counter.nodeId ||
        !nativeI64(sema.typeOf(limit.left->nodeId)) ||
        !nativeI64(sema.typeOf(limit.right->nodeId)) ||
        (limit.right->kind != NodeKind::NumberLiteral &&
         !constants.contains(bindingOf(sema, limit.right.get())))) return nullptr;

    const auto& body = static_cast<const BlockStatement&>(*loop.body).body;
    if (body.size() != 2) return nullptr;
    const Expr* push = statementExpr(body.front());
    const Expr* advance = statementExpr(body.back());
    if (!push || push->kind != NodeKind::CallExpr || !advance ||
        advance->kind != NodeKind::AssignmentExpr) return nullptr;
    const auto& increment = static_cast<const AssignmentExpr&>(*advance);
    if (increment.op != AssignOp::Assign || !increment.target ||
        increment.target->kind != NodeKind::Identifier || !increment.value ||
        increment.value->kind != NodeKind::BinaryExpr) return nullptr;
    const auto& assigned = static_cast<const Identifier&>(*increment.target);
    const auto& counterName = static_cast<const Identifier&>(*counter.id);
    const auto& add = static_cast<const BinaryExpr&>(*increment.value);
    if (assigned.name != counterName.name || add.op != BinaryOp::Add ||
        bindingOf(sema, add.left.get()) != counter.nodeId || !add.right ||
        add.right->kind != NodeKind::NumberLiteral ||
        static_cast<const NumberLiteral&>(*add.right).raw != "1") return nullptr;

    const auto& append = static_cast<const CallExpr&>(*push);
    if (!append.callee || append.callee->kind != NodeKind::MemberExpr ||
        append.arguments.size() != 1 ||
        bindingOf(sema, append.arguments.front().get()) != counter.nodeId) return nullptr;
    const auto& pushMember = static_cast<const MemberExpr&>(*append.callee);
    if (pushMember.property != "push" || pushMember.optional ||
        bindingOf(sema, pushMember.object.get()) != array.nodeId) return nullptr;

    if (result.init->kind != NodeKind::CallExpr) return nullptr;
    const auto& reduce = static_cast<const CallExpr&>(*result.init);
    if (!reduce.callee || reduce.callee->kind != NodeKind::MemberExpr) return nullptr;
    const auto& reduceMember = static_cast<const MemberExpr&>(*reduce.callee);
    const CallExpr* filter = nullptr;
    const MemberExpr* filterMember = nullptr;
    const CallExpr* map = nullptr;
    const MemberExpr* mapMember = nullptr;
    const ArrowFunction* mapFn = nullptr;
    const ArrowFunction* filterFn = nullptr;
    const ArrowFunction* reduceFn = nullptr;
    if (!pureMapFilterReduce(sema, constants, reduce, reduceMember, filter,
                             filterMember, map, mapMember, mapFn, filterFn, reduceFn) ||
        bindingOf(sema, mapMember->object.get()) != array.nodeId) return nullptr;
    const Type* source = sema.typeOf(mapMember->object->nodeId);
    return nativeI64(&source->parts.front()) ? &limit : nullptr;
}

}  // namespace

void Generator::emitTopLevelStatements(const Program& program, std::string& decls,
                                       std::string& defs, std::string& mainBody) {
    const bool canStream = !scaleMode_ && std::none_of(
        program.body.begin(), program.body.end(), [](const StmtPtr& statement) {
            return statement && statement->kind == NodeKind::ExportDeclaration;
        });
    std::optional<std::unordered_map<std::uint32_t, std::size_t>> useCounts;
    for (std::size_t i = 0; i < program.body.size(); ++i) {
        if (!program.body[i]) continue;
        streamedPipelineRange_ = nullptr;
        if (canStream && i >= 2 && i + 1 < program.body.size() &&
            program.body[i]->kind == NodeKind::WhileStatement) {
            const auto* array = singleBinding(program.body[i - 2].get(), VarKind::Const);
            const auto* counter = singleBinding(program.body[i - 1].get(), VarKind::Let);
            const auto* result = singleBinding(program.body[i + 1].get(), VarKind::Const);
            if (array && counter && result && array->init->kind == NodeKind::ArrayLiteral &&
                static_cast<const ArrayLiteral&>(*array->init).elements.empty()) {
                const auto* range = countedPipelineRange(sema_, numericConstBindings_,
                    *array, *counter, static_cast<const WhileStatement&>(*program.body[i]), *result);
                if (range) {
                    if (!useCounts) {
                        useCounts.emplace();
                        for (const auto& binding : sema_.resolvedBindings) {
                            ++(*useCounts)[binding.second];
                        }
                    }
                    // The append receiver and map receiver are the only uses.
                    // An alias or later observation requires the actual array.
                    if ((*useCounts)[array->nodeId] == 2) {
                        streamedPipelineRange_ = range;
                        ++i;
                    }
                }
            }
        }
        emitTopLevel(*program.body[i], decls, defs, mainBody);
        streamedPipelineRange_ = nullptr;
    }
}

// The callback set (`map` / `filter` / `reduce` / `find` / `findIndex` /
// `some` / `every`): each arrow lowers with its parameter context.
std::string detail::ArrayEmitter::callbackText(Generator& g, const CallExpr& c,
                                               const MemberExpr& m,
                                               const CppInfo& ec,
                                               const std::string& recvText) {
    const std::string& prop = m.property;
    const ArrowFunction* cb = arrowArg(c, 0);
    // The C++ spelling of the receiver for the third callback parameter. The
    // runtime adapter passes the same handle it is iterating.
    const std::string arrayCpp = "::cp3::runtime::Array<" + ec.cpp + ">";
    const std::vector<std::string> callbackContext = {ec.cpp, "double",
                                                      arrayCpp};
    // A named function (or a function-typed binding) is a callback too: the
    // runtime takes any callable, so the function's own C++ signature is
    // used and the element type is not a parameter context.
    const Expr* fn = nullptr;
    if (cb == nullptr) {
        fn = (c.arguments.size() > 0 && c.arguments[0]) ? c.arguments[0].get()
                                                         : nullptr;
        if (fn == nullptr) {
            // No callback at all: sema reports the arity mismatch, and the
            // diagnostic is repeated here so the call never lowers to a
            // runtime call with a missing argument.
            g.reportCodegenError(c, diagcode::kArityMismatch,
                                 "arity mismatch: expected 1, got 0 arguments");
            return "0.0";
        }
    }
    if (prop == "map") {
        // The result array's element type: the callback's return type.
        const Type resultElem = arrayElemOf(g.effectiveType(c));
        CppInfo rc;
        if (!arrayElementInfo(resultElem, rc)) {
            g.reportArrayElementType(resultElem, c, "the result of map()");
            return "0.0";
        }
        const std::string call =
            cb != nullptr ? g.emitArrow(*cb, callbackContext) : g.expr(*fn);
        return "::cp3::runtime::arrayMap<" + rc.cpp + ">(" + recvText + ", " +
               call + ")";
    }
    if (prop == "flatMap") {
        // The callback returns an array; its element is the flattened result's
        // element (`U[]` for `(value) => U[]`).
        const Type resultElem = arrayElemOf(g.effectiveType(c));
        CppInfo rc;
        if (!arrayElementInfo(resultElem, rc)) {
            g.reportArrayElementType(resultElem, c,
                                     "the result of flatMap()");
            return "0.0";
        }
        const std::string call =
            cb != nullptr ? g.emitArrow(*cb, callbackContext) : g.expr(*fn);
        return "::cp3::runtime::arrayFlatMap<" + rc.cpp + ">(" + recvText +
               ", " + call + ")";
    }
    if (prop == "forEach") {
        const std::string call =
            cb != nullptr ? g.emitArrow(*cb, callbackContext) : g.expr(*fn);
        return "::cp3::runtime::arrayForEach<" + ec.cpp + ">(" + recvText +
               ", " + call + ")";
    }
    if (prop == "reduce" || prop == "reduceRight") {
        // The accumulator parameter has the fold's result type: the initial
        // value's when given, the element's otherwise (a no-initial fold seeds
        // from the first element, JS-style). The accumulator is a plain value
        // (not an array element), so any type with a C++ spelling fits.
        const bool right = prop == "reduceRight";
        const CppInfo rc = classify(g.effectiveType(c));
        if (!rc.representable || rc.shape == Shape::Void) {
            g.reportTypeError(c, "type mismatch: the result of " + prop +
                                 "() has no C++ spelling");
            return "0.0";
        }
        const std::string fold =
            cb != nullptr
                ? g.emitArrow(*cb, {rc.cpp, ec.cpp, "double", arrayCpp})
                : g.expr(*fn);
        const std::string base = right ? "arrayReduceRight" : "arrayReduce";
        if (c.arguments.size() > 1 && c.arguments[1]) {
            return "::cp3::runtime::" + base + "<" + rc.cpp + ">(" + recvText +
                   ", " + fold + ", " + g.expr(*c.arguments[1]) + ")";
        }
        // A no-initial fold keeps the element type as the accumulator type
        // (JS seeds the accumulator with the first element), so a callback
        // that returns another type cannot be typed: the program is
        // ill-typed, not a missing feature (the rule TypeScript's `reduce`
        // overload follows).
        if (rc.cpp != ec.cpp) {
            g.reportTypeError(c, "type mismatch: a reduce without an initial "
                                 "value keeps the element type '" +
                                 describe(ec.type) + "' as the accumulator "
                                 "type, but the callback returns '" +
                                 describe(rc.type) + "'");
            return "0.0";
        }
        return "::cp3::runtime::" + base + "NoInit<" + rc.cpp + ">(" + recvText +
               ", " + fold + ")";
    }
    const char* fnName = nullptr;
    if (prop == "filter") fnName = "arrayFilter";
    else if (prop == "find") fnName = "arrayFind";
    else if (prop == "findLast") fnName = "arrayFindLast";
    else if (prop == "findIndex") fnName = "arrayFindIndex";
    else if (prop == "findLastIndex") fnName = "arrayFindLastIndex";
    else if (prop == "some") fnName = "arraySome";
    else if (prop == "every") fnName = "arrayEvery";
    if (fnName == nullptr) return std::string();
    const std::string call =
        cb != nullptr ? g.emitArrow(*cb, callbackContext) : g.expr(*fn);
    return "::cp3::runtime::" + std::string(fnName) + "<" + ec.cpp + ">(" +
           recvText + ", " + call + ")";
}

// The dispatch: returns "" when the member is not a regular-array method this
// unit lowers (the caller keeps its own lowering path).
std::string detail::ArrayEmitter::methodCall(Generator& g, const CallExpr& c,
                                             const MemberExpr& m) {
    if (!m.object) return std::string();
    static const char* const kCallbacks[] = {
        "map",     "flatMap", "filter", "reduce",    "reduceRight", "find",
        "findLast", "findIndex", "findLastIndex", "some", "every",
        "forEach"};
    static const char* const kSimple[] = {
        "push", "pop", "unshift", "shift", "unique", "shuffle",
        "indexOf", "lastIndexOf", "includes", "binarySearch", "slice", "flat",
        "at", "toReversed", "splice", "concat", "reverse", "keys",
        "values", "entries", "toSpliced", "with", "copyWithin", "toString"};
    const std::string& prop = m.property;
    if (prop == "reduce") {
        const CallExpr* filter = nullptr;
        const MemberExpr* filterMember = nullptr;
        const CallExpr* map = nullptr;
        const MemberExpr* mapMember = nullptr;
        const ArrowFunction* mapFn = nullptr;
        const ArrowFunction* filterFn = nullptr;
        const ArrowFunction* reduceFn = nullptr;
        if (pureMapFilterReduce(g.sema_, g.numericConstBindings_, c, m,
                                filter, filterMember, map,
                                mapMember, mapFn, filterFn, reduceFn)) {
            const Type sourceElem = arrayElemOf(g.effectiveType(*mapMember->object));
            const CppInfo sourceInfo = classify(sourceElem);
            const CppInfo mapInfo = classify(arrayElemOf(g.effectiveType(*map)));
            const CppInfo accInfo = classify(g.effectiveType(c));
            const std::string source = g.familyReceiverText(
                *mapMember->object, sourceElem, c);
            const std::string arguments = g.emitArrow(*mapFn, {sourceInfo.cpp}) +
                ", " + g.emitArrow(*filterFn, {mapInfo.cpp}) + ", " +
                g.emitArrow(*reduceFn, {accInfo.cpp, mapInfo.cpp}) + ", " +
                g.expr(*c.arguments[1]) + ")";
            if (const auto* range = g.streamedPipelineRange_) {
                const std::string cursor = g.expr(*range->left);
                const std::string bound = g.expr(*range->right);
                const std::string start = g.freshLabel("range_start_");
                const std::string end = g.freshLabel("range_end_");
                return "([&]() { const std::int64_t " + start + " = " + cursor +
                    "; const std::int64_t " + end + " = " + bound + "; if (" +
                    start + " < " + end + ") " + cursor + " = " + end +
                    "; return ::cp3::runtime::rangeMapFilterReduce<" + accInfo.cpp +
                    ">(" + start + ", " + end + ", " + arguments + "; }())";
            }
            return "::cp3::runtime::arrayMapFilterReduce<" + accInfo.cpp + ">(" +
                   source + ", " + arguments;
        }
    }
    // Generic fused chains beyond the pure-numeric path above:
    // `src.map(f).reduce(g, seed)`, `src.filter(p).reduce(g, seed)`,
    // `src.map(f).filter(p).reduce(g, seed)` (broader purity/types),
    // `src.map(f).filter(p)` and `src.filter(p).map(f)` (one materialized
    // result). Intermediate CallExpr nodes occur only as the next link's
    // receiver, so no intermediate array is ever assigned, stored,
    // returned or escaped; fusion emits no intermediate materialization
    // and the final result keeps the unfused type/spelling. The whole
    // chain is admitted only when every callback is a simple arrow passing
    // fusePureArrow (no writes, no non-Math calls, no receiver access, no
    // array parameter), no link is optional, and the reduce seed is a
    // literal/identifier - anything else is NO-GO and falls through to the
    // unfused runtime helpers unchanged.
    //
    // Callback order: the fused one-pass loop interleaves stages, which
    // is observable only through side effects - excluded by the scan
    // (pure bodies cannot write captured state or the receiver, and read
    // only parameters/consts). Exception precedence still matches the
    // eager passes: a first-stage throw propagates at once, and a
    // later-stage throw first finishes the remaining first-stage calls
    // (results discarded) before rethrowing - the same deferred order the
    // runtime helper implements, inlined here for the indexed-callback
    // and materialized shapes it does not cover. Exact-arity reduce
    // chains reuse that helper directly (identity callback for the
    // missing stage). Callback invocation for a stage passes a prefix of
    // (value, index[, stage index after a filter]) matching the declared
    // parameter count, exactly as the runtime callbacks adapters do.
    //
    // Reserve: reduce-final chains build no output array. The
    // materialized results keep today's filter behavior (geometric
    // growth, no reserve): reserving the input length would over-allocate
    // for sparse filters, and the exact kept count is not known here.
    if (!g.streamedPipelineRange_) {
        auto fuseValueCall = [](const std::string& fnVar, const ArrowFunction* fn,
                                const std::string& value, const std::string& index) {
            std::string text = fnVar + "(";
            if (!fn->params.empty()) text += value;
            if (fn->params.size() > 1) text += ", " + index;
            return text + ")";
        };
        auto fuseReduceCall = [](const std::string& fnVar, const ArrowFunction* fn,
                                 const std::string& accVar, const std::string& value,
                                 const std::string& index) {
            std::string text = fnVar + "(";
            if (!fn->params.empty()) text += accVar;
            if (fn->params.size() > 1) text += ", " + value;
            if (fn->params.size() > 2) text += ", " + index;
            return text + ")";
        };
        auto fuseFinish = [&](const std::string& fnVar, const ArrowFunction* fn,
                              const std::string& srcVar, const std::string& iVar) {
            const std::string jVar = g.freshLabel("fuse_j_");
            return "for (std::size_t " + jVar + " = " + iVar + " + 1; " + jVar +
                   " < " + srcVar + "->size(); ++" + jVar + ") { (void)" +
                   fuseValueCall(fnVar, fn, "(*" + srcVar + ")[" + jVar + "]",
                                 "static_cast<double>(" + jVar + ")") +
                   "; }";
        };
        auto fuseStageContext = [](const CppInfo& in) {
            return std::vector<std::string>{
                in.cpp, "double", "::cp3::runtime::Array<" + in.cpp + ">"};
        };

        if (prop == "reduce") {
            FusedReduceChain chain;
            if (fusedReduceChain(g.sema_, g.numericConstBindings_, c, m, chain)) {
                const Type sourceType = g.effectiveType(*chain.source);
                const Type sourceElem = arrayElemOf(sourceType);
                CppInfo sourceInfo;
                const CppInfo accInfo = classify(g.effectiveType(c));
                bool ok = sourceType.kind == TypeKind::Array &&
                          !g.isStackValueArray(*chain.source) &&
                          !detail::isParallelRunType(sourceType) &&
                          arrayElementInfo(sourceElem, sourceInfo) &&
                          accInfo.representable && accInfo.shape != Shape::Void;
                CppInfo stageInInfo[2];
                CppInfo stageOutInfo[2];
                if (ok) {
                    stageInInfo[0] = sourceInfo;
                    for (std::size_t s = 0; s < chain.pre.size(); ++s) {
                        const Type callType =
                            g.effectiveType(*chain.pre[s].call);
                        if (callType.kind != TypeKind::Array ||
                            !arrayElementInfo(arrayElemOf(callType),
                                               stageOutInfo[s])) {
                            ok = false;
                            break;
                        }
                        if (s + 1 < chain.pre.size())
                            stageInInfo[s + 1] = stageOutInfo[s];
                    }
                }
                if (ok) {
                    const CppInfo& lastOut =
                        stageOutInfo[chain.pre.size() - 1];
                    g.needsTypedArray_ = true;
                    const std::string source = g.familyReceiverText(
                        *chain.source, sourceElem, c);
                    bool exact = chain.reduceFn->params.size() == 2;
                    for (const FusedStage& stage : chain.pre)
                        exact = exact && stage.fn->params.size() == 1;
                    if (exact) {
                        std::string mapText =
                            "[](const auto& cp3_fuse_v) { return cp3_fuse_v; }";
                        std::string predText =
                            "[](const auto& cp3_fuse_v) { return true; }";
                        for (std::size_t s = 0; s < chain.pre.size(); ++s) {
                            const FusedStage& stage = chain.pre[s];
                            if (stage.filter) {
                                predText = g.emitArrow(
                                    *stage.fn, {stageInInfo[s].cpp});
                            } else {
                                mapText = g.emitArrow(
                                    *stage.fn, {stageInInfo[s].cpp});
                            }
                        }
                        const std::string reduceText = g.emitArrow(
                            *chain.reduceFn, {accInfo.cpp, lastOut.cpp});
                        return "::cp3::runtime::arrayMapFilterReduce<" +
                               accInfo.cpp + ">(" + source + ", " + mapText +
                               ", " + predText + ", " + reduceText + ", " +
                               g.expr(*chain.seed) + ")";
                    }
                    if (chain.pre.size() == 1) {
                        const FusedStage& stage = chain.pre.front();
                        const std::string srcVar = g.freshLabel("fuse_src_");
                        const std::string iVar = g.freshLabel("fuse_i_");
                        const std::string accVar = g.freshLabel("fuse_acc_");
                        const std::string stageFnVar = stage.filter
                            ? g.freshLabel("fuse_pred_")
                            : g.freshLabel("fuse_map_");
                        const std::string reduceFnVar =
                            g.freshLabel("fuse_reduce_");
                        const std::string elemText =
                            "(*" + srcVar + ")[" + iVar + "]";
                        const std::string iIdx =
                            "static_cast<double>(" + iVar + ")";
                        std::string keepDecl;
                        std::string body;
                        if (stage.filter) {
                            const std::string kfVar = g.freshLabel("fuse_kf_");
                            const std::string keepVar =
                                g.freshLabel("fuse_keep_");
                            const std::string keepIdx =
                                "static_cast<double>(" + keepVar + ")";
                            keepDecl = "std::size_t " + keepVar + " = 0; ";
                            body = "bool " + kfVar + " = static_cast<bool>(" +
                                   fuseValueCall(stageFnVar, stage.fn,
                                                 elemText, iIdx) +
                                   ")" +
                                   "; if (" + kfVar + ") { try { " + accVar +
                                   " = " +
                                   fuseReduceCall(reduceFnVar, chain.reduceFn,
                                                  accVar, elemText, keepIdx) +
                                   "; } catch (...) { " +
                                   fuseFinish(stageFnVar, stage.fn, srcVar,
                                              iVar) +
                                   " throw; } ++" + keepVar + "; }";
                        } else {
                            const std::string mvVar = g.freshLabel("fuse_mv_");
                            body = "auto " + mvVar + " = " +
                                   fuseValueCall(stageFnVar, stage.fn,
                                                 elemText, iIdx) +
                                   "; try { " + accVar + " = " +
                                   fuseReduceCall(reduceFnVar, chain.reduceFn,
                                                  accVar, mvVar, iIdx) +
                                   "; } catch (...) { " +
                                   fuseFinish(stageFnVar, stage.fn, srcVar,
                                              iVar) +
                                   " throw; }";
                        }
                        const std::vector<std::string> reduceCtx = {
                            accInfo.cpp, lastOut.cpp, "double",
                            "::cp3::runtime::Array<" + lastOut.cpp + ">"};
                        return "([&]{ auto " + srcVar + " = " + source + "; " +
                               accInfo.cpp + " " + accVar + " = " +
                               g.expr(*chain.seed) + "; auto " + stageFnVar +
                               " = " +
                               g.emitArrow(*stage.fn,
                                           fuseStageContext(stageInInfo[0])) +
                               "; auto " + reduceFnVar + " = " +
                               g.emitArrow(*chain.reduceFn, reduceCtx) + "; " +
                               keepDecl + "for (std::size_t " + iVar +
                               " = 0; " + iVar + " < " + srcVar +
                               "->size(); ++" + iVar + ") { " + body +
                               " } return " + accVar + "; }())";
                    }
                }
            }
        }

        if (prop == "filter" && !c.optional && !m.optional &&
            c.arguments.size() == 1) {
            FusedStage mapStage;
            const ArrowFunction* predFn = arrowArg(c, 0);
            if (predFn &&
                fusePureArrow(g.sema_, g.numericConstBindings_, *predFn, 0, 2) &&
                fusedStage(g.sema_, g.numericConstBindings_, m.object.get(),
                           "map", mapStage)) {
                const Expr* source = mapStage.member->object.get();
                const Type sourceType = g.effectiveType(*source);
                const Type sourceElem = arrayElemOf(sourceType);
                const Type mappedType = g.effectiveType(*mapStage.call);
                const Type mappedElem = arrayElemOf(mappedType);
                CppInfo sourceInfo;
                CppInfo mappedInfo;
                if (sourceType.kind == TypeKind::Array &&
                    mappedType.kind == TypeKind::Array &&
                    !g.isStackValueArray(*source) &&
                    !detail::isParallelRunType(sourceType) &&
                    arrayElementInfo(sourceElem, sourceInfo) &&
                    arrayElementInfo(mappedElem, mappedInfo)) {
                    g.needsTypedArray_ = true;
                    const std::string srcVar = g.freshLabel("fuse_src_");
                    const std::string outVar = g.freshLabel("fuse_out_");
                    const std::string iVar = g.freshLabel("fuse_i_");
                    const std::string mapFnVar = g.freshLabel("fuse_map_");
                    const std::string predFnVar = g.freshLabel("fuse_pred_");
                    const std::string mvVar = g.freshLabel("fuse_mv_");
                    const std::string kfVar = g.freshLabel("fuse_kf_");
                    const std::string elemText =
                        "(*" + srcVar + ")[" + iVar + "]";
                    const std::string iIdx = "static_cast<double>(" + iVar + ")";
                    const std::string body =
                        "auto " + mvVar + " = " +
                        fuseValueCall(mapFnVar, mapStage.fn, elemText, iIdx) +
                        "; bool " + kfVar + " = false; try { " + kfVar +
                        " = static_cast<bool>(" +
                        fuseValueCall(predFnVar, predFn, mvVar, iIdx) + ")" +
                        "; } catch (...) { " +
                        fuseFinish(mapFnVar, mapStage.fn, srcVar, iVar) +
                        " throw; } if (" + kfVar + ") " + outVar +
                        "->push_back(" + mvVar + ");";
                    return "([&]{ auto " + srcVar + " = " +
                           g.familyReceiverText(*source, sourceElem, c) +
                           "; auto " + outVar +
                           " = ::cp3::runtime::makeArray<" + mappedInfo.cpp +
                           ">(); auto " + mapFnVar + " = " +
                           g.emitArrow(*mapStage.fn,
                                       fuseStageContext(sourceInfo)) +
                           "; auto " + predFnVar + " = " +
                           g.emitArrow(*predFn, fuseStageContext(mappedInfo)) +
                           "; for (std::size_t " + iVar + " = 0; " + iVar +
                           " < " + srcVar + "->size(); ++" + iVar + ") { " +
                           body + " } return " + outVar + "; }())";
                }
            }
        }

        if (prop == "map" && !c.optional && !m.optional &&
            c.arguments.size() == 1) {
            FusedStage predStage;
            const ArrowFunction* mapFn = arrowArg(c, 0);
            if (mapFn &&
                fusePureArrow(g.sema_, g.numericConstBindings_, *mapFn, 0, 2) &&
                fusedStage(g.sema_, g.numericConstBindings_, m.object.get(),
                           "filter", predStage)) {
                const Expr* source = predStage.member->object.get();
                const Type sourceType = g.effectiveType(*source);
                const Type sourceElem = arrayElemOf(sourceType);
                const Type mappedElem = arrayElemOf(g.effectiveType(c));
                CppInfo sourceInfo;
                CppInfo mappedInfo;
                if (sourceType.kind == TypeKind::Array &&
                    !g.isStackValueArray(*source) &&
                    !detail::isParallelRunType(sourceType) &&
                    arrayElementInfo(sourceElem, sourceInfo) &&
                    arrayElementInfo(mappedElem, mappedInfo)) {
                    g.needsTypedArray_ = true;
                    const std::string srcVar = g.freshLabel("fuse_src_");
                    const std::string outVar = g.freshLabel("fuse_out_");
                    const std::string iVar = g.freshLabel("fuse_i_");
                    const std::string predFnVar = g.freshLabel("fuse_pred_");
                    const std::string mapFnVar = g.freshLabel("fuse_map_");
                    const std::string kfVar = g.freshLabel("fuse_kf_");
                    const std::string keepVar = g.freshLabel("fuse_keep_");
                    const std::string elemText =
                        "(*" + srcVar + ")[" + iVar + "]";
                    const std::string iIdx = "static_cast<double>(" + iVar + ")";
                    const std::string keepIdx =
                        "static_cast<double>(" + keepVar + ")";
                    const std::string body =
                        "bool " + kfVar + " = static_cast<bool>(" +
                        fuseValueCall(predFnVar, predStage.fn, elemText, iIdx) +
                        ")" +
                        "; if (" + kfVar + ") { try { " + outVar +
                        "->push_back(" +
                        fuseValueCall(mapFnVar, mapFn, elemText, keepIdx) +
                        "); } catch (...) { " +
                        fuseFinish(predFnVar, predStage.fn, srcVar, iVar) +
                        " throw; } ++" + keepVar + "; }";
                    return "([&]{ auto " + srcVar + " = " +
                           g.familyReceiverText(*source, sourceElem, c) +
                           "; auto " + outVar +
                           " = ::cp3::runtime::makeArray<" + mappedInfo.cpp +
                           ">(); std::size_t " + keepVar + " = 0; auto " +
                           predFnVar + " = " +
                           g.emitArrow(*predStage.fn,
                                       fuseStageContext(sourceInfo)) +
                           "; auto " + mapFnVar + " = " +
                           g.emitArrow(*mapFn, fuseStageContext(sourceInfo)) +
                           "; for (std::size_t " + iVar + " = 0; " + iVar +
                           " < " + srcVar + "->size(); ++" + iVar + ") { " +
                           body + " } return " + outVar + "; }())";
                }
            }
        }
    }
    const bool callback = isOneOf(prop, kCallbacks);
    if (!callback && !isOneOf(prop, kSimple)) {
        return std::string();
    }
    const Type recv = g.effectiveType(*m.object);
    if (recv.kind != TypeKind::Array) return std::string();
    const Type elem = arrayElemOf(recv);
    CppInfo ec;
    if (!arrayElementInfo(elem, ec)) {
        // The receiver's element type has no C++ spelling: the method cannot
        // be lowered, and the diagnostic says why (the same one the array's
        // own declaration reports).
        g.reportArrayElementType(elem, c, "an array method");
        return "0.0";
    }
    g.needsTypedArray_ = true;
    const std::string recvText = g.familyReceiverText(*m.object, elem, c);
    if (callback) return callbackText(g, c, m, ec, recvText);

    // Each simple method's arguments are emitted against their own
    // parameter slot, never against the caller's `expected_` (the slot the
    // whole call sits in). An element-valued argument (the push/unshift
    // value, a search value, a splice/concat item, ...) takes the element
    // type - mirroring arrayLiteralText's per-element emission, so a
    // literal into an arm-(e) union element wraps in its `in_place_type`
    // alternative - and an index/count argument takes no expectation at
    // all, so an outer union expectation cannot wrap the index literal.
    auto argTyped = [&c, &g](std::size_t i,
                             const std::optional<Type>& slot) -> std::string {
        if (i >= c.arguments.size() || !c.arguments[i]) return std::string();
        const std::optional<Type> saved = g.expected_;
        g.expected_ = slot;
        std::string text = g.expr(*c.arguments[i]);
        g.expected_ = saved;
        return text;
    };
    auto argElem = [&argTyped, &elem](std::size_t i) -> std::string {
        return argTyped(i, elem);
    };
    auto argIndex = [&argTyped](std::size_t i) -> std::string {
        return argTyped(i, std::nullopt);
    };
    if (prop == "push" || prop == "unshift") {
        if (!c.arguments.empty() &&
            (c.arguments.size() > 1 ||
             (c.arguments.front() && c.arguments.front()->kind == NodeKind::SpreadElement))) {
            const auto expected = g.expected_;
            g.expected_ = elem;
            const std::string items = g.spreadListText(elem, c.arguments);
            g.expected_ = expected;
            return "([&]{ auto cp3_target = " + recvText +
                   "; return ::cp3::runtime::arrayInsertItems(cp3_target, " + items +
                   (prop == "unshift" ? ", true" : ", false") + "); }())";
        }
        const char* fn = prop == "push" ? "arrayPush" : "arrayUnshift";
        // The pushed/unshifted value is an element: emit it against the
        // element type (as the multi-argument branch above does through
        // `expected_ = elem`, and as array-literal elements are emitted),
        // so a numeric literal into a heterogeneous union element wraps
        // in its `in_place_type` alternative instead of reaching
        // `arrayPush<E>` as a bare double.
        const std::string value = argElem(0);
        // A proven private byte array (support/core/narrow_arrays.cpp):
        // the pushed value narrows checked into the uint8_t storage.
        // `unshift` never reaches here for a narrowed receiver (the
        // proof admits single-arg `push` only).
        if (prop == "push" && !g.intOn() &&
            m.object->kind == NodeKind::Identifier) {
            const auto& recvId = static_cast<const Identifier&>(*m.object);
            const auto binding = g.sema_.resolvedBindings.find(recvId.nodeId);
            if (binding != g.sema_.resolvedBindings.end() &&
                g.narrowU8ArrayDecls_.count(binding->second) != 0) {
                return "::cp3::runtime::arrayPush<std::uint8_t>(" + recvText +
                       ", ::cp3::runtime::checked::narrow<std::uint8_t>(" +
                       value + ", \"u8\"))";
            }
        }
        return "::cp3::runtime::" + std::string(fn) + "<" + ec.cpp + ">(" +
               recvText + ", " + value + ")";
    }
    if (prop == "pop" || prop == "shift") {
        const char* fn = prop == "pop" ? "arrayPop" : "arrayShift";
        return "::cp3::runtime::" + std::string(fn) + "<" + ec.cpp + ">(" +
               recvText + ")";
    }
    if (prop == "unique" || prop == "shuffle") {
        const char* fn = prop == "unique" ? "arrayUnique" : "arrayShuffle";
        return "::cp3::runtime::" + std::string(fn) + "<" + ec.cpp + ">(" +
               recvText + ")";
    }
    if (prop == "indexOf" || prop == "includes" || prop == "binarySearch" ||
        prop == "lastIndexOf") {
        const char* fn = prop == "indexOf"   ? "arrayIndexOf"
                         : prop == "includes" ? "arrayIncludes"
                         : prop == "lastIndexOf" ? "arrayLastIndexOf"
                                                 : "arrayBinarySearch";
        std::string out = "::cp3::runtime::" + std::string(fn) + "<" + ec.cpp +
                          ">(" + recvText + ", " + argElem(0);
        if (c.arguments.size() > 1) out += ", " + argIndex(1);
        return out + ")";
    }
    if (prop == "splice") {
        if (c.arguments.size() < 2) {
            g.reportCodegenError(c, diagcode::kArityMismatch,
                                 "arity mismatch: splice() takes at least 2 "
                                 "arguments (start, deleteCount)");
            return "0.0";
        }
        std::string items = "std::vector<" + ec.cpp + ">{";
        for (std::size_t i = 2; i < c.arguments.size(); ++i) {
            if (i > 2) items += ", ";
            items += argElem(i);
        }
        items += "}";
        return "::cp3::runtime::arraySplice<" + ec.cpp + ">(" + recvText +
               ", " + argIndex(0) + ", " + argIndex(1) + ", " + items + ")";
    }
    if (prop == "toSpliced") {
        if (c.arguments.size() < 2) {
            g.reportCodegenError(c, diagcode::kArityMismatch,
                                 "arity mismatch: toSpliced() takes at least 2 "
                                 "arguments (start, deleteCount)");
            return "0.0";
        }
        std::string items = "std::vector<" + ec.cpp + ">{";
        for (std::size_t i = 2; i < c.arguments.size(); ++i) {
            if (i > 2) items += ", ";
            items += argElem(i);
        }
        items += "}";
        return "::cp3::runtime::arrayToSpliced<" + ec.cpp + ">(" + recvText +
               ", " + argIndex(0) + ", " + argIndex(1) + ", " + items + ")";
    }
    if (prop == "with") {
        return "::cp3::runtime::arrayWith<" + ec.cpp + ">(" + recvText + ", " +
               argIndex(0) + ", " + argElem(1) + ")";
    }
    if (prop == "copyWithin") {
        std::string out = "::cp3::runtime::arrayCopyWithin<" + ec.cpp + ">(" +
                          recvText + ", " + argIndex(0) + ", " + argIndex(1);
        if (c.arguments.size() > 2) out += ", " + argIndex(2);
        return out + ")";
    }
    if (prop == "concat") {
        std::string rest = "std::vector<" + ec.cpp + ">{";
        for (std::size_t i = 0; i < c.arguments.size(); ++i) {
            if (i > 0) rest += ", ";
            rest += argElem(i);
        }
        rest += "}";
        return "::cp3::runtime::arrayConcat<" + ec.cpp + ">(" + recvText +
               ", " + rest + ")";
    }
    if (prop == "reverse") {
        return "::cp3::runtime::arrayReverse<" + ec.cpp + ">(" + recvText + ")";
    }
    if (prop == "keys") {
        return "::cp3::runtime::arrayKeys<" + ec.cpp + ">(" + recvText + ")";
    }
    if (prop == "values") {
        return "::cp3::runtime::arrayValues<" + ec.cpp + ">(" + recvText + ")";
    }
    if (prop == "entries") {
        g.needsTuple_ = true;
        return "::cp3::runtime::arrayEntries<" + ec.cpp + ">(" + recvText + ")";
    }
    if (prop == "slice") {
        std::string out =
            "::cp3::runtime::arraySlice<" + ec.cpp + ">(" + recvText;
        // TS `slice(start?, end?)`: `undefined` for an optional position is
        // "the default applies" (JS ToIntegerOrInfinity: NaN -> 0 for start,
        // nullopt -> to the end). Trailing `undefined`s are dropped.
        std::vector<const Expr*> args;
        for (const auto& a : c.arguments) {
            const Expr* e = a.get();
            if (!e) { args.push_back(nullptr); continue; }
            args.push_back(e);
        }
        while (!args.empty() && args.back() != nullptr &&
               args.back()->kind == NodeKind::UndefinedLiteral) {
            args.pop_back();
        }
        std::size_t undefinedAt = 0;
        for (const Expr* e : args) {
            if (!e) { out += ", 0.0"; continue; }
            if (e->kind == NodeKind::UndefinedLiteral) {
                // The first undefined slot is `start` (double: JS NaN -> 0),
                // any later one is `end` (optional<double>: nullopt -> end).
                out += undefinedAt == 0
                           ? ", std::numeric_limits<double>::quiet_NaN()"
                           : ", std::nullopt";
                ++undefinedAt;
                continue;
            }
            // A slice bound is an index operand, not an element: clear
            // the caller's expectation while emitting it (see argIndex).
            const std::optional<Type> savedExpected = g.expected_;
            g.expected_.reset();
            const std::string argText = g.expr(*e);
            g.expected_ = savedExpected;
            out += ", " + argText;
        }
        return out + ")";
    }
    if (prop == "at") {
        return "::cp3::runtime::arrayElementAt<" + ec.cpp + ">(" + recvText +
               ", " + argIndex(0) + ")";
    }
    if (prop == "toReversed") {
        return "::cp3::runtime::arrayToReversed<" + ec.cpp + ">(" + recvText +
               ")";
    }
    if (prop == "toString") {
        if (!c.arguments.empty()) {
            g.reportCodegenError(c, diagcode::kArityMismatch,
                                 "arity mismatch: expected 0, got " +
                                     std::to_string(c.arguments.size()) +
                                     " arguments");
            return "0.0";
        }
        // JS `Array.prototype.toString` is `join(",")` with nested arrays
        // recursed and null/undefined elements rendered empty: the runtime
        // helper owns that element text (`arrayToString` in
        // cp3/array_extras.hpp), so `join` and console printing keep their
        // own spellings untouched.
        return "::cp3::runtime::arrayToString<" + ec.cpp + ">(" + recvText +
               ")";
    }
    // `flat(depth?)`: one level by default (JS); a literal depth peels that
    // many levels by nesting `arrayFlat` calls. An array whose elements are
    // not arrays has nothing to flatten, and JS returns a copy of the
    // receiver.
    if (prop == "flat") {
        int depth = 1;
        if (!c.arguments.empty() && c.arguments.front() &&
            c.arguments.front()->kind == NodeKind::NumberLiteral) {
            depth = static_cast<int>(
                static_cast<NumberLiteral&>(*c.arguments.front()).value);
        }
        if (depth < 0) depth = 0;
        if (depth == 0 || elem.kind != TypeKind::Array) {
            return "::cp3::runtime::arrayFromArray<" + ec.cpp + ">(" + recvText +
                   ")";
        }
        // Peel `depth` layers: each `arrayFlat` drops one.
        std::string text = recvText;
        Type inner = elem;
        for (int i = 0; i < depth && inner.kind == TypeKind::Array; ++i) {
            CppInfo ic;
            if (!arrayElementInfo(arrayElemOf(inner), ic)) {
                g.reportArrayElementType(arrayElemOf(inner), c,
                                         "a flattened array");
                return "0.0";
            }
            text = "::cp3::runtime::arrayFlat<" + ic.cpp + ">(" + text + ")";
            inner = arrayElemOf(inner);
        }
        return text;
    }
    // Not a method this unit lowers: return "" and let the caller keep its
    // own lowering path (also the path every unhandled prop takes).
    return std::string();
}

// The `for...of` source: the element type the loop binds and the C++ type of
// one element. False when the source is not one cp3 can walk - an array whose
// element type has no C++ spelling, or a source with no iterator surface (the
// JSC proposal defers the iterator protocol, so only arrays and strings are
// walkable today).
bool detail::ArrayEmitter::forOfSource(Generator& g, const ForOfStatement& f,
                                       CppInfo& ec, bool& isString) {
    const Type source = f.right ? g.effectiveType(*f.right) : Type::unknown();
    isString = source.kind == TypeKind::String;
    if (isString) {
        // A string source walks its UTF-8 code points (the JS for-of order;
        // docs 09: cp3 strings are UTF-8, so the element is a whole
        // character, not a byte).
        ec = classify(Type::string());
        return true;
    }
    if (source.kind == TypeKind::Array) {
        const Type elem = arrayElemOf(source);
        if (arrayElementInfo(elem, ec)) return true;
        // cp3 has no dynamic array, so an element type with no C++ spelling
        // is a type error, not a missing feature.
        g.reportTypeError(f, "type mismatch: an array cannot hold elements of "
                             "type '" + describe(elem) + "'");
        return false;
    }

    g.reportTypeError(f, "type mismatch: for-of needs an array or a string");
    return false;
}

// The assignment a `for...of` loop makes to a target that is not a binding: a
// member field or an array element (`for (box.value of a)`,
// `for (out[0] of a)`). The ordinary assignment lowering owns the spelling,
// so the loop reuses it with the loop's element as the assigned value.
std::string detail::ArrayEmitter::forOfTargetAssign(Generator& g,
                                                    const Node& target,
                                                    const std::string& item) {
    // The value the assignment stores: the loop's element, spelled as the
    // C++ local the range-for binds.
    AssignmentExpr assign(target.span);
    assign.op = AssignOp::Assign;
    assign.value = std::make_unique<Identifier>(target.span, item);
    if (target.kind == NodeKind::MemberExpr) {
        const auto& member = static_cast<const MemberExpr&>(target);
        // A class/interface field write, then a structural object's field
        // write - the same order the ordinary assignment uses.
        if (std::string w = g.emitModelAssign(assign, member); !w.empty()) {
            return w;
        }
        return g.emitMemberAssign(assign, member);
    }
    if (target.kind == NodeKind::IndexExpr) {
        return g.familyIndexWriteText(static_cast<const IndexExpr&>(target),
                                      item);
    }
    return std::string();
}

// `for (const x of a)`: over a regular array or a string; the binding takes
// the element type. The source handle is bound to a named local before the
// range-for: iterating `*(temporary Ref)` lets the backing vector die at the
// end of the range-init full-expression (a use-after-free seen as
// std::bad_alloc).
//
// `awaitValues` is the `for await` form: every bound value is awaited, so
// the binding takes the AWAITED value (a promise resolves to its value, D41)
// and the await needs a coroutine to suspend in.
void detail::ArrayEmitter::forOfImpl(Generator& g, const ForOfStatement& f,
                                     const std::string& jsLabel,
                                     std::string& out, int indent,
                                     bool awaitValues) {
    if (g.intOn()) g.intFail();
    const auto* vd = f.left && f.left->kind == NodeKind::VariableDeclaration
                         ? static_cast<const VariableDeclaration*>(f.left.get())
                         : nullptr;
    CppInfo ec;
    bool isString = false;
    if (!forOfSource(g, f, ec, isString)) {
        line(out, indent, "/* CP3401: the for-of source is not walkable */");
        return;
    }
    const Type elem = ec.type;
    // The awaited value: a promise resolves to its value, anything else is its
    // own value (D41).
    Type bound = elem;
    if (awaitValues && isPromiseType(elem)) bound = promiseValue(elem);
    const CppInfo bc = classify(bound);
    if (awaitValues && !bc.representable) {
        g.reportTypeError(f, "type mismatch: the awaited value of for await "
                             "has no C++ spelling");
        line(out, indent, "/* for await: unsupported element type */");
        return;
    }
    // The await suspends, so it needs a coroutine (an `async function` body
    // or the top level).
    if (awaitValues && !g.awaitContextOk(f)) {
        line(out, indent, "/* for await: no coroutine to suspend in */");
        return;
    }
    if (!isString) g.needsTypedArray_ = true;
    const std::string recv = g.familyReceiverText(*f.right, elem, f);
    const Type srcType =
        f.right ? g.effectiveType(*f.right) : Type::unknown();
    // A parallel.run result is a by-value `std::array<R, N>`: ranging over it
    // directly is what the marker walk needs (the regular Array handle needs
    // the pointer dereference below instead).
    const bool isParallelRun = detail::isParallelRunType(srcType);
    const std::string item = "cp3_item" + std::to_string(g.uniqueCounter_++);
    const std::string range = "cp3_range" + std::to_string(g.uniqueCounter_++);
    if (!awaitValues && !isParallelRun && srcType.kind == TypeKind::Array &&
        vd && !g.intOn() && !g.activeLoopInt64_.active &&
        !g.hasValueBinding("parseTo") && !g.functions_.contains("parseTo") &&
        !g.importBindings_.contains("parseTo")) {
        if (const auto sum = wideningSum(g.sema_, *vd, f.body, elem)) {
            const auto plain = [&](const Identifier& id, const Type& type) {
                const auto slot = g.lookup(id.name);
                return slot && !slot->cell && isNativeInteger(slot->type) &&
                       slot->type.name == type.name && g.int64ReadText(id.name).empty();
            };
            const auto& id = static_cast<const Identifier&>(*vd->declarations.front()->id);
            if (plain(*sum->total, *sum->result) && (!sum->mask || plain(*sum->mask, elem)) &&
                id.name != "parseTo" && g.int64ReadText(id.name).empty()) {
                const std::string total = g.expr(*sum->total);
                g.pushScope();
                g.declare(id.name, elem);
                const std::string projection = g.expr(*sum->term);
                g.popScope();
                line(out, indent, "{");
                line(out, indent + 1, "auto " + range + " = " + recv + ";");
                line(out, indent + 1, "::cp3::runtime::checked::wideningSum<" +
                     ec.cpp + ">(*" + range + ", " + total + ", [&](" + ec.cpp +
                     " " + mapIdent(id.name) + ") -> " + ec.cpp + " { return " +
                     projection + "; });");
                line(out, indent, "}");
                return;
            }
        }
    }
    const std::string breakLabel = g.freshLabel("forof_end_");
    const std::string continueLabel = g.freshLabel("forof_next_");
    // The range expression can itself be a temporary array handle (an array
    // literal builds a fresh `makeArray(...)`): keep the handle in the C++20
    // init-statement so its storage outlives the loop. Iterating the handle
    // directly would read freed storage under `/std:c++20` (the P2718R0
    // lifetime extension is C++23 only).
    g.pushFlowFrame(true, breakLabel, continueLabel, jsLabel);
    g.pushScope();
    // A string walks its code points; an array its elements (through the
    // handle's vector).
    // A simple synchronous string binding consumes exactly one group. Its
    // cursor owns the original bytes and constructs the CP3 binding directly,
    // so neither source reassignment nor saving a bound string can alias it.
    // Keep coroutine, top-level (possibly async), destructuring and assignment
    // targets on the existing eager path.
    const bool streamString = isString && !awaitValues && !g.inAsyncBody_ &&
                              g.nestingDepth_ > 0 && vd &&
                              vd->declarations.size() == 1 &&
                              vd->declarations[0] && vd->declarations[0]->id &&
                              vd->declarations[0]->id->kind == NodeKind::Identifier;
    if (isString) g.needsString_ = true;
    if (streamString) {
        line(out, indent, "for (::cp3::runtime::strings::CodePointCursor " +
                          range + "{" + recv + "}; " + range + ".hasNext();) {");
    } else {
        const std::string rangeInit = isString
            ? "auto " + range + " = ::cp3::runtime::strings::codePoints(" + recv + ")"
            : "auto " + range + " = " + recv;
        line(out, indent, "for (" + rangeInit + "; " + ec.cpp + " " + item + " : " +
                         (isString || isParallelRun ? range : "*" + range) + ") {");
    }
    // The bound value: the element itself, or its awaited form.
    const std::string valueText = streamString ? range + ".next()" :
        awaitValues ? "(co_await ::cp3::runtime::awaitValue(" + item + "))" : item;
    if (vd != nullptr) {
        const std::string cv = (vd->kind == VarKind::Const) ? "const " : "";
        for (const auto& declPtr : vd->declarations) {
            const VariableDeclarator* d = declPtr.get();
            if (d == nullptr || !d->id) continue;
            if (d->id->kind == NodeKind::Identifier) {
                const std::string name =
                    mapIdent(static_cast<const Identifier&>(*d->id).name);
                std::optional<Type> bt = g.bindingType(*d);
                if (!bt) bt = bound;
                const CppInfo ci = classify(*bt);
                // An element type only the array-element gate can spell
                // (e.g. `$network:WebSocket` in `wss.clients()`) has no
                // `classify` spelling: fall back to the gate's spelling
                // when the bound value is the element itself.
                const std::string fallbackCpp =
                    bc.representable
                        ? bc.cpp
                        : (awaitValues && isPromiseType(elem) ? "auto"
                                                              : ec.cpp);
                line(out, indent + 1,
                     cv + (ci.representable ? ci.cpp : fallbackCpp) + " " +
                         name + " = " + valueText + ";");
                g.declare(static_cast<const Identifier&>(*d->id).name, bt);
            } else {
                std::optional<Type> bt = g.resolvedBindingType(*d);
                if (!bt) bt = bound;
                PatternEmitter(g).emitBindings(*d->id, valueText, bt, out,
                                               indent + 1);
            }
        }
    } else if (f.left && isPatternNode(*f.left)) {
        PatternEmitter(g).emitBindings(*f.left, valueText, bound, out, indent + 1);
    } else {
        // A target that is not a binding: the loop assigns the element to it
        // (a field or an element); any other target is ill-typed.
        const std::string assign =
            f.left ? forOfTargetAssign(g, *f.left, valueText) : std::string();
        if (assign.empty()) {
            g.reportTypeError(f, "type mismatch: the for-of target must be a "
                                 "binding, a field or an array element");
            line(out, indent + 1,
                 "/* CP3401: the for-of target is not an assignment target */");
        } else {
            line(out, indent + 1, assign + ";");
        }
    }
    if (f.body) g.emitBranch(*f.body, out, indent + 1);
    line(out, indent + 1, continueLabel + ": ;");
    line(out, indent, "}");
    g.popScope();
    g.popFlowFrame();
    line(out, indent, breakLabel + ": ;");
}

void detail::ArrayEmitter::forOf(Generator& g, const ForOfStatement& f,
                                 const std::string& jsLabel, std::string& out,
                                 int indent) {
    forOfImpl(g, f, jsLabel, out, indent, /*awaitValues=*/false);
}

// `for await (const x of a)`: the same loop, with every bound value awaited.
// The await needs a coroutine to suspend in, so the form is only legal inside
// an `async function` or at the top level.
void detail::ArrayEmitter::forAwait(Generator& g, const ForOfStatement& f,
                                    const std::string& jsLabel, std::string& out,
                                    int indent) {
    forOfImpl(g, f, jsLabel, out, indent, /*awaitValues=*/true);
}

}  // namespace cp3
