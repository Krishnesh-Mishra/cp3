// =============================================================================
// src/codegen/src/emit/stmt.cpp - codegen statement lowering (STYLE.md §8).
//
// Statements, blocks and control flow: variable declarations (including the
// M1 type spelling / nullish folding), if/while/do/for, return (with the
// void-vs-valued signature check), break/continue, and nested function
// declarations (lowered to local closures). Every statement kind the parser
// produces has a lowering; an unknown kind is an internal error.
// =============================================================================
#include "detail/generator/generator.h"
#include "detail/class/structural_walk.h"

#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/family.h"
#include "detail/generator/mangle.h"
#include "detail/expr/pattern_emitter.h"
#include "detail/generator/type_map.h"
#include "detail/worker/worker.h"

namespace cp3 {

using namespace detail;

namespace {

// A function declared inside a block lowers to a local closure: C++ has no
// nested function definitions. A fully typed signature uses a `std::function`
// variable so the closure can be hoisted (and call itself); a generic or
// deduced-return signature keeps a plain generic lambda.
struct LocalFunction {
    const FunctionDeclaration* fd = nullptr;
    bool viaStdFunction = false;
    std::string ret;
    std::string name;
    std::vector<std::string> paramTypes;
    Type retType;
};

// A declared tuple's C++ spelling. `classify` keeps the all-primitive gate for
// ordinary tuple values, but a declaration whose elements are records or class
// handles is still a `std::tuple` of those handles.
std::optional<CppInfo> tupleDeclaredInfo(const Type& t) {
    std::string cpp;
    if (!isTupleType(t) || !tupleCpp(t, cpp)) return std::nullopt;
    CppInfo info;
    info.shape = Shape::Object;
    info.representable = true;
    info.cpp = cpp;
    info.type = t;
    return info;
}

// Sema's permissive "not statically known" marker (`$ambient`), which the
// `object` annotation resolves to. A declaration spelled `object` stores
// whatever its initializer holds.
bool isAmbientDeclared(const Type& t) {
    return t.kind == TypeKind::Object && t.name == "$ambient";
}

// Whether a `catch (e)` binding is ever referenced in the handler body.
// Drives `emitTry`'s skip of the `.asError()` materialization: when the
// binding is provably unused the generated `catch` can omit the
// `fromCurrentException().asError()` line entirely. The scan fails closed
// -- it reports "referenced" on ANY doubt, so the emitted code keeps the
// historical spelling whenever a reference cannot be ruled out:
//   * every identifier read or write of the name counts, at any depth
//     (nested arrows/functions included: the walk descends into frames,
//     so a closure capturing the binding counts as a reference);
//   * a nested declaration binding the same name (a shadow, a pattern
//     binding, a nested `catch` param) counts -- reads of the shadow are
//     indistinguishable from reads of the catch binding at this level;
//   * any node kind the structural walk does not descend into (classes,
//     `as`/`!` expressions, enums, ...) counts -- its subtree is unscanned;
//   * frame parameters with destructuring patterns and nested `catch`
//     clauses with pattern params count, because the walk does not visit
//     the defaults those patterns can carry.
class CatchBindingUseScan final : public detail::StructuralWalk {
public:
    bool referenced(const Node& body, const std::string& name) {
        name_ = name;
        referenced_ = false;
        walk(body);
        return referenced_;
    }

protected:
    bool onNode(const Node& n) override {
        if (referenced_) return true;
        switch (n.kind) {
            // Kinds the structural walk descends into.
            case NodeKind::Identifier:
            case NodeKind::FunctionDeclaration:
            case NodeKind::ArrowFunction:
            case NodeKind::TemplateLiteral:
            case NodeKind::ArrayLiteral:
            case NodeKind::ObjectLiteral:
            case NodeKind::SpreadElement:
            case NodeKind::WeakExpr:
            case NodeKind::MemberExpr:
            case NodeKind::IndexExpr:
            case NodeKind::CallExpr:
            case NodeKind::NewExpr:
            case NodeKind::UnaryExpr:
            case NodeKind::UpdateExpr:
            case NodeKind::BinaryExpr:
            case NodeKind::LogicalExpr:
            case NodeKind::AwaitExpr:
            case NodeKind::RangeExpr:
            case NodeKind::ConditionalExpr:
            case NodeKind::AssignmentExpr:
            case NodeKind::expressionstatement:
            case NodeKind::BlockStatement:
            case NodeKind::VariableDeclaration:
            case NodeKind::IfStatement:
            case NodeKind::SwitchStatement:
            case NodeKind::ReturnStatement:
            case NodeKind::ThrowStatement:
            case NodeKind::LabeledStatement:
            case NodeKind::ExportDeclaration:
            case NodeKind::WhileStatement:
            case NodeKind::DoWhileStatement:
            case NodeKind::ForStatement:
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement:
            case NodeKind::TryStatement:
            // Binding-pattern nodes (reached via `visitPattern`).
            case NodeKind::ArrayPattern:
            case NodeKind::ObjectPattern:
            case NodeKind::AssignmentPattern:
            case NodeKind::RestElement:
            // Leaves with no child nodes to scan.
            case NodeKind::NumberLiteral:
            case NodeKind::StringLiteral:
            case NodeKind::BoolLiteral:
            case NodeKind::NullLiteral:
            case NodeKind::UndefinedLiteral:
            case NodeKind::RegExpLiteral:
            case NodeKind::ThisExpr:
            case NodeKind::EmptyStatement:
            case NodeKind::BreakStatement:
            case NodeKind::ContinueStatement:
                break;
            default:
                // Not descended into by the walk (or entirely unknown):
                // its subtree could reference the binding unseen.
                referenced_ = true;
                return true;
        }
        if (n.kind == NodeKind::ArrowFunction ||
            n.kind == NodeKind::FunctionDeclaration) {
            const ParamList& params =
                n.kind == NodeKind::ArrowFunction
                    ? static_cast<const ArrowFunction&>(n).params
                    : static_cast<const FunctionDeclaration&>(n).params;
            for (const auto& p : params) {
                if (!plainParamName(p.get())) {
                    referenced_ = true;
                    return true;
                }
            }
        } else if (n.kind == NodeKind::TryStatement) {
            const auto& ts = static_cast<const TryStatement&>(n);
            if (ts.handler && ts.handler->param &&
                ts.handler->param->kind != NodeKind::Identifier) {
                referenced_ = true;
                return true;
            }
        } else if (n.kind == NodeKind::ObjectLiteral) {
            for (const auto& prop :
                 static_cast<const ObjectLiteral&>(n).properties) {
                // A shorthand/method property with no value node could
                // read its key as the binding; the walk would not see it.
                if (!prop || !prop->value) {
                    referenced_ = true;
                    return true;
                }
            }
        }
        return false;
    }

    void readIdentifier(const Identifier& id) override {
        if (id.name == name_) referenced_ = true;
    }

    void writeIdentifier(const Identifier& id) override {
        if (id.name == name_) referenced_ = true;
    }

    void bindNames(const std::vector<std::string>& names, bool) override {
        for (const std::string& name : names) {
            if (name == name_) {
                referenced_ = true;
                return;
            }
        }
    }

private:
    // A parameter name the walk fully accounts for: a plain identifier, or
    // a rest element wrapping one. A destructuring pattern can carry
    // default expressions the walk never visits, so it fails closed.
    static bool plainParamName(const Parameter* p) {
        if (p == nullptr || !p->name) return false;
        if (p->name->kind == NodeKind::Identifier) return true;
        if (p->name->kind == NodeKind::RestElement) {
            const auto& rest = static_cast<const RestElement&>(*p->name);
            return rest.argument &&
                   rest.argument->kind == NodeKind::Identifier;
        }
        return false;
    }

    std::string name_;
    bool referenced_ = false;
};

bool catchBindingReferenced(const Node& body, const std::string& name) {
    CatchBindingUseScan scan;
    return scan.referenced(body, name);
}

bool isMoveNameChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_';
}

// Wraps each `(name, replacement)` binding occurrence in already-emitted
// call text with its replacement (`std::move(name)`), for the proven
// last-use transfers of escape_analysis.cpp. This is a pure text rewrite
// over the emitted statement: the caller has already established, by node
// id, that the named binding's sole read in the unit is this direct call
// argument, so its emitted name occurs exactly once, as a value operand of
// the argument list. Every name is revalidated here and skipped on any
// doubt (fail closed to the copying spelling):
//   * the name must occur exactly once as a whole identifier token -- a
//     second occurrence (a duplicated argument text, a callee or member
//     name collision, a string literal) means the emitted shape is not
//     the plain single-evaluation argument list the proof was read for;
//   * the token must sit in a value position: preceded (past blanks) by
//     `(`, `,`, `{`, `=`, `?`, `:` (but not `::`, a qualified name), or `[`,
//     and not followed by `(`, `.`, or `[` (callee/member/index shapes
//     must never be rewritten). Address-of (`&name`), dereference-bare
//     (`*name`), truthiness (`!name`), and string-literal occurrences all
//     fail the preceding-character gate.
std::string applyLastUseMoves(
    std::string text,
    const std::vector<std::pair<std::string, std::string>>& moves) {
    for (const auto& move : moves) {
        const std::string& name = move.first;
        if (name.empty()) continue;
        std::size_t found = std::string::npos;
        std::size_t count = 0;
        for (std::size_t at = text.find(name); at != std::string::npos;
             at = text.find(name, at + name.size())) {
            const bool leftOk =
                at == 0 || !isMoveNameChar(text[at - 1]);
            const std::size_t end = at + name.size();
            const bool rightOk =
                end >= text.size() || !isMoveNameChar(text[end]);
            if (!leftOk || !rightOk) continue;
            ++count;
            found = at;
        }
        if (count != 1) continue;
        std::size_t before = found;
        while (before > 0 && (text[before - 1] == ' ' ||
                              text[before - 1] == '\t')) {
            --before;
        }
        if (before > 0) {
            const char prev = text[before - 1];
            if (prev == ':' && before > 1 && text[before - 2] == ':') {
                continue;
            }
            if (prev != '(' && prev != ',' && prev != '{' && prev != '=' &&
                prev != '?' && prev != ':' && prev != '[') {
                continue;
            }
        }
        std::size_t after = found + name.size();
        while (after < text.size() &&
               (text[after] == ' ' || text[after] == '\t')) {
            ++after;
        }
        if (after < text.size() && (text[after] == '(' ||
                                    text[after] == '.' ||
                                    text[after] == '[')) {
            continue;
        }
        text.replace(found, name.size(), move.second);
    }
    return text;
}

// Declaration sinking in async bodies (#44 subset). A `let`/`const` local
// declared before an `await` and first read after it occupies a coroutine
// frame slot for the whole suspension. When the initializer is pure, its
// inputs are provably unchanged across the window, and nothing in the
// window can observe the binding or run user code, the declaration can
// move to just before its first read: the initializer then evaluates
// after the suspension with the same value, and the slot is not live
// across it. Every condition fails closed (any doubt keeps the original
// point); the caller additionally gates on `inAsyncBody_`, the block
// statement shape, a single plain declarator, a scalar binding type, and
// the absence of every special declarator spelling. The helpers below
// collect the purity proof and scan one candidate window statement; the
// block loop in `stmt()` computes and applies the decisions.

// The bindings a pure initializer reads, by sema binding id and by name
// (write targets are not recorded in `resolvedBindings`, so the window
// scan matches writes by name as well as by id -- see writeIdentifier).
// `resolved` keeps the (binding, name) pairing the sets lose: the caller
// needs it to tell a module-scope input from a same-spelled local.
struct SinkPureInputs {
    std::unordered_set<std::uint32_t> bindings;
    std::unordered_set<std::string> names;
    std::vector<std::pair<std::uint32_t, std::string>> resolved;
};

// Whether `e` is a pure initializer expression: literals, read-only
// identifiers, and arithmetic/logical combinations of those. Calls,
// constructions, member/index reads (getters), awaits, conditionals,
// assignments, updates and every other shape reject. Division, modulo,
// power, shifts and `in`/`instanceof` reject too: their C++ forms can
// trap, are undefined on some operands, or call runtime helpers, so
// moving them across a suspension could move an exception point. Every
// identifier must resolve through sema (an unresolved read cannot be
// tracked), must not be the declared binding itself, and must not resolve
// to a function binding. Module-scope inputs are subtracted by the caller
// (this free helper has no Generator program/env to judge them by): a
// `let`/`var` global can be rewritten by another coroutine while this one
// is suspended, invisibly to any textual window scan.
bool sinkPureExpr(const Expr& e, const SemaResult& sema,
                  std::uint32_t targetBinding, SinkPureInputs& inputs) {
    switch (e.kind) {
        case NodeKind::NumberLiteral:
        case NodeKind::StringLiteral:
        case NodeKind::BoolLiteral:
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
            return true;
        case NodeKind::Identifier: {
            const auto& id = static_cast<const Identifier&>(e);
            const auto resolved = sema.resolvedBindings.find(id.nodeId);
            if (resolved == sema.resolvedBindings.end()) return false;
            if (resolved->second == targetBinding) return false;
            const auto symbol = sema.symbols.find(resolved->second);
            if (symbol != sema.symbols.end() && symbol->second.isFunction) {
                return false;
            }
            inputs.bindings.insert(resolved->second);
            inputs.names.insert(id.name);
            inputs.resolved.emplace_back(resolved->second, id.name);
            return true;
        }
        case NodeKind::UnaryExpr: {
            const auto& u = static_cast<const UnaryExpr&>(e);
            if (u.op != UnaryOp::Negate && u.op != UnaryOp::Not &&
                u.op != UnaryOp::Plus && u.op != UnaryOp::BitNot) {
                return false;
            }
            return u.operand &&
                   sinkPureExpr(*u.operand, sema, targetBinding, inputs);
        }
        case NodeKind::BinaryExpr: {
            const auto& b = static_cast<const BinaryExpr&>(e);
            switch (b.op) {
                case BinaryOp::Add:
                case BinaryOp::Subtract:
                case BinaryOp::Multiply:
                case BinaryOp::Equal:
                case BinaryOp::NotEqual:
                case BinaryOp::StrictEqual:
                case BinaryOp::StrictNotEqual:
                case BinaryOp::LessThan:
                case BinaryOp::GreaterThan:
                case BinaryOp::LessThanEqual:
                case BinaryOp::GreaterThanEqual:
                case BinaryOp::BitAnd:
                case BinaryOp::BitOr:
                case BinaryOp::BitXor:
                    break;
                default:
                    return false;
            }
            return b.left && b.right &&
                   sinkPureExpr(*b.left, sema, targetBinding, inputs) &&
                   sinkPureExpr(*b.right, sema, targetBinding, inputs);
        }
        case NodeKind::LogicalExpr: {
            const auto& l = static_cast<const LogicalExpr&>(e);
            return l.left && l.right &&
                   sinkPureExpr(*l.left, sema, targetBinding, inputs) &&
                   sinkPureExpr(*l.right, sema, targetBinding, inputs);
        }
        default:
            return false;
    }
}

// One window statement scanned for a sinking candidate. Reads are
// classified by frame depth relative to the block: a read of the target
// binding in the block's own frame marks this statement as the sink
// target; a read inside a nested frame (an arrow or local function
// capturing the binding) before any own-frame read rejects the candidate
// outright. The caller rejects the candidate for a window statement with
// any call or construction anywhere in its subtree (the callee could
// mutate an initializer input through a reference, a capture or a
// global; arrow bodies count too, fail closed), any write of the target
// or an input binding, any new binding of a watched name (a shadow would
// change what later name-keyed lookups in this block resolve to), or any
// node kind the structural walk does not descend into (its subtree is
// unscanned). Parameter defaults are visited by the walk in the
// enclosing frame, so a non-plain parameter (a destructuring pattern,
// whose own defaults the walk never visits) rejects, mirroring
// CatchBindingUseScan above. A `for...of`/`for...in` left that names an
// existing binding is a WRITE of it on every iteration, not a read: the
// walk visits such a left as a read, so `onNode` classifies it (and the
// root of a member/index left) as a write and suppresses the read visit
// (which would otherwise pose as this statement's sink target).
class DeclSinkScan : public detail::StructuralWalk {
public:
    DeclSinkScan(const SemaResult& sema, std::uint32_t targetBinding,
                 std::string targetName,
                 const std::unordered_set<std::uint32_t>& inputBindings,
                 const std::unordered_set<std::string>& inputNames)
        : sema_(sema),
          targetBinding_(targetBinding),
          targetName_(std::move(targetName)),
          inputBindings_(inputBindings),
          inputNames_(inputNames) {}

    bool shallowTargetRead = false;
    bool deepTargetRead = false;
    bool writesTarget = false;
    bool writesInput = false;
    bool hasCallOrNew = false;
    bool bindsWatched = false;
    bool opaque = false;
    bool suspends = false;

protected:
    bool onNode(const Node& n) override {
        if (n.kind == NodeKind::AwaitExpr) suspends = true;
        switch (n.kind) {
            case NodeKind::CallExpr:
                hasCallOrNew = true;
                break;
            case NodeKind::NewExpr:
                hasCallOrNew = true;
                break;
            // Kinds the structural walk descends into.
            case NodeKind::Identifier:
            case NodeKind::FunctionDeclaration:
            case NodeKind::ArrowFunction:
            case NodeKind::TemplateLiteral:
            case NodeKind::ArrayLiteral:
            case NodeKind::ObjectLiteral:
            case NodeKind::SpreadElement:
            case NodeKind::WeakExpr:
            case NodeKind::MemberExpr:
            case NodeKind::IndexExpr:
            case NodeKind::UnaryExpr:
            case NodeKind::UpdateExpr:
            case NodeKind::BinaryExpr:
            case NodeKind::LogicalExpr:
            case NodeKind::AwaitExpr:
            case NodeKind::RangeExpr:
            case NodeKind::ConditionalExpr:
            case NodeKind::AssignmentExpr:
            case NodeKind::expressionstatement:
            case NodeKind::BlockStatement:
            case NodeKind::VariableDeclaration:
            case NodeKind::IfStatement:
            case NodeKind::SwitchStatement:
            case NodeKind::ReturnStatement:
            case NodeKind::ThrowStatement:
            case NodeKind::LabeledStatement:
            case NodeKind::ExportDeclaration:
            case NodeKind::WhileStatement:
            case NodeKind::DoWhileStatement:
            case NodeKind::ForStatement:
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement:
            case NodeKind::TryStatement:
            // Binding-pattern nodes (reached via `visitPattern`).
            case NodeKind::ArrayPattern:
            case NodeKind::ObjectPattern:
            case NodeKind::AssignmentPattern:
            case NodeKind::RestElement:
            // Leaves with no child nodes to scan.
            case NodeKind::NumberLiteral:
            case NodeKind::StringLiteral:
            case NodeKind::BoolLiteral:
            case NodeKind::NullLiteral:
            case NodeKind::UndefinedLiteral:
            case NodeKind::RegExpLiteral:
            case NodeKind::ThisExpr:
            case NodeKind::EmptyStatement:
            case NodeKind::BreakStatement:
            case NodeKind::ContinueStatement:
                break;
            default:
                // Not descended into by the walk (or entirely unknown):
                // its subtree could read or write a watched binding unseen.
                opaque = true;
                return true;
        }
        if (n.kind == NodeKind::ArrowFunction ||
            n.kind == NodeKind::FunctionDeclaration) {
            const ParamList& params =
                n.kind == NodeKind::ArrowFunction
                    ? static_cast<const ArrowFunction&>(n).params
                    : static_cast<const FunctionDeclaration&>(n).params;
            for (const auto& p : params) {
                if (!plainParamName(p.get())) {
                    opaque = true;
                    return true;
                }
            }
        } else if (n.kind == NodeKind::TryStatement) {
            const auto& ts = static_cast<const TryStatement&>(n);
            if (ts.handler && ts.handler->param &&
                ts.handler->param->kind != NodeKind::Identifier) {
                opaque = true;
                return true;
            }
        } else if (n.kind == NodeKind::ObjectLiteral) {
            for (const auto& prop :
                 static_cast<const ObjectLiteral&>(n).properties) {
                // A shorthand/method property with no value node could
                // read a watched name as the binding; the walk would not
                // see it.
                if (!prop || !prop->value) {
                    opaque = true;
                    return true;
                }
            }
        }
        if (n.kind == NodeKind::ForOfStatement ||
            n.kind == NodeKind::ForInStatement) {
            const Node* left =
                n.kind == NodeKind::ForOfStatement
                    ? static_cast<const ForOfStatement&>(n).left.get()
                    : static_cast<const ForInStatement&>(n).left.get();
            scanIterationLeft(left);
        }
        return false;
    }

    void readIdentifier(const Identifier& id) override {
        // An iteration-left identifier: classified as a write by
        // `onNode`; the walk's read visit must not count (in particular
        // not as a shallow read of the target binding).
        if (iterationWriteReads_.count(id.nodeId) != 0) return;
        const auto resolved = sema_.resolvedBindings.find(id.nodeId);
        const bool mine =
            (resolved != sema_.resolvedBindings.end() &&
             resolved->second == targetBinding_) ||
            (resolved == sema_.resolvedBindings.end() &&
             id.name == targetName_);
        if (!mine) return;
        if (frameDepth_ == 0) {
            shallowTargetRead = true;
        } else {
            deepTargetRead = true;
        }
    }

    void writeIdentifier(const Identifier& id) override {
        // Sema publishes `resolvedBindings` only for reads; assignment
        // and update targets are normally unrecorded, so a write is
        // matched by name as well as by any recorded binding (a shadow
        // write of the same spelling over-rejects, never under-rejects).
        if (id.name == targetName_) writesTarget = true;
        if (inputNames_.count(id.name) != 0) writesInput = true;
        const auto resolved = sema_.resolvedBindings.find(id.nodeId);
        if (resolved != sema_.resolvedBindings.end()) {
            if (resolved->second == targetBinding_) writesTarget = true;
            if (inputBindings_.count(resolved->second) != 0) {
                writesInput = true;
            }
        }
    }

    void bindNames(const std::vector<std::string>& names, bool) override {
        for (const std::string& name : names) {
            if (name == targetName_ || inputNames_.count(name) != 0) {
                bindsWatched = true;
            }
        }
    }

    void enterFrame(const Node&, const ParamList*) override {
        ++frameDepth_;
    }

    void leaveFrame() override { --frameDepth_; }

private:
    // A parameter name the walk fully accounts for: a plain identifier, or
    // a rest element wrapping one (mirrors CatchBindingUseScan).
    static bool plainParamName(const Parameter* p) {
        if (p == nullptr || !p->name) return false;
        if (p->name->kind == NodeKind::Identifier) return true;
        if (p->name->kind == NodeKind::RestElement) {
            const auto& rest = static_cast<const RestElement&>(*p->name);
            return rest.argument &&
                   rest.argument->kind == NodeKind::Identifier;
        }
        return false;
    }

    // Record an existing binding an iteration left writes: suppress the
    // walk's read visit of this identifier node, then run the ordinary
    // write matching (name, plus any recorded binding).
    void noteIterationWrite(const Identifier& id) {
        iterationWriteReads_.insert(id.nodeId);
        writeIdentifier(id);
    }

    // The root identifier of a member/index chain (`a.b[0].c` -> `a`), or
    // nullptr when the chain bottoms out at a non-identifier.
    static const Identifier* iterationRoot(const Node& target) {
        const Node* cur = &target;
        while (cur->kind == NodeKind::MemberExpr ||
               cur->kind == NodeKind::IndexExpr) {
            const ExprPtr& object =
                cur->kind == NodeKind::MemberExpr
                    ? static_cast<const MemberExpr&>(*cur).object
                    : static_cast<const IndexExpr&>(*cur).object;
            if (!object) return nullptr;
            cur = object.get();
        }
        return cur->kind == NodeKind::Identifier
                   ? static_cast<const Identifier*>(cur)
                   : nullptr;
    }

    // Classify a `for...of`/`for...in` left before the walk descends:
    // a plain identifier or a member/index root is written each
    // iteration; pattern elements recurse (their identifier writes are
    // also reported by the walk's pattern visit, redundantly and
    // harmlessly); a declaration left introduces new bindings, which
    // the walk's `bindNames` already matches against the watched names.
    // Any other shape is opaque.
    void scanIterationLeft(const Node* left) {
        if (left == nullptr) {
            opaque = true;
            return;
        }
        switch (left->kind) {
            case NodeKind::Identifier:
                noteIterationWrite(static_cast<const Identifier&>(*left));
                return;
            case NodeKind::MemberExpr:
            case NodeKind::IndexExpr: {
                const Identifier* root = iterationRoot(*left);
                if (root != nullptr) {
                    noteIterationWrite(*root);
                } else {
                    opaque = true;
                }
                return;
            }
            case NodeKind::VariableDeclaration:
                return;
            case NodeKind::ArrayPattern: {
                const auto& pat = static_cast<const ArrayPattern&>(*left);
                for (const auto& el : pat.elements) {
                    if (el) scanIterationLeft(el.get());
                }
                if (pat.rest) scanIterationLeft(pat.rest.get());
                return;
            }
            case NodeKind::ObjectPattern: {
                const auto& pat = static_cast<const ObjectPattern&>(*left);
                for (const auto& prop : pat.properties) {
                    if (prop && prop->value) {
                        scanIterationLeft(prop->value.get());
                    }
                }
                if (pat.rest) scanIterationLeft(pat.rest.get());
                return;
            }
            case NodeKind::AssignmentPattern: {
                const auto& pat =
                    static_cast<const AssignmentPattern&>(*left);
                if (pat.left) scanIterationLeft(pat.left.get());
                return;
            }
            case NodeKind::RestElement: {
                const auto& rest = static_cast<const RestElement&>(*left);
                if (rest.argument) scanIterationLeft(rest.argument.get());
                return;
            }
            default:
                opaque = true;
                return;
        }
    }

    const SemaResult& sema_;
    std::uint32_t targetBinding_;
    std::string targetName_;
    const std::unordered_set<std::uint32_t>& inputBindings_;
    const std::unordered_set<std::string>& inputNames_;
    std::unordered_set<std::uint32_t> iterationWriteReads_;
    int frameDepth_ = 0;
};

// Reuse the conservative declaration scan. Only a direct operand of a
// comparison with a byte literal may observe the internal invalid-byte code.
class ByteTestScan final : public DeclSinkScan {
public:
    using DeclSinkScan::DeclSinkScan;
    bool sawTest = false;

protected:
    bool onNode(const Node& n) override {
        if (n.kind == NodeKind::BinaryExpr) {
            const auto& b = static_cast<const BinaryExpr&>(n);
            if (b.op == BinaryOp::Equal || b.op == BinaryOp::StrictEqual ||
                b.op == BinaryOp::NotEqual || b.op == BinaryOp::StrictNotEqual) {
                const Expr* id = b.left.get();
                const Expr* lit = b.right.get();
                if (id && id->kind == NodeKind::NumberLiteral) std::swap(id, lit);
                if (id && id->kind == NodeKind::Identifier && lit &&
                    lit->kind == NodeKind::NumberLiteral) {
                    const double v = static_cast<const NumberLiteral&>(*lit).value;
                    if (v >= 0 && v <= 255 && static_cast<unsigned>(v) == v)
                        operand_ = id;
                }
            }
        }
        return DeclSinkScan::onNode(n);
    }

    void readIdentifier(const Identifier& id) override {
        if (shallowTargetRead) return;  // An earlier non-comparison use vetoes the whole binding.
        DeclSinkScan::readIdentifier(id);
        if (shallowTargetRead && operand_ == &id) {
            shallowTargetRead = false;
            sawTest = true;
        }
    }

private:
    const Expr* operand_ = nullptr;
};

}  // namespace

bool Generator::emitByteTestBinding(const StmtList& body, std::size_t index,
                                    std::string& out, int indent) {
    if (body[index]->kind != NodeKind::VariableDeclaration || lineMapping_ ||
        intOn() || inAsyncBody_ || !activeStringSnapshots_.empty()) return false;
    const auto& vd = static_cast<const VariableDeclaration&>(*body[index]);
    if (vd.kind != VarKind::Const || vd.declarations.size() != 1 ||
        !vd.declarations.front()) return false;
    const auto& d = *vd.declarations.front();
    if (d.type || !d.id || d.id->kind != NodeKind::Identifier ||
        !d.init || d.init->kind != NodeKind::CallExpr) return false;
    const auto& call = static_cast<const CallExpr&>(*d.init);
    if (call.optional || !call.callee || call.callee->kind != NodeKind::MemberExpr ||
        !call.typeArgs.empty() || call.arguments.size() != 1 || !call.arguments.front() ||
        call.arguments.front()->kind == NodeKind::SpreadElement) return false;
    const auto& m = static_cast<const MemberExpr&>(*call.callee);
    if (m.optional || m.property != "charCodeAt" || !m.object ||
        m.object->kind != NodeKind::Identifier || info(*m.object).shape != Shape::String ||
        bindingCpp(d).cpp != "double") return false;
    const auto& name = static_cast<const Identifier&>(*d.id).name;
    if (isCell(name)) return false;
    const std::unordered_set<std::uint32_t> noBindings;
    const std::unordered_set<std::string> noNames;
    ByteTestScan scan(sema_, d.nodeId, name, noBindings, noNames);
    for (std::size_t j = 0; j < body.size(); ++j) {
        if (j == index || !body[j]) continue;
        scan.walk(*body[j]);
        if (scan.opaque || scan.shallowTargetRead || scan.deepTargetRead ||
            scan.writesTarget || scan.bindsWatched || scan.suspends) return false;
    }
    if (!scan.sawTest) return false;
    needsString_ = true;
    const auto receiver = expr(*m.object);
    const auto position = expr(*call.arguments.front());
    line(out, indent, "const unsigned " + mapIdent(name) +
        " = ::cp3::runtime::strings::charCodeForEquality(" + receiver + ", " + position + ");");
    declareBinding(d);
    return true;
}

void Generator::stmt(const Stmt& s, std::string& out, int indent) {
    // One source-mapping directive per statement (--debug only).
    emitLineDirective(s, out);
    // Loops, switch, labels and break/continue carry generated labels and flow
    // frames; their lowering unit runs before the ordinary arm table.
    if (emitControlDispatch(s, out, indent)) return;

    // A function declaration inside a block is a local closure. Prepare it
    // once so its return-type diagnostic is reported once, then emit the
    // declaration (a std::function slot when the signature is fully typed) and
    // the definition (the lambda).
    const auto prepareLocalFunction =
        [this](const FunctionDeclaration& fd) -> LocalFunction {
        if (intOn()) intFail();
        LocalFunction fn;
        fn.fd = &fd;
        fn.name = mapIdent(fd.name);
        fn.ret = functionReturnType(fd);
        fn.retType = returnValueType(fd).value_or(Type::unknown());
        bool generic = false;
        for (std::size_t i = 0; i < fd.params.size(); ++i) {
            const Parameter* p = fd.params[i].get();
            if (p == nullptr) continue;
            std::string type = parameterCppType(*p, fd, i);
            if (type.empty()) {
                generic = true;
                break;
            }
            if (p->isRef) type += "&";
            fn.paramTypes.push_back(std::move(type));
        }
        fn.viaStdFunction = !generic && fn.ret != "auto";
        return fn;
    };
    const auto declareLocalFunction = [this](const LocalFunction& fn,
                                             std::string& out, int indent) {
        std::vector<Type> params;
        params.reserve(fn.fd->params.size());
        for (std::size_t i = 0; i < fn.fd->params.size(); ++i) {
            const Parameter* p = fn.fd->params[i].get();
            params.push_back(p ? parameterType(*p, *fn.fd, i)
                                     .value_or(Type::unknown())
                               : Type::unknown());
        }
        declare(fn.fd->name, Type::function(std::move(params), fn.retType));
        if (!fn.viaStdFunction) return;
        line(out, indent,
             "std::function<" + fn.ret + "(" +
                 joinStrings(fn.paramTypes, ", ") + ")> " + fn.name + ";");
    };
    const auto defineLocalFunction = [this](const LocalFunction& fn,
                                            std::string& out, int indent) {
        std::vector<std::string> params;
        params.reserve(fn.fd->params.size());
        for (std::size_t i = 0; i < fn.fd->params.size(); ++i) {
            const Parameter* p = fn.fd->params[i].get();
            if (p == nullptr) continue;
            if (parameterCppType(*p, *fn.fd, i).empty()) {
                // A generic lambda parameter: `auto` deduces the same type
                // the function template would have named.
                const Identifier* id = parameterIdentifier(*p);
                const std::string name =
                    id ? mapIdent(id->name)
                       : "cp3_param_" + std::to_string(i);
                params.push_back("auto " + name);
            } else {
                params.push_back(parameterText(*p, *fn.fd, i, true));
            }
        }
        std::string head =
            fn.viaStdFunction
                ? fn.name + " = [&](" + joinStrings(params, ", ") + ")"
                : "auto " + fn.name + " = [&](" +
                      joinStrings(params, ", ") + ")";
        if (fn.ret != "auto") head += " -> " + fn.ret;
        emitLineDirective(*fn.fd, out);
        line(out, indent, head + " {");
        const std::string body = plainBody(*fn.fd, fn.ret);
        out += indentText(body, std::string(
                                    static_cast<std::size_t>(indent) * 4, ' '));
        line(out, indent, "};");
    };

    switch (s.kind) {
        case NodeKind::BlockStatement: {
            pushScope();
            line(out, indent, "{");
            const auto& block = static_cast<const BlockStatement&>(s);
            // Function declarations are hoisted within their block (sema
            // hoists them before checking the body). A typed closure gets its
            // std::function slot first, so sibling closures and earlier
            // statements can call it; the lambda itself is assigned at the
            // declaration point, where the locals it captures are in scope.
            std::vector<LocalFunction> localFunctions;
            for (const auto& child : block.body) {
                if (child && child->kind == NodeKind::FunctionDeclaration) {
                    localFunctions.push_back(prepareLocalFunction(
                        static_cast<const FunctionDeclaration&>(*child)));
                }
            }
            for (const LocalFunction& fn : localFunctions) {
                declareLocalFunction(fn, out, indent + 1);
            }
            // Declaration sinking (#44 subset, async bodies only): decide
            // which single-declarator pure-initializer declarations move
            // to just before their first own-frame read, so the local is
            // not live in the coroutine frame across the intervening
            // suspension(s). A candidate must be a `let`/`const` with one
            // plain declarator, a scalar binding type, no special
            // declarator spelling (stack/value-array/narrowed/int64-owned
            // and last-use-move declarations keep their point: their
            // spellings are keyed to those proofs), and neither the
            // binding nor any initializer input a shared cell (a cell's
            // value can be written by a capturing closure the textual
            // window cannot see, including during a suspension), nor any
            // initializer input a module-level `let`/`var` or import
            // binding (another coroutine can rewrite it across the
            // suspension; a module `const` input is admitted only as a
            // proven immutable scalar -- F4a). The
            // window between the declaration and its target is scanned
            // statement by statement (DeclSinkScan): any call or
            // construction, any write of the binding or an input, any
            // capture of the binding, any shadow binding of a watched
            // name, or any unscannable node rejects the candidate. The
            // target is the first subsequent statement with an own-frame
            // read, so a read inside another declaration's initializer
            // pins the source declaration at or before that statement --
            // emission order therefore always declares an initializer's
            // inputs before the sunk declaration that reads them. A
            // target the fused map update could consume as its second
            // statement (previous statement a `??` declaration whose
            // left side is a call) rejects: the fused form would skip
            // this loop's iteration for the target and the sunk
            // declaration would never emit. Sinking never crosses a
            // statement the int64 path owns.
            std::unordered_map<std::size_t, std::vector<std::size_t>>
                sinkBefore;
            std::unordered_set<std::size_t> sunkDecls;
            if (inAsyncBody_ && !intOn()) {
                // F4a module-scope table, by declarator/binding id (sema's
                // `resolvedBindings` values are declarator node ids, so
                // this is exact and order-independent -- unlike an env
                // probe, it also sees a global declared after this
                // function, whose frame still names it). `moduleBindings`
                // holds every top-level declarator (export-wrapped
                // included; pattern elements share their declarator's
                // id); `moduleMutableBindings` holds the `let`/`var`
                // subset plus this program's import bindings (their
                // source constness is not visible in this unit, so they
                // fail closed as mutable). When the current program is
                // unknown (a worker-module walk), no table can be built
                // and input-bearing candidates are rejected below.
                const bool moduleScopeKnown = currentProgram_ != nullptr;
                std::unordered_set<std::uint32_t> moduleBindings;
                std::unordered_set<std::uint32_t> moduleMutableBindings;
                if (moduleScopeKnown) {
                    for (const StmtPtr& topPtr : currentProgram_->body) {
                        const Stmt* top = topPtr.get();
                        if (top != nullptr &&
                            top->kind == NodeKind::ExportDeclaration) {
                            top = static_cast<const ExportDeclaration&>(*top)
                                      .declaration.get();
                        }
                        if (top == nullptr) continue;
                        if (top->kind == NodeKind::ImportDeclaration) {
                            const auto& imp =
                                static_cast<const ImportDeclaration&>(*top);
                            moduleMutableBindings.insert(imp.nodeId);
                            for (const auto& spec : imp.specifiers) {
                                if (spec) {
                                    moduleMutableBindings.insert(spec->nodeId);
                                }
                            }
                            continue;
                        }
                        if (top->kind != NodeKind::VariableDeclaration) {
                            continue;
                        }
                        const auto& topDecl =
                            static_cast<const VariableDeclaration&>(*top);
                        for (const auto& decl : topDecl.declarations) {
                            if (!decl) continue;
                            moduleBindings.insert(decl->nodeId);
                            if (topDecl.kind != VarKind::Const) {
                                moduleMutableBindings.insert(decl->nodeId);
                            }
                        }
                    }
                }
                for (std::size_t i = 0; i < block.body.size(); ++i) {
                    const Stmt* child = block.body[i].get();
                    if (child == nullptr ||
                        child->kind != NodeKind::VariableDeclaration) {
                        continue;
                    }
                    const auto& vd =
                        static_cast<const VariableDeclaration&>(*child);
                    if (vd.kind == VarKind::Var ||
                        vd.declarations.size() != 1) {
                        continue;
                    }
                    const VariableDeclarator* d =
                        vd.declarations.front().get();
                    if (d == nullptr || !d->id ||
                        d->id->kind != NodeKind::Identifier || !d->init) {
                        continue;
                    }
                    const std::string& name =
                        static_cast<const Identifier&>(*d->id).name;
                    if (isCell(name) ||
                        stackAllocDecls_.count(d->nodeId) != 0 ||
                        stackAliasDecls_.count(d->nodeId) != 0 ||
                        stackValueArrayDecls_.count(d->nodeId) != 0 ||
                        valueArrayIndexBindings_.count(d->nodeId) != 0 ||
                        narrowU8ArrayDecls_.count(d->nodeId) != 0 ||
                        lastUseMoveDecls_.count(d->nodeId) != 0 ||
                        int64SkipStmts_.count(child->nodeId) != 0) {
                        continue;
                    }
                    const Type* bindingType = sema_.typeOf(d->nodeId);
                    if (bindingType == nullptr) continue;
                    switch (bindingType->kind) {
                        case TypeKind::F64:
                        case TypeKind::String:
                        case TypeKind::Boolean:
                        case TypeKind::Literal:
                        case TypeKind::Enum:
                        case TypeKind::Native:
                            break;
                        default:
                            continue;
                    }
                    SinkPureInputs inputs;
                    if (!sinkPureExpr(*d->init, sema_, d->nodeId, inputs)) {
                        continue;
                    }
                    bool inputIsCell = false;
                    for (const std::string& inputName : inputs.names) {
                        if (isCell(inputName)) inputIsCell = true;
                    }
                    if (inputIsCell) continue;
                    // F4a: a module-level `let`/`var` (or import) input
                    // can be rewritten by another coroutine while this
                    // one is suspended -- the window scan below only sees
                    // this frame's statements, and `isCell` above only
                    // consults this frame's cells, so globals slipped
                    // through. Reject by binding id against the module
                    // table; belt-and-braces, also reject a non-const
                    // input the env marks `global`. A module `const`
                    // input survives only as a proven immutable scalar
                    // (published const symbol, not a function, scalar
                    // type -- contents of a const object/array could
                    // still be mutated across the suspension).
                    if (!moduleScopeKnown && !inputs.resolved.empty()) {
                        continue;
                    }
                    bool inputRejected = false;
                    for (const auto& input : inputs.resolved) {
                        const std::uint32_t binding = input.first;
                        if (moduleMutableBindings.count(binding) != 0) {
                            inputRejected = true;
                            break;
                        }
                        const bool moduleConst =
                            moduleBindings.count(binding) != 0;
                        bool globalEnv = false;
                        if (const auto envBinding = lookup(input.second)) {
                            globalEnv = envBinding->global;
                        }
                        if (!moduleConst && !globalEnv) continue;
                        const auto symbol = sema_.symbols.find(binding);
                        if (symbol == sema_.symbols.end() ||
                            !symbol->second.isConst ||
                            symbol->second.isFunction) {
                            inputRejected = true;
                            break;
                        }
                        switch (symbol->second.type.kind) {
                            case TypeKind::F64:
                            case TypeKind::String:
                            case TypeKind::Boolean:
                            case TypeKind::Literal:
                            case TypeKind::Enum:
                            case TypeKind::Native:
                                break;
                            default:
                                inputRejected = true;
                                break;
                        }
                        if (inputRejected) break;
                    }
                    if (inputRejected) continue;
                    std::size_t target = block.body.size();
                    bool reject = false;
                    for (std::size_t j = i + 1; j < block.body.size(); ++j) {
                        const Stmt* stmtAt = block.body[j].get();
                        if (stmtAt == nullptr) continue;
                        if (int64SkipStmts_.count(stmtAt->nodeId) != 0) {
                            reject = true;
                            break;
                        }
                        DeclSinkScan scan(sema_, d->nodeId, name,
                                           inputs.bindings, inputs.names);
                        scan.walk(*stmtAt);
                        if (scan.shallowTargetRead) {
                            target = j;
                            break;
                        }
                        if (scan.deepTargetRead || scan.writesTarget ||
                            scan.writesInput || scan.hasCallOrNew ||
                            scan.bindsWatched || scan.opaque) {
                            reject = true;
                            break;
                        }
                    }
                    if (reject || target >= block.body.size()) continue;
                    if (target > 0) {
                        const Stmt* prev = block.body[target - 1].get();
                        if (prev != nullptr &&
                            prev->kind == NodeKind::VariableDeclaration) {
                            const auto& prevDecl =
                                static_cast<const VariableDeclaration&>(
                                    *prev);
                            if (prevDecl.declarations.size() == 1 &&
                                prevDecl.declarations.front() &&
                                prevDecl.declarations.front()->init &&
                                prevDecl.declarations.front()->init->kind ==
                                    NodeKind::LogicalExpr) {
                                const auto& logical =
                                    static_cast<const LogicalExpr&>(
                                        *prevDecl.declarations.front()->init);
                                if (logical.left &&
                                    logical.left->kind ==
                                        NodeKind::CallExpr) {
                                    continue;
                                }
                            }
                        }
                    }
                    sunkDecls.insert(i);
                    sinkBefore[target].push_back(i);
                }
            }
            for (std::size_t i = 0; i < block.body.size(); ++i) {
                const Stmt* child = block.body[i].get();
                if (!child) continue;
                // Sunk declarations targeting this statement emit
                // immediately before it (in declaration order, so a
                // sunk initializer that reads an earlier sunk binding
                // still sees it declared); a sunk declaration's own
                // statement then emits nothing at its original point.
                // This precedes the function/int64/fused handling below:
                // the fused form can consume this statement as its
                // second half only when the sunk set is empty for it
                // (the `??`-call lookahead above rejects those targets),
                // and a sunk declaration can never be a fused second
                // statement (that shape is an expression statement).
                const auto sinkIt = sinkBefore.find(i);
                if (sinkIt != sinkBefore.end()) {
                    for (const std::size_t declIndex : sinkIt->second) {
                        const Stmt* declStmt =
                            block.body[declIndex].get();
                        if (declStmt != nullptr) {
                            stmt(*declStmt, out, indent + 1);
                        }
                    }
                }
                if (sunkDecls.count(i) != 0) continue;
                if (child->kind == NodeKind::FunctionDeclaration) {
                    for (const LocalFunction& fn : localFunctions) {
                        if (fn.fd == child) {
                            defineLocalFunction(fn, out, indent + 1);
                            break;
                        }
                    }
                    continue;
                }
                // The int64 fast path owns the statements it rewrote; it
                // marks them so the ordinary walker skips them.
                if (int64SkipStmts_.count(child->nodeId) != 0) continue;
                // The fused map update replaces the pair it consumes, so it
                // must not start on a statement the int64 path owns.
                if (emitFusedMapUpdate(block.body, i, out, indent + 1)) continue;
                if (emitByteTestBinding(block.body, i, out, indent + 1)) continue;
                stmt(*child, out, indent + 1);
            }
            line(out, indent, "}");
            popScope();
            return;
        }
        case NodeKind::EmptyStatement:
            line(out, indent, ";");
            return;
        case NodeKind::expressionstatement: {
            const auto& es = static_cast<const expressionstatement&>(s);
            if (!es.expression) {
                line(out, indent, ";");
                return;
            }
            // A `void expr;` statement evaluates the operand and discards
            // it. Emit just the void cast: the generic lowering's trailing
            // comma + `undefined` is a value whose result is unused, which
            // trips -Wunused-value in every translation unit.
            if (es.expression->kind == NodeKind::UnaryExpr) {
                const auto& u = static_cast<const UnaryExpr&>(*es.expression);
                if (u.op == UnaryOp::Void && u.operand) {
                    const bool wasStmt = intOn() && intMode_->stmtExpr;
                    if (intOn()) intMode_->stmtExpr = true;
                    const std::string operandText = expr(*u.operand);
                    if (intOn()) intMode_->stmtExpr = wasStmt;
                    line(out, indent, "(void)(" + operandText + ");");
                    return;
                }
            }
            // A proven value-array field write (`arr[i].field = v` as a
            // whole statement): the escape proof (escape_analysis.cpp)
            // admits only plain assignments of this exact shape on arrays
            // it placed in `stackValueArrayDecls_`, so the generic member
            // write spelling -- `(arrayAt(arr, i))->field`, a `->` on the
            // const contained value -- must never reach those bindings.
            // Rewrite the statement as a copy-modify-writeback: bind the
            // index once, evaluate the right-hand side once (before the
            // element is read, so its reads and mutations observe the
            // pre-store contained element exactly as the handle form's
            // store would leave them), copy the contained element, store
            // the scalar field, and write the element back through the
            // bounds-checked `arrayWriteAtValue`. Push-only use of the
            // array is part of the proof, so no resize can move the slot
            // between the read and the writeback. Every other shape --
            // compound/update/nested writes, scalar-field arrays (which
            // store no struct to copy back), interface value arrays, and
            // unproven bindings -- falls through to the generic path.
            if (es.expression->kind == NodeKind::AssignmentExpr) {
                const auto& assignment =
                    static_cast<const AssignmentExpr&>(*es.expression);
                if (assignment.op == AssignOp::Assign &&
                    assignment.value && assignment.target &&
                    assignment.target->kind == NodeKind::MemberExpr) {
                    const auto& member =
                        static_cast<const MemberExpr&>(*assignment.target);
                    if (!member.optional && member.object &&
                        member.object->kind == NodeKind::IndexExpr) {
                        const auto& ix =
                            static_cast<const IndexExpr&>(*member.object);
                        if (!ix.optional && ix.object && ix.index &&
                            ix.object->kind == NodeKind::Identifier) {
                            const auto& id =
                                static_cast<const Identifier&>(*ix.object);
                            const auto resolved =
                                sema_.resolvedBindings.find(id.nodeId);
                            if (resolved != sema_.resolvedBindings.end() &&
                                stackValueArrayDecls_.contains(
                                    resolved->second) &&
                                scalarArrayFields_.count(resolved->second) ==
                                    0 &&
                                interfaceValueArrayType(*member.object) ==
                                    nullptr) {
                                if (intOn()) {
                                    // The int64 attempt cannot spell this
                                    // writeback; fail it and let the plain
                                    // body re-emit (this text is discarded).
                                    intFail();
                                } else {
                                    const Type arrayType =
                                        effectiveType(*ix.object);
                                    const std::string elementCpp =
                                        arrayType.kind == TypeKind::Array &&
                                                !arrayType.parts.empty()
                                            ? valueArrayElementCpp(
                                                  arrayType.parts.front(),
                                                  resolved->second)
                                            : std::string();
                                    if (!elementCpp.empty()) {
                                        needsTypedArray_ = true;
                                        const std::string recv =
                                            expr(*ix.object);
                                        const std::string idx =
                                            freshLabel("cp3_value_idx_");
                                        const std::string val =
                                            freshLabel("cp3_value_field_");
                                        const std::string elem =
                                            freshLabel("cp3_value_elem_");
                                        line(out, indent,
                                             "([&]{ const double " + idx +
                                                 " = " +
                                                 indexOperandText(*ix.index) +
                                                 "; auto " + val + " = " +
                                                 expr(*assignment.value) +
                                                 "; auto " + elem +
                                                 " = ::cp3::runtime::arrayAt(" +
                                                 recv + ", " + idx +
                                                 "); " + elem + "." +
                                                 mapIdent(member.property) +
                                                 " = " + val +
                                                 "; ::cp3::runtime::"
                                                 "arrayWriteAtValue<" +
                                                 elementCpp + ">(" + recv +
                                                 ", " + idx + ", " + elem +
                                                 "); }());");
                                        return;
                                    }
                                }
                            }
                        }
                    }
                }
            }
            // A proven fixed-size scalar literal element write (`arr[i] = v`
            // as a whole statement): the escape proof (escape_analysis.cpp)
            // admits only plain assignments of this exact shape on scalar
            // arrays it placed in `stackValueArrayDecls_`, so the generic
            // element write -- `arrayWriteAtValue<E>(arr, ...)` over the
            // `Array<E>` handle -- must never reach the proven-local vector
            // pointer those bindings spell. Rewrite the statement as a
            // generic-lambda checked write mirroring `arrayWriteAtValue`
            // exactly (integral fast path, D99 negative adjustment, and the
            // same `arrayIndexPanic` messages for both index domains); the
            // generic lambda keeps the discarded branch uninstantiated for
            // each index type. The index is evaluated once into the lambda
            // parameter and the right-hand side once after it, before the
            // store, so reads in either observe the pre-store element.
            // Int64 attempts and async bodies keep the ordinary spelling
            // (their declarator spelling is the Array handle there, which
            // the generic write serves), as do cells, narrowed byte arrays,
            // and the class/interface value lanes.
            if (!intOn() && !inAsyncBody_ &&
                es.expression->kind == NodeKind::AssignmentExpr) {
                const auto& assignment =
                    static_cast<const AssignmentExpr&>(*es.expression);
                if (assignment.op == AssignOp::Assign &&
                    assignment.value && assignment.target &&
                    assignment.target->kind == NodeKind::IndexExpr) {
                    const auto& ix =
                        static_cast<const IndexExpr&>(*assignment.target);
                    if (!ix.optional && ix.object && ix.index &&
                        ix.object->kind == NodeKind::Identifier) {
                        const auto& id =
                            static_cast<const Identifier&>(*ix.object);
                        const auto resolved =
                            sema_.resolvedBindings.find(id.nodeId);
                        if (resolved != sema_.resolvedBindings.end() &&
                            stackValueArrayDecls_.contains(
                                resolved->second) &&
                            scalarArrayFields_.count(resolved->second) ==
                                0 &&
                            interfaceValueArrayTypes_.count(
                                resolved->second) == 0 &&
                            narrowU8ArrayDecls_.count(resolved->second) ==
                                0 &&
                            !isCell(id.name)) {
                            const Type arrayType =
                                effectiveType(*ix.object);
                            Type elemType =
                                arrayType.kind == TypeKind::Array &&
                                        !arrayType.parts.empty()
                                    ? arrayType.parts.front()
                                    : Type::unknown();
                            if (elemType.isLiteral()) {
                                elemType = elemType.literalBaseType();
                            }
                            const CppInfo elemInfo = classify(elemType);
                            const bool scalarShape =
                                elemInfo.representable &&
                                ((elemType.kind == TypeKind::F64 &&
                                  elemInfo.shape == Shape::Number) ||
                                 (elemType.kind == TypeKind::Native &&
                                  elemInfo.shape == Shape::Native) ||
                                 (elemType.kind == TypeKind::String &&
                                  elemInfo.shape == Shape::String) ||
                                 (elemType.kind == TypeKind::Enum &&
                                  elemInfo.shape == Shape::Enum));
                            if (scalarShape) {
                                needsTypedArray_ = true;
                                const std::string recv = expr(*ix.object);
                                const std::string recvParen =
                                    "(" + recv + ")";
                                const std::string idxName =
                                    freshLabel("cp3_stack_idx_");
                                const std::string valName =
                                    freshLabel("cp3_stack_val_");
                                const std::string iName =
                                    freshLabel("cp3_stack_i_");
                                const std::string sizeName =
                                    freshLabel("cp3_stack_size_");
                                const std::string magName =
                                    freshLabel("cp3_stack_mag_");
                                line(out, indent,
                                     "([&](auto " + idxName + ") { " +
                                         elemInfo.cpp + " " + valName +
                                         " = " + expr(*assignment.value) +
                                         "; if constexpr (std::is_integral_v<decltype(" +
                                         idxName +
                                         ")>) { const std::size_t " +
                                         sizeName + " = " + recvParen +
                                         "->size(); auto " + iName + " = " +
                                         idxName +
                                         "; if constexpr (std::is_signed_v<decltype(" +
                                         iName +
                                         ")>) { if (" + iName +
                                         " < 0) { const std::size_t " +
                                         magName +
                                         " = static_cast<std::size_t>(-(" +
                                         iName + " + 1)) + 1; if (" +
                                         magName + " > " + sizeName +
                                         ") ::cp3::runtime::arrayIndexPanic(" +
                                         idxName + ", " + sizeName +
                                         "); " + iName +
                                         " = static_cast<decltype(" + iName +
                                         ")>(" + sizeName + " - " + magName +
                                         "); } } if (!::cp3::runtime::integerIndexInRange(" +
                                         iName + ", " + sizeName +
                                         ")) ::cp3::runtime::arrayIndexPanic(" +
                                         idxName + ", " + sizeName +
                                         "); (*" + recvParen +
                                         ")[static_cast<std::size_t>(" +
                                         iName + ")] = " + valName +
                                         "; } else { double " + iName +
                                         " = static_cast<double>(" + idxName +
                                         "); if (std::trunc(" + iName +
                                         ") == " + iName +
                                         " && " + iName +
                                         " < 0.0) " + iName +
                                         " += static_cast<double>(" +
                                         recvParen +
                                         "->size()); if (!::cp3::runtime::indexInRange(" +
                                         iName + ", " + recvParen +
                                         "->size())) ::cp3::runtime::arrayIndexPanic(" +
                                         idxName + ", " + recvParen +
                                         "->size()); (*" + recvParen +
                                         ")[static_cast<std::size_t>(" +
                                         iName + ")] = " + valName +
                                         "; } }(" +
                                         indexOperandText(*ix.index) +
                                         "));");
                                return;
                            }
                        }
                    }
                }
            }
            // A statement's expression may defer its bound check (intAssignText).
            const bool wasStmt = intOn() && intMode_->stmtExpr;
            if (intOn()) intMode_->stmtExpr = true;
            std::string text = expr(*es.expression);
            if (intOn()) intMode_->stmtExpr = wasStmt;
            // Last-use transfer (escape_analysis.cpp): when this statement
            // is a call to a same-unit function (or a function-valued
            // local) and a direct argument identifier resolves -- by node
            // id, via sema's binding table -- to a binding proven to have
            // this call argument as its sole read in the unit, emit the
            // argument as `std::move(name)` so the retain/release pair a
            // copy would pay disappears. The rewrite is fail closed at
            // every step: spreads, optional calls, member callees,
            // callee/global/cell/stack-pointer/borrowed spellings, and
            // every non-counted-handle type keep the copying text, and
            // `applyLastUseMoves` revalidates the emitted shape. Call
            // arguments in other statement shapes (return, declarator
            // initializer, assignment, condition, nested calls) are
            // deliberately not wired here.
            if (!intOn() && es.expression->kind == NodeKind::CallExpr) {
                const auto& call =
                    static_cast<const CallExpr&>(*es.expression);
                bool calleeOk = false;
                if (call.callee != nullptr &&
                    call.callee->kind == NodeKind::Identifier &&
                    !call.optional) {
                    const std::string& callee =
                        static_cast<const Identifier&>(*call.callee).name;
                    if (functions_.count(callee) != 0) {
                        calleeOk = true;
                    } else if (const auto calleeBinding = lookup(callee);
                               calleeBinding &&
                               calleeBinding->type.kind ==
                                   TypeKind::Function) {
                        calleeOk = true;
                    }
                }
                std::vector<std::pair<std::string, std::string>> moves;
                if (calleeOk) {
                    bool bail = false;
                    for (const auto& argPtr : call.arguments) {
                        const Expr* arg = argPtr.get();
                        if (arg == nullptr) {
                            bail = true;
                            break;
                        }
                        if (arg->kind == NodeKind::SpreadElement) {
                            bail = true;
                            break;
                        }
                        if (arg->kind != NodeKind::Identifier) continue;
                        const auto& id =
                            static_cast<const Identifier&>(*arg);
                        const auto resolved =
                            sema_.resolvedBindings.find(id.nodeId);
                        if (resolved == sema_.resolvedBindings.end() ||
                            lastUseMoveDecls_.count(resolved->second) == 0) {
                            continue;
                        }
                        const auto bindingId = resolved->second;
                        if (stackAllocDecls_.count(bindingId) != 0 ||
                            stackAliasDecls_.count(bindingId) != 0 ||
                            nonOwningParamDecls_.count(bindingId) != 0) {
                            continue;
                        }
                        const auto binding = lookup(id.name);
                        if (!binding || binding->cell || binding->global ||
                            binding->type.kind != TypeKind::Class) {
                            continue;
                        }
                        const CppInfo ci = classify(binding->type);
                        if (!ci.representable ||
                            ci.shape != Shape::ClassRef ||
                            !((ci.cpp.rfind("::cp3::runtime::Ref<", 0) == 0) ||
                              (ci.cpp.rfind("::cp3::runtime::LocalRef<", 0) ==
                               0) ||
                              (ci.cpp.rfind("::cp3::runtime::CycleRef<", 0) ==
                               0))) {
                            continue;
                        }
                        const Type* narrowed = sema_.typeOf(id.nodeId);
                        if (narrowed == nullptr ||
                            narrowed->kind != TypeKind::Class) {
                            continue;
                        }
                        const std::string mapped = mapIdent(id.name);
                        bool duplicate = false;
                        for (const auto& move : moves) {
                            if (move.first == mapped) duplicate = true;
                        }
                        if (!duplicate) {
                            moves.emplace_back(
                                mapped, "std::move(" + mapped + ")");
                        }
                    }
                    if (bail) moves.clear();
                }
                if (!moves.empty()) text = applyLastUseMoves(text, moves);
            }
            line(out, indent, text + ";");
            return;
        }
        case NodeKind::VariableDeclaration:
            emitVarDecl(static_cast<const VariableDeclaration&>(s), out, indent);
            return;
        case NodeKind::IfStatement:
            emitIf(static_cast<const IfStatement&>(s), out, indent);
            return;
        case NodeKind::ReturnStatement:
            emitReturn(static_cast<const ReturnStatement&>(s), out, indent);
            return;
        case NodeKind::ThrowStatement:
            emitThrow(static_cast<const ThrowStatement&>(s), out, indent);
            return;
        case NodeKind::TryStatement:
            emitTry(static_cast<const TryStatement&>(s), out, indent);
            return;
        case NodeKind::ClassDeclaration:
            // A function-local class (spec 15) emits its struct inline: a
            // local type cannot have out-of-line definitions at namespace scope.
            emitLocalClass(static_cast<const ClassDeclaration&>(s), out, indent);
            return;
        case NodeKind::EnumDeclaration:
            // A function-local enum (spec 04): its `enum class` is declared at
            // namespace scope, so the statement itself emits nothing.
            emitLocalEnum(s);
            return;
        case NodeKind::FunctionDeclaration: {
            // A nested function outside a block (an `if` branch without
            // braces): no hoisting scope exists, so emit the closure here.
            const auto& fd = static_cast<const FunctionDeclaration&>(s);
            const LocalFunction fn = prepareLocalFunction(fd);
            declareLocalFunction(fn, out, indent);
            defineLocalFunction(fn, out, indent);
            return;
        }
        default:
            // Every statement kind the parser produces has a lowering above;
            // reaching this arm is an internal invariant violation, not an
            // unimplemented language feature.
            reportCodegenError(s, diagcode::kInternalError,
                               "internal error: unsupported statement kind");
            line(out, indent, "/* unsupported statement */");
            return;
    }
}

void Generator::emitBranch(const Stmt& s, std::string& out, int indent) {
    // Match only a nested four-statement staging region. Keep the ordinary
    // const handle and producer/consumer lowering; release its private backing
    // only after the entire string initializer succeeds.
    const auto deadStagingArray = [&](const BlockStatement& block, std::size_t i)
        -> std::string {
        if (lineMapping_ || intOn() || inAsyncBody_ || i < 3) return {};
        const auto decl = [](const Stmt* stmt, VarKind kind) -> const VariableDeclarator* {
            if (!stmt || stmt->kind != NodeKind::VariableDeclaration) return nullptr;
            const auto& v = static_cast<const VariableDeclaration&>(*stmt);
            if (v.kind != kind || v.declarations.size() != 1) return nullptr;
            const auto* d = v.declarations.front().get();
            return d && d->init && d->id && d->id->kind == NodeKind::Identifier ? d : nullptr;
        };
        const auto* parts = decl(block.body[i - 3].get(), VarKind::Const);
        const auto* counter = decl(block.body[i - 2].get(), VarKind::Let);
        const auto* result = decl(block.body[i].get(), VarKind::Const);
        const Stmt* loop = block.body[i - 1].get();
        if (!parts || !counter || !result || !loop ||
            loop->kind != NodeKind::WhileStatement ||
            parts->init->kind != NodeKind::ArrayLiteral ||
            !static_cast<const ArrayLiteral&>(*parts->init).elements.empty() ||
            bindingCpp(*parts).cpp != "::cp3::runtime::Array<std::string>" ||
            bindingCpp(*result).cpp != "std::string" ||
            stackAllocDecls_.count(parts->nodeId) != 0 ||
            stackValueArrayDecls_.count(parts->nodeId) != 0) return {};
        const auto& name = static_cast<const Identifier&>(*parts->id).name;
        if (isCell(name)) return {};
        const auto partsCall = [&](const Expr* e, std::string_view method) -> const CallExpr* {
            if (!e || e->kind != NodeKind::CallExpr) return nullptr;
            const auto& call = static_cast<const CallExpr&>(*e);
            if (call.optional || !call.typeArgs.empty() || call.arguments.size() != 1 ||
                !call.arguments.front() || !call.callee ||
                call.callee->kind != NodeKind::MemberExpr) return nullptr;
            const auto& m = static_cast<const MemberExpr&>(*call.callee);
            if (m.optional || m.property != method || !m.object ||
                m.object->kind != NodeKind::Identifier) return nullptr;
            const auto binding = sema_.resolvedBindings.find(m.object->nodeId);
            return binding != sema_.resolvedBindings.end() && binding->second == parts->nodeId
                ? &call : nullptr;
        };
        const auto& producer = static_cast<const WhileStatement&>(*loop);
        if (!producer.condition || !producer.body ||
            producer.body->kind != NodeKind::BlockStatement) return {};
        const auto& steps = static_cast<const BlockStatement&>(*producer.body).body;
        if (steps.size() < 2) return {};
        const std::size_t pushIndex = steps.size() - 2;
        const auto& pushStmt = steps[pushIndex];
        const auto& advance = steps.back();
        if (!pushStmt || !advance ||
            pushStmt->kind != NodeKind::expressionstatement ||
            advance->kind != NodeKind::expressionstatement) return {};
        const auto* push = partsCall(
            static_cast<const expressionstatement&>(*pushStmt).expression.get(), "push");
        if (!push || push->arguments.front()->kind == NodeKind::SpreadElement ||
            classify(effectiveType(*push->arguments.front())).shape != Shape::String) return {};
        const auto literal = [](const Expr* expr) {
            return expr && expr->kind == NodeKind::StringLiteral;
        };
        const auto* join = partsCall(result->init.get(), "join");
        if (!join && result->init->kind == NodeKind::BinaryExpr) {
            const auto& add = static_cast<const BinaryExpr&>(*result->init);
            if (add.op == BinaryOp::Add) {
                if (literal(add.right.get())) join = partsCall(add.left.get(), "join");
                else if (literal(add.left.get())) join = partsCall(add.right.get(), "join");
            }
        }
        if (!join || !literal(join->arguments.front().get())) return {};

        const std::unordered_set<std::uint32_t> noBindings;
        const std::unordered_set<std::string> noNames;
        const auto privateUse = [&](const Node& node) {
            DeclSinkScan scan(sema_, parts->nodeId, name, noBindings, noNames);
            scan.walk(node);
            return !scan.shallowTargetRead && !scan.deepTargetRead &&
                   !scan.writesTarget && !scan.bindsWatched && !scan.opaque &&
                   !scan.suspends;
        };
        if (static_cast<const Identifier&>(*counter->id).name == name ||
            static_cast<const Identifier&>(*result->id).name == name ||
            !privateUse(*counter->init) || !privateUse(*producer.condition) ||
            !privateUse(*push->arguments.front()) || !privateUse(*advance)) return {};
        // Keep any independently computed per-iteration values in their
        // original position. A binding pattern, alias, capture, suspension
        // or opaque expression cannot establish a private array.
        for (std::size_t j = 0; j < pushIndex; ++j) {
            if (!decl(steps[j].get(), VarKind::Const) || !privateUse(*steps[j]))
                return {};
        }
        for (std::size_t j = 0; j < block.body.size(); ++j) {
            if (j >= i - 3 && j <= i) continue;
            if (block.body[j] && !privateUse(*block.body[j])) return {};
        }
        return mapIdent(name);
    };
    // Extra narrow lifetime for the joined string. Only a proved synchronous
    // std/fs write can be enclosed with its declaration; ordinary stmt
    // lowering keeps argument evaluation and all exception paths intact.
    const auto writesLastJoinedText = [&](const BlockStatement& block,
                                          std::size_t i) {
        if (lineMapping_ || i + 1 >= block.body.size() || !currentProgram_)
            return false;
        const auto& declaration =
            static_cast<const VariableDeclaration&>(*block.body[i]);
        const auto& text = *declaration.declarations.front();
        const auto& name = static_cast<const Identifier&>(*text.id).name;
        const auto* next = block.body[i + 1].get();
        if (isCell(name) || !next || int64SkipStmts_.count(next->nodeId) != 0 ||
            next->kind != NodeKind::expressionstatement) return false;
        const auto& expr = static_cast<const expressionstatement&>(*next).expression;
        if (!expr || expr->kind != NodeKind::CallExpr) return false;
        const auto& call = static_cast<const CallExpr&>(*expr);
        if (call.optional || !call.typeArgs.empty() || call.arguments.size() != 2 ||
            !call.arguments[0] || !call.arguments[1] || !call.callee ||
            call.callee->kind != NodeKind::MemberExpr) return false;
        const auto& m = static_cast<const MemberExpr&>(*call.callee);
        if (m.optional || m.property != "writeFileSync" || !m.object ||
            m.object->kind != NodeKind::Identifier ||
            static_cast<const Identifier&>(*m.object).name != "fs" ||
            call.arguments[1]->kind != NodeKind::Identifier ||
            (call.arguments[0]->kind != NodeKind::Identifier &&
             call.arguments[0]->kind != NodeKind::StringLiteral)) return false;
        const auto fsBinding = sema_.resolvedBindings.find(m.object->nodeId);
        const auto textBinding = sema_.resolvedBindings.find(call.arguments[1]->nodeId);
        if (fsBinding == sema_.resolvedBindings.end() ||
            textBinding == sema_.resolvedBindings.end() ||
            textBinding->second != text.nodeId) return false;
        bool exactFs = false;
        for (const auto& statement : currentProgram_->body) {
            if (!statement || statement->kind != NodeKind::ImportDeclaration)
                continue;
            const auto& imp = static_cast<const ImportDeclaration&>(*statement);
            if (imp.nodeId == fsBinding->second && imp.defaultBinding == "fs" &&
                imp.source == "std/fs") {
                exactFs = true;
                break;
            }
        }
        if (!exactFs) return false;
        const std::unordered_set<std::uint32_t> noBindings;
        const std::unordered_set<std::string> noNames;
        const auto noOtherUse = [&](const Node& n) {
            DeclSinkScan scan(sema_, text.nodeId, name, noBindings, noNames);
            scan.walk(n);
            return !scan.shallowTargetRead && !scan.deepTargetRead &&
                   !scan.writesTarget && !scan.bindsWatched && !scan.opaque &&
                   !scan.suspends;
        };
        if (!noOtherUse(*call.arguments[0])) return false;
        for (std::size_t j = 0; j < block.body.size(); ++j) {
            if (j == i || j == i + 1 || !block.body[j]) continue;
            if (!noOtherUse(*block.body[j])) return false;
        }
        return true;
    };
    if (s.kind == NodeKind::BlockStatement) {
        const auto& block = static_cast<const BlockStatement&>(s);
        for (std::size_t i = 0; i < block.body.size(); ++i) {
            const Stmt* child = block.body[i].get();
            if (!child) continue;
            if (int64SkipStmts_.count(child->nodeId) != 0) continue;
            if (emitFusedMapUpdate(block.body, i, out, indent)) continue;
            if (emitByteTestBinding(block.body, i, out, indent)) continue;
            const auto discard = deadStagingArray(block, i);
            const bool scopedWrite = !discard.empty() && writesLastJoinedText(block, i);
            if (scopedWrite) line(out, indent, "{");
            const auto bodyIndent = indent + (scopedWrite ? 1 : 0);
            stmt(*child, out, bodyIndent);
            if (!discard.empty()) {
                line(out, bodyIndent, "std::vector<std::string>{}.swap(*" + discard + ");");
            }
            if (scopedWrite) {
                stmt(*block.body[++i], out, bodyIndent);
                line(out, indent, "}");
            }
        }
    } else {
        stmt(s, out, indent);
    }
}

void Generator::emitWhile(const WhileStatement& ws, std::string& out,
                          int indent) {
    const std::string condition = ws.condition ? condCondition(*ws.condition) : "false";
    line(out, indent, "while (" + condition + ") {");
    if (ws.body) emitBranch(*ws.body, out, indent + 1);
    line(out, indent, "}");
}

void Generator::emitDoWhile(const DoWhileStatement& dw, std::string& out,
                            int indent) {
    line(out, indent, "do {");
    if (dw.body) emitBranch(*dw.body, out, indent + 1);
    const std::string condition = dw.condition ? condCondition(*dw.condition) : "false";
    line(out, indent, "} while (" + condition + ");");
}

void Generator::emitIf(const IfStatement& is, std::string& out, int indent) {
    // `x % k == 0` in the then-branch proves divisibility, so the division
    // inside it needs no remainder check (intBinary). The fact is scoped to the
    // then-branch and invalidated by any write to `x`.
    std::optional<std::pair<std::string, std::int64_t>> fact;
    if (intOn() && is.condition) fact = divisibleGuard(*is.condition);
    // The fact is a claim about every later point in the branch: only a
    // straight-line branch that cannot defer, repeat or outsource work may use
    // it.
    if (fact && is.thenBranch && !factStableBranch(*is.thenBranch)) {
        fact.reset();
    }
    const std::string condition = is.condition ? condCondition(*is.condition) : "false";
    std::size_t factDepth = 0;
    if (fact) {
        factDepth = intMode_->divisible.size();
        intMode_->divisible.push_back(
            IntMode::DivisibleFact{fact->first, fact->second, true});
    }
    line(out, indent, "if (" + condition + ") {");
    if (is.thenBranch) emitBranch(*is.thenBranch, out, indent + 1);
    // A write inside the branch may have invalidated the fact in place, so
    // never grow past the entry depth and drop any entry the branch left.
    if (fact && intMode_->divisible.size() > factDepth) {
        intMode_->divisible.resize(factDepth);
    }
    if (is.elseBranch) {
        line(out, indent, "} else {");
        emitBranch(*is.elseBranch, out, indent + 1);
    }
    line(out, indent, "}");
}

void Generator::emitVarDecl(const VariableDeclaration& vd, std::string& out, int indent) {
    for (const auto& decl : vd.declarations) {
        if (!decl) continue;
        emitDeclaratorStmt(*decl, vd.kind, out, indent);
    }
}

// One declarator as a statement. A plain binding is one C++ declaration; a
// binding pattern (`let [a, b] = ...` / `let { a } = ...`) unpacks in its own
// unit (the source temporary plus one binding per name).
void Generator::emitDeclaratorStmt(const VariableDeclarator& d, VarKind kind,
                                   std::string& out, int indent) {
    if (stackAliasDecls_.count(d.nodeId) != 0 && d.init &&
        d.init->kind == NodeKind::Identifier && d.id &&
        d.id->kind == NodeKind::Identifier) {
        const std::string name =
            mapIdent(static_cast<const Identifier&>(*d.id).name);
        line(out, indent, "auto* const " + name + " = " + expr(*d.init) + ";");
        declareBinding(d);
        return;
    }
    // A fixed-size scalar literal array proven local by escape analysis
    // (escape_analysis.cpp, scalar literal lane in stackValueArrayDecls_):
    // spell the storage as a stack std::array<E, N> (zero allocation) and
    // bind the cp3 name to a raw pointer alias, the same pointer-alias
    // shape stack class objects use below. The pointer receiver is
    // exactly what the runtime's proven-local
    // `arrayAt(const std::array<E, N>*)` reads and the
    // `(recv)->size()` length spelling accept, and the snapshot/fused
    // dispatches already skip stack-value receivers. Every guard here
    // re-derives the analysis verdict at the declaration site and fails
    // closed to the ordinary Array spelling (declaratorText): int64
    // attempts and async bodies keep their points, cells and narrowed
    // byte arrays keep their own spellings, and the class/interface/
    // scalar-field value lanes (empty-literal proven) never reach here.
    // The for-header path spells through declaratorText instead (one
    // declaration text); the ordinary Array handle it emits satisfies the
    // same read/length dispatches, and the statement-top element-write
    // rewrite below accepts both receiver shapes (`->size()` and
    // `(*recv)[i]` exist on the handle and on the vector pointer alike).
    if (stackValueArrayDecls_.count(d.nodeId) != 0 && d.init &&
        d.init->kind == NodeKind::ArrayLiteral && d.id &&
        d.id->kind == NodeKind::Identifier && !intOn() && !inAsyncBody_ &&
        narrowU8ArrayDecls_.count(d.nodeId) == 0 &&
        scalarArrayFields_.count(d.nodeId) == 0 &&
        interfaceValueArrayTypes_.count(d.nodeId) == 0) {
        const std::string& rawName =
            static_cast<const Identifier&>(*d.id).name;
        const Type* bindingType = sema_.typeOf(d.nodeId);
        Type arrayType =
            bindingType ? *bindingType : effectiveType(*d.init);
        Type elemType = arrayType.kind == TypeKind::Array &&
                !arrayType.parts.empty()
            ? arrayType.parts.front()
            : Type::unknown();
        if (elemType.isLiteral()) elemType = elemType.literalBaseType();
        const CppInfo elemInfo = classify(elemType);
        const auto& literal = static_cast<const ArrayLiteral&>(*d.init);
        bool elemsOk =
            elemInfo.representable &&
            ((elemType.kind == TypeKind::F64 &&
              elemInfo.shape == Shape::Number) ||
             (elemType.kind == TypeKind::Native &&
              elemInfo.shape == Shape::Native) ||
             (elemType.kind == TypeKind::String &&
              elemInfo.shape == Shape::String) ||
             (elemType.kind == TypeKind::Enum &&
              elemInfo.shape == Shape::Enum)) &&
            !literal.elements.empty() && literal.elements.size() <= 16 &&
            !isCell(rawName);
        std::string elems;
        if (elemsOk) {
            for (std::size_t i = 0; i < literal.elements.size(); ++i) {
                const Expr* element = literal.elements[i].get();
                if (element == nullptr ||
                    element->kind == NodeKind::SpreadElement) {
                    elemsOk = false;
                    break;
                }
                if (i != 0) elems += ", ";
                const std::optional<Type> savedExpected = expected_;
                expected_ = elemType;
                std::string value = expr(*element);
                expected_ = savedExpected;
                // Mirror arrayLiteralText: a native integer literal keeps
                // its exact token through a static_cast, which also
                // permits decimal/exponent forms in the braced list.
                const auto* unary = element->kind == NodeKind::UnaryExpr
                    ? &static_cast<const UnaryExpr&>(*element)
                    : nullptr;
                const bool numberToken =
                    element->kind == NodeKind::NumberLiteral ||
                    (unary &&
                     (unary->op == UnaryOp::Negate ||
                      unary->op == UnaryOp::Plus) &&
                     unary->operand != nullptr &&
                     unary->operand->kind == NodeKind::NumberLiteral);
                if (elemType.kind == TypeKind::Native && numberToken) {
                    value = "static_cast<" + elemInfo.cpp + ">(" + value + ")";
                }
                elems += value;
            }
        }
        if (elemsOk) {
            needsTypedArray_ = true;
            const std::string storage = freshLabel("stack_array_storage_");
            // Zero-allocation storage: std::array<E, N> on the stack (the
            // fixed literal count is the extent). Reads bind the
            // std::array overloads of arrayAt/arrayAtRef above with the
            // same bounds checks; the pointer-alias shape is unchanged.
            line(out, indent,
                 "std::array<" + elemInfo.cpp + ", " +
                     std::to_string(literal.elements.size()) + "> " + storage +
                     "{" + elems + "};");
            line(out, indent,
                 "auto* const " + mapIdent(rawName) + " = &" + storage +
                     ";");
            declareBinding(d);
            return;
        }
    }
    if (stackAllocDecls_.count(d.nodeId) != 0 && d.init && d.id &&
        d.id->kind == NodeKind::Identifier) {
        const std::string name =
            mapIdent(static_cast<const Identifier&>(*d.id).name);
        const std::string local = freshLabel("stack_object_");
        if (d.init->kind == NodeKind::ArrayLiteral) {
            const Type* bindingType = sema_.typeOf(d.nodeId);
            Type array = bindingType ? *bindingType : effectiveType(*d.init);
            if (array.kind == TypeKind::Array && !array.parts.empty()) {
                const CppInfo element = classify(array.parts.front());
                const auto& literal = static_cast<const ArrayLiteral&>(*d.init);
                if (element.representable && literal.elements.empty()) {
                    std::string elementCpp = valueArrayElementCpp(array.parts.front(), d.nodeId);
                    if (elementCpp.empty()) elementCpp = element.cpp;
                    // A narrowed byte array (narrow_arrays.cpp) keeps its
                    // storage spelling on this branch too: the index-read
                    // widening and the checked store key on the same set,
                    // so the two spellings must never diverge.
                    if (narrowU8ArrayDecls_.count(d.nodeId) != 0) {
                        elementCpp = "std::uint8_t";
                    }
                    // The owned Array<T> form keeps the lowered calls on the
                    // Array<T> runtime ABI; a stack std::vector plus a raw
                    // pointer left arrayWriteAt with no matching callee.
                    needsTypedArray_ = true;
                    const std::string cv =
                        kind == VarKind::Const ? "const " : "";
                    line(out, indent,
                         cv + "::cp3::runtime::Array<" + elementCpp + "> " +
                         name +
                         " = ::cp3::runtime::makeArray<" + elementCpp +
                         ">(std::vector<" + elementCpp + ">{});");
                    declareBinding(d);
                    return;
                }
            }
        } else if (d.init->kind == NodeKind::NewExpr) {
            const auto& n = static_cast<const NewExpr&>(*d.init);
            const std::string init = emitModelNew(n, /*byValue=*/true);
            if (!init.empty()) {
                // A const binding still allows mutation of the object it references.
                line(out, indent, "auto " + local + " = " + init + ";");
                line(out, indent, "auto* const " + name + " = &" + local + ";");
                declareBinding(d);
                return;
            }
        }
    }
    if (emitDestructureDecl(d, kind, out, indent)) return;
    const std::string text = declaratorText(d, kind);
    if (!text.empty()) line(out, indent, text + ";");
    declareBinding(d);
}

// The `for` header's init text. A binding pattern (`for (let [a, b] = ...; ...)`)
// cannot live in a C++ `for` header: such an init is emitted as statements
// before the loop, in the loop's own scope, and the header stays empty.
std::string Generator::forInitText(const VariableDeclaration& vd,
                                   std::string& out, int indent) {
    bool pattern = false;
    std::vector<std::string> parts;
    for (const auto& d : vd.declarations) {
        if (!d) continue;
        if (d->id && d->id->kind != NodeKind::Identifier) {
            pattern = true;
            break;
        }
        parts.push_back(declaratorText(*d, vd.kind));
    }
    if (pattern) {
        for (const auto& d : vd.declarations) {
            if (d) emitDeclaratorStmt(*d, vd.kind, out, indent);
        }
        return std::string();
    }
    for (const auto& d : vd.declarations) {
        if (d) declareBinding(*d);
    }
    return joinStrings(parts, ", ");
}

std::string Generator::declaratorText(const VariableDeclarator& d, VarKind kind) {
    if (!d.id || d.id->kind != NodeKind::Identifier) {
        // A binding pattern is lowered by emitDeclaratorStmt (the destructuring
        // path); this helper only spells a plain-name declarator.
        return std::string();
    }
    const std::string name = mapIdent(static_cast<const Identifier&>(*d.id).name);
    if (d.init && valueArrayIndexBindings_.contains(d.nodeId)) {
        return "const auto " + name + " = " + expr(*d.init);
    }
    // A proven entry-body int64 binding declares its int64 spelling; the
    // name-keyed reads convert back (support/top_int64.cpp).
    if (const std::string text = int64DeclaratorText(d); !text.empty()) {
        return text;
    }
    // A proven-safe index read binds the element by const reference. The
    // int64 fast path owns the int64-mode bindings, so the two never
    // compete for the same declarator.
    if (!intOn()) {
        const std::string ref = arrayRefDeclText(d, name);
        if (!ref.empty()) return ref;
        // A proven slice/substring result binds a borrowed view into its
        // owner string instead of copying the range (string_refs.cpp).
        // The binding type recorded in the environment stays cp3 `string`,
        // so every consumer keeps its ordinary classification; the proof
        // admits only consumer shapes a `std::string_view` satisfies.
        const std::string sref = stringRefDeclText(d, name);
        if (!sref.empty()) return sref;
        // A proven private byte array (support/core/narrow_arrays.cpp):
        // the cp3 type is `i64[]`/`number[]` but the storage spells
        // `Array<std::uint8_t>`, with checked narrowing on every store
        // and widening casts on every read (typed-arrays index arms,
        // arrays push arm). The proof rejects alias initializers,
        // reassignments and nested-frame uses, so no other spelling of
        // this binding can be reached; an empty helper result here is
        // unreachable under the proof and falls through loudly.
        if (narrowU8ArrayDecls_.count(d.nodeId) != 0) {
            if (std::string narrowedInit = narrowU8InitText(d);
                !narrowedInit.empty()) {
                const std::string narrowedCv =
                    kind == VarKind::Const ? "const " : "";
                return narrowedCv + "::cp3::runtime::Array<std::uint8_t> " +
                       name + " = " + narrowedInit;
            }
        }
    }
    // A generic arrow binds a C++ generic lambda, whose `operator()` is not
    // const-qualified: the binding cannot be a `const` C++ object. cp3's own
    // const-ness is enforced by sema (a reassignment is CP3408).
    // A declared tuple has a concrete `std::tuple` spelling even when an
    // element is a record/class handle. cp3 semantics allow writes to a
    // tuple's elements through a `const` binding (CP3408 rejects reassigning
    // the binding itself), so the C++ spelling must not be const.
    std::optional<CppInfo> tupleCi;
    if (d.type) {
        if (auto dt = typeOfNode(*d.type)) {
            tupleCi = tupleDeclaredInfo(*dt);
        }
    }
    std::string cv =
        (kind == VarKind::Const && !isGenericArrowInit(d) && !tupleCi) ? "const " : "";
    if (d.type) {
        if (auto dt = typeOfNode(*d.type)) {
            if (isAmbientDeclared(*dt)) {
                // `object` is CP3's permissive "untyped value" spelling (the
                // replacement for the retired `any`/`unknown`): the binding
                // stores whatever the initializer holds, so the storage is
                // the initializer's type (bindingCpp) rather than a spelling
                // of `object` itself.
                if (!d.init) {
                    reportUnsupported(d, diagcode::kTypeMismatch,
                                      "type mismatch: an 'object' binding needs "
                                      "an initializer");
                }
            } else if (!tupleCi && !classify(*dt).representable &&
                       !dt->isUnknown() && !dt->isError() &&
                       !isChannelHandleType(*dt)) {
                reportUnsupported(d, diagcode::kTypeMismatch,
                                  "type mismatch: this declared type has no "
                                  "C++ spelling");
            }
        }
    }
    const CppInfo ci = tupleCi ? *tupleCi : bindingCpp(d);
    // A proven last-use binding (escape_analysis.cpp) is moved at its sole
    // call-argument transfer; `std::move` on a `const` handle would copy
    // instead, so the declaration drops the C++ `const` for exactly those
    // bindings. The proof admits only bindings never written and never
    // read after that transfer, so no generated code can observe the
    // wider spelling; every other return path below (cell, tuple, channel,
    // int64, array-ref) is disjoint from the proof's counted-handle scope
    // or ignores `cv`, and fails closed to the copying move-free call.
    if (lastUseMoveDecls_.count(d.nodeId) != 0 &&
        ci.shape == Shape::ClassRef &&
        ((ci.cpp.rfind("::cp3::runtime::Ref<", 0) == 0) ||
         (ci.cpp.rfind("::cp3::runtime::LocalRef<", 0) == 0) ||
         (ci.cpp.rfind("::cp3::runtime::CycleRef<", 0) == 0))) {
        cv.clear();
    }
    // A worker handle (D80) is a movable, owning runtime value: `const auto`
    // would make its members unusable (`postMessage` is non-const), so the
    // binding form drops the cp3 `const` and lets C++ deduce the handle type.
    if (d.init && isChannelHandleType(ci.type)) {
        return "auto " + name + " = " + expr(*d.init);
    }
    // Inside an int64 attempt a `number` binding is a std::int64_t, and its
    // initializer must therefore be a region value: a `number` in C++ that the
    // fast path cannot account for would make the two bodies disagree.
    const bool asInt = intBinding(ci);
    // A captured-and-reassigned local of this frame is the shared-cell
    // representation: reads and writes go through `get`/`set` so the enclosing
    // frame and every closure share one binding.
    const bool cell = isCell(static_cast<const Identifier&>(*d.id).name);
    const std::string valueCpp =
        (ci.representable && ci.shape != Shape::Void) ? ci.cpp : "double";
    const std::string typeSpelling =
        cell ? "::cp3::runtime::Cell<" + valueCpp + ">"
             : (asInt ? "std::int64_t" : (ci.representable ? ci.cpp : "auto"));
    if (d.init) {
        if (asInt && !numberTyped(*d.init)) intFail();
        // v0.3.0: an integer literal initializing a native integer keeps its
        // exact value (the double text loses > 2^53). A negated literal
        // (`-2^127`) keeps the sign.
        std::string exactInit;
        if (d.init->kind == NodeKind::NumberLiteral) {
            exactInit = nativeLiteralInitText(
                ci.type, static_cast<const NumberLiteral&>(*d.init).raw);
        } else if (d.init->kind == NodeKind::UnaryExpr) {
            const auto& u = static_cast<const UnaryExpr&>(*d.init);
            if (u.op == UnaryOp::Negate && u.operand != nullptr &&
                u.operand->kind == NodeKind::NumberLiteral) {
                exactInit = nativeLiteralInitText(
                    ci.type,
                    "-" + static_cast<const NumberLiteral&>(*u.operand).raw);
            }
        }
        std::string initText;
        if (ci.shape == Shape::Optional && isNullishLiteral(*d.init)) {
            initText = "std::nullopt";
        } else if (std::string special = modelInitText(d, ci.type);
                   !special.empty()) {
            // A class-typed binding built from an object literal (spec 15).
            initText = special;
        } else if (d.type && ci.shape == Shape::Object &&
                   d.init->kind == NodeKind::ObjectLiteral) {
            // An explicitly annotated record fixes the struct type; build that
            // struct from the literal (a field may be a union/option, whose
            // struct differs from the literal's narrower shape).
            initText = objectLiteralForType(
                static_cast<const ObjectLiteral&>(*d.init), ci.type);
            if (initText.empty()) initText = expr(*d.init);
        } else if (std::string special = declaratorInitText(d, ci.type);
                   !special.empty()) {
            // `let a: number[] = Array(3)` / `let a: number[] = []` (the
            // annotation fixes the element type;
            // src/language/typed-arrays/codegen.cpp).
            initText = special;
        } else if (!exactInit.empty()) {
            initText = exactInit;
        } else {
            const std::optional<Type> savedExpected = expected_;
            if (!ci.type.isUnknown() && !ci.type.isError()) expected_ = ci.type;
            initText = expr(*d.init);
            expected_ = savedExpected;
        }
        // `Cell`'s constructors are explicit; a cell is never `const` (the
        // closures write through it).
        if (cell) return typeSpelling + " " + name + "(" + initText + ")";
        return cv + typeSpelling + " " + name + " = " + initText;
    }

    if (cell) {
        return typeSpelling + " " + name + "{}";
    }
    if (ci.shape == Shape::Optional || ci.shape == Shape::Maybe) {
        return cv + ci.cpp + " " + name;
    }
    if (ci.representable && ci.shape != Shape::Void) {
        return cv + typeSpelling + " " + name + "{}";
    }
    return cv + "auto " + name + " = cp3::runtime::undefined";
}

// The initializer of a narrowed byte-array declarator (narrow_arrays.cpp):
// the literal / `Array(...)` forms the proof admits, re-spelled over
// `std::uint8_t` with a checked narrow per element. Holes in a literal
// default-fill zero, exactly as the un-narrowed lowering spells them.
// "" for any other form (unreachable for a declarator in the set).
std::string Generator::narrowU8InitText(const VariableDeclarator& d) {
    if (!d.init) return std::string();
    const std::optional<Type> declared = resolvedBindingType(d);
    if (!declared || declared->kind != TypeKind::Array ||
        declared->parts.empty()) {
        return std::string();
    }
    const Type elem = declared->parts.front();
    needsTypedArray_ = true;
    const auto narrowOne = [this, &elem](const Expr& e) {
        const std::optional<Type> savedExpected = expected_;
        expected_ = elem;
        const std::string text = expr(e);
        expected_ = savedExpected;
        return "::cp3::runtime::checked::narrow<std::uint8_t>(" + text +
               ", \"u8\")";
    };
    if (d.init->kind == NodeKind::ArrayLiteral) {
        const auto& lit = static_cast<const ArrayLiteral&>(*d.init);
        std::string out = "::cp3::runtime::makeArray<std::uint8_t>({";
        bool first = true;
        for (const auto& el : lit.elements) {
            if (!first) out += ", ";
            first = false;
            if (!el) {
                out += "std::uint8_t(0)";
                continue;
            }
            if (el->kind == NodeKind::SpreadElement) return std::string();
            out += narrowOne(*el);
        }
        return out + "})";
    }
    if (const ExprList* args = arrayCtorArgs(*d.init)) {
        // The length form: dense default-initialized zeros, in range.
        if (args->size() == 1 && args->front() &&
            args->front()->kind != NodeKind::SpreadElement) {
            return "::cp3::runtime::makeArrayDefault<std::uint8_t>(" +
                   expr(*args->front()) + ")";
        }
        std::string out = "::cp3::runtime::makeArray<std::uint8_t>({";
        bool first = true;
        for (const auto& arg : *args) {
            if (!arg || arg->kind == NodeKind::SpreadElement) {
                return std::string();
            }
            if (!first) out += ", ";
            first = false;
            out += narrowOne(*arg);
        }
        return out + "})";
    }
    return std::string();
}

void Generator::emitReturn(const ReturnStatement& r, std::string& out, int indent) {
    // `[[clang::musttail]]` (verify-first item 18): NO-GO, deliberately
    // not emitted. A census of the benchmark + test cp3 corpus (1,799
    // files, 234 `return NAME(` sites) found 8 named-function self-call
    // returns and zero in the only shape provable from here (whole
    // return expression is a direct self call, by-value
    // trivially-destructible scalar parameters and return, zero locals
    // declared anywhere in the body, no try): the sites carry
    // `Node | null`/`BST | null` Ref handles, declare body locals, or
    // are not tail calls at all (`return fib(n - 1) + fib(n - 2)`; the
    // tree-walk/deep-recursion benchmarks add after the recursive
    // call). musttail on an unproven shape (live argument temporaries,
    // parameter/local cleanup) is a clang frontend error, so the plain
    // spelling stays until a site in the proven shape exists.
    //
    // Inside an `async function` body the generated C++ is a coroutine
    // (spec §14), so cp3 `return` lowers to `co_return`.
    const std::string keyword = inAsyncBody_ ? "co_return" : "return";
    if (r.argument) {
        // A `number` function's fast body returns std::int64_t, so the
        // returned value must be a region value.
        if (intOn() && !numberTyped(*r.argument)) intFail();
        // Always lower the returned expression so its own unsupported parts
        // report their own diagnostics instead of being silently dropped.
        // Lower `this` to a shared Ref when the enclosing method returns the
        // class itself and the class is on the reference ABI (Ref<T> IS a
        // shared_ptr); the raw `this` does not bind to Ref<T>.
        std::string value;
        if (r.argument->kind == NodeKind::ThisExpr && !classStack_.empty() &&
            !classStack_.back()->localRef) {
            ++thisUses_;
            // Ref-ABI classes derive one canonical SharedBase; the self view is
            // recovered by downcasting the shared handle.
            const ClassModel* cm = classStack_.back();
            const std::string selfBase = cm->structName + templateUseOf(*cm);
            if (cm->cycleCollector) {
                value = "::cp3::runtime::cp3_cycle_self(*this)";
            } else {
            value = "std::static_pointer_cast<" + selfBase +
                   ">(static_cast<::cp3::runtime::SharedBase&>(*this).shared_from_this())";
            }
        } else {
            value =
                currentReturnTuple_ && r.argument->kind == NodeKind::ArrayLiteral
                    ? emitTupleLiteral(static_cast<const ArrayLiteral&>(*r.argument))
                    : expr(*r.argument);
        }
        // An async `return x` whose expression has a promise type adopts the
        // promise's settlement, like `return await x` (JS thenables). The
        // promise value itself cannot sit in the coroutine's state T, so the
        // coroutine awaits it before settling.
        if (inAsyncBody_) {
            if (const Type* t = sema_.typeOf(r.argument->nodeId)) {
                if (detail::isPromiseType(*t)) {
                    value = "co_await " + value;
                }
            }
        }
        if (currentReturn_ == "void") {
            // The enclosing signature is `void` either because the cp3
            // return type has no C++ spelling (already reported where the
            // signature was emitted) or because the function is genuinely
            // void. Only the latter is a type error here; keep the emitted
            // C++ valid in both cases.
            if (!currentReturnType_ || currentReturnType_->isVoid() ||
                currentReturnType_->isUnknown()) {
                reportTypeError(
                    r, "type mismatch: a void function cannot return a value");
            }
            line(out, indent, "(void)(" + value + ");");
            line(out, indent, keyword + ";");
            return;
        }
        line(out, indent, keyword + " " + value + ";");
        return;
    }
    if (currentReturn_ == "void") {
        line(out, indent, keyword + ";");
    } else {
        line(out, indent, keyword + " {};");
    }
}

void Generator::emitThrow(const ThrowStatement& t, std::string& out, int indent) {
    // A throw would observe a value (and the fast body must have no side
    // effects before a bail), so it stays in the double body.
    if (intOn()) intFail();
    if (!t.argument) {
        line(out, indent, "throw;");
        return;
    }
    // `throw e;` where `e` is a live `catch (e)` binding re-throws the value
    // being handled (cp3/async/promise.hpp's `Thrown` is handle-like, so the plain
    // C++ rethrow is exactly the cp3 semantics).
    if (t.argument->kind == NodeKind::Identifier) {
        const std::string& name = static_cast<const Identifier&>(*t.argument).name;
        for (const std::string& bound : thrownBindings_) {
            if (bound == name) {
                line(out, indent, "throw;");
                return;
            }
        }
    }
    line(out, indent,
         "throw ::cp3::runtime::Thrown::makeError(" + expr(*t.argument) +
             ");");
}

void Generator::emitTry(const TryStatement& ts, std::string& out, int indent) {
    // A `catch` binding is a boxed value and a `finally` guard may run while a
    // bail is in flight: both are observed side effects, so try stays in the
    // double body.
    if (intOn()) intFail();
    const bool hasCatch = ts.handler != nullptr;
    const bool hasFinally = ts.finallyBlock != nullptr;

    std::string guard;
    if (hasFinally) {
        // `finally` must run on every exit - normal completion, `break`,
        // `continue`, `return`, or a propagating throw - exactly once
        // (spec §07, DECISIONS D37). An RAII guard gives all of that for free;
        // the explicit `runNow()` below covers the normal path.
        guard = "cp3_fin" + std::to_string(uniqueCounter_++);
        line(out, indent, "{");
        ++indent;
        line(out, indent, "cp3_finally_guard " + guard + "([&]() {");
        emitBranch(*ts.finallyBlock, out, indent + 1);
        line(out, indent, "});");
    }

    if (hasCatch) {
        line(out, indent, "try {");
        if (ts.tryBlock) emitBranch(*ts.tryBlock, out, indent + 1);
        const CatchClause& cc = *ts.handler;
        line(out, indent, "} catch (...) {");
        // Every cp3-thrown value is an Error handle; native exceptions are
        // normalized to one. `catch (e)` therefore binds `Ref<Error>` directly.
        bool bound = cc.param && cc.param->kind == NodeKind::Identifier;
        std::string boundName;
        // Materialize the binding only when the handler body provably
        // references it (`catchBindingReferenced` fails closed to this
        // spelling on any doubt). An unreferenced binding needs no
        // `fromCurrentException().asError()` call -- the synthesized Error
        // would be discarded unread, native-exception normalization
        // included -- and is not pushed to `thrownBindings_`: the only
        // reader of that stack is `emitThrow`'s `throw e;` special case,
        // which is itself a reference the scan would have caught.
        bool materialized = false;
        if (bound) {
            boundName = static_cast<const Identifier&>(*cc.param).name;
            if (cc.body && catchBindingReferenced(*cc.body, boundName)) {
                line(out, indent + 1,
                     "auto " + mapIdent(boundName) +
                         " = ::cp3::runtime::Thrown::fromCurrentException()"
                         ".asError();");
                thrownBindings_.push_back(boundName);
                materialized = true;
            }
        }
        if (cc.body) emitBranch(*cc.body, out, indent + 1);
        if (materialized) thrownBindings_.pop_back();
        line(out, indent, "}");
    } else if (ts.tryBlock) {
        // `try { } finally { }` (no handler): the guard's destructor runs the
        // finally block if the body throws; nothing else is needed here.
        emitBranch(*ts.tryBlock, out, indent);
    }

    if (hasFinally) {
        line(out, indent, guard + ".runNow();");
        --indent;
        line(out, indent, "}");
    }
}

}  // namespace cp3
