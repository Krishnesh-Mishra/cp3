// =============================================================================
// src/sema/src/checks/parallel_check.cpp - parallel.* capture safety: statements and
// the `Analyzer` call-site hook.
//
// Implements the statement half of the capture-safety rules of
// docs/language-spec §13 ("Capture safety, precisely:" - Rule 2 and the
// "Reassigning a captured let/var inside a parallel.* closure is a compile
// error too" paragraph):
//
//   * a write (reassignment, compound assignment, ++/--, field write, or an
//     in-place mutating method such as .push) to a variable captured from the
//     enclosing scope is CP3902 (kParallelCaptureReassign);
//   * an indexed write to captured state is CP3901 (kParallelSharedMutation)
//     unless the index is parallel.for's own induction variable, the one
//     provably disjoint write;
//   * parallel_flow.cpp checks read/write conflicts and async lifetimes
//     once resolved declaration IDs and helper summaries are available.
//
// The scanner walks the closure body structurally (it does NOT re-run type
// inference) and is declared in parallel_check.h: statements are here,
// expressions and closure-local scope tracking in parallel_expr_check.cpp,
// and the `Analyzer` entry point at the bottom of this file. Diagnostics anchor
// at column 1 of the offending node's begin line (D54).
//
// The call-site hook also rejects a closure shape `parallel.*` cannot run
// (CP3912): an `async` closure has no event loop to drive its awaits (D71,
// M2-PLAN item 12), and a `parallel.run` closure takes no arguments, so a
// closure that declares a parameter - or carries type parameters nothing can
// infer - has no meaning there.
// =============================================================================
#include "detail/parallel_check.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"

#include "detail/analyzer.h"

namespace cp3 {
namespace parallel_detail {

bool ClosureScanner::writesName(Stmt& body, const std::string& name) {
    ClosureScanner scanner(name,
                           [name](const std::string& n) { return n == name; });
    scanner.strict_ = true;
    scanner.pushScope();
    scanner.scanStmt(body);
    scanner.popScope();
    return !scanner.findings_.empty();
}

// =============================================================================
// Closure entry + statement walk
// =============================================================================
void ClosureScanner::scan(ArrowFunction& arrow) {
    pushScope();
    for (auto& p : arrow.params) {
        if (p) declarePattern(p->name.get());
    }
    if (arrow.body) {
        if (arrow.expressionBody) {
            scanExpr(*static_cast<Expr*>(arrow.body.get()));
        } else {
            scanStmt(static_cast<Stmt&>(*arrow.body));
        }
    }
    popScope();
}

// Statement dispatch: block/labeled forms, declarations, expression statements
// and the `return`/`throw` jumps are handled here; the control-flow statements
// go through scanControlStmt, and each form keeps its focused helper below.
void ClosureScanner::scanStmt(Stmt& s) {
    switch (s.kind) {
        case NodeKind::BlockStatement:
            scanBlock(static_cast<BlockStatement&>(s));
            return;
        case NodeKind::expressionstatement:
            scanMaybeExpr(static_cast<expressionstatement&>(s).expression.get());
            return;
        case NodeKind::VariableDeclaration:
            scanVarDecl(static_cast<VariableDeclaration&>(s));
            return;
        case NodeKind::FunctionDeclaration: {
            auto& fn = static_cast<FunctionDeclaration&>(s);
            scanFunctionBody(fn.body.get(), fn.params);
            return;
        }
        case NodeKind::ReturnStatement:
            scanMaybeExpr(static_cast<ReturnStatement&>(s).argument.get());
            return;
        case NodeKind::ThrowStatement:
            scanMaybeExpr(static_cast<ThrowStatement&>(s).argument.get());
            return;
        case NodeKind::LabeledStatement: {
            auto& l = static_cast<LabeledStatement&>(s);
            if (l.body) scanStmt(*l.body);
            return;
        }
        case NodeKind::ExportDeclaration:
            scanExport(static_cast<ExportDeclaration&>(s));
            return;
        case NodeKind::IfStatement:
        case NodeKind::WhileStatement:
        case NodeKind::DoWhileStatement:
        case NodeKind::ForStatement:
        case NodeKind::ForOfStatement:
        case NodeKind::ForInStatement:
        case NodeKind::SwitchStatement:
        case NodeKind::TryStatement:
            scanControlStmt(s);
            return;
        default:
            return;
    }
}

// Control-flow statements that own nested statement bodies: branches, loops,
// `switch` and `try`.
void ClosureScanner::scanControlStmt(Stmt& s) {
    switch (s.kind) {
        case NodeKind::IfStatement:
            scanIf(static_cast<IfStatement&>(s));
            return;
        case NodeKind::WhileStatement:
            scanWhile(static_cast<WhileStatement&>(s));
            return;
        case NodeKind::DoWhileStatement:
            scanDoWhile(static_cast<DoWhileStatement&>(s));
            return;
        case NodeKind::ForStatement:
            scanFor(static_cast<ForStatement&>(s));
            return;
        case NodeKind::ForOfStatement: {
            auto& f = static_cast<ForOfStatement&>(s);
            scanForEach(f.left.get(), f.right.get(), f.body.get());
            return;
        }
        case NodeKind::ForInStatement: {
            auto& f = static_cast<ForInStatement&>(s);
            scanForEach(f.left.get(), f.right.get(), f.body.get());
            return;
        }
        case NodeKind::SwitchStatement:
            scanSwitch(static_cast<SwitchStatement&>(s));
            return;
        case NodeKind::TryStatement:
            scanTry(static_cast<TryStatement&>(s));
            return;
        default:
            return;
    }
}

void ClosureScanner::scanBlock(BlockStatement& b) {
    pushScope();
    for (auto& st : b.body) {
        if (st) scanStmt(*st);
    }
    popScope();
}

// =============================================================================
// Branches and loops
// =============================================================================
void ClosureScanner::scanIf(IfStatement& is) {
    scanMaybeExpr(is.condition.get());
    if (is.thenBranch) scanStmt(*is.thenBranch);
    if (is.elseBranch) scanStmt(*is.elseBranch);
}

void ClosureScanner::scanWhile(WhileStatement& w) {
    scanMaybeExpr(w.condition.get());
    if (w.body) scanStmt(*w.body);
}

void ClosureScanner::scanDoWhile(DoWhileStatement& d) {
    if (d.body) scanStmt(*d.body);
    scanMaybeExpr(d.condition.get());
}

void ClosureScanner::scanFor(ForStatement& f) {
    pushScope();
    if (f.init) scanForInit(*f.init);
    scanMaybeExpr(f.condition.get());
    scanMaybeExpr(f.update.get());
    if (f.body) scanStmt(*f.body);
    popScope();
}

// for-of / for-in: the right-hand iterable is evaluated in the enclosing scope;
// the loop binding and body live in a fresh one.
void ClosureScanner::scanForEach(Node* left, Expr* right, Stmt* body) {
    pushScope();
    scanMaybeExpr(right);
    if (left) {
        if (left->kind == NodeKind::VariableDeclaration) {
            scanVarDecl(static_cast<VariableDeclaration&>(*left));
        } else {
            declarePattern(left);
        }
    }
    if (body) scanStmt(*body);
    popScope();
}

// =============================================================================
// Declarations, switch, try, function bodies
// =============================================================================

// Does this binding pattern ever bind a name? Mirrors `declarePattern`.
bool patternBindsName(Node* node, const std::string& name) {
    if (!node) return false;
    switch (node->kind) {
        case NodeKind::Identifier:
            return name == static_cast<Identifier&>(*node).name;
        case NodeKind::AssignmentPattern:
            return patternBindsName(
                static_cast<AssignmentPattern&>(*node).left.get(), name);
        case NodeKind::RestElement:
            return patternBindsName(
                static_cast<RestElement&>(*node).argument.get(), name);
        case NodeKind::ArrayPattern: {
            auto& ap = static_cast<ArrayPattern&>(*node);
            for (auto& el : ap.elements)
                if (patternBindsName(el.get(), name)) return true;
            if (ap.rest && patternBindsName(ap.rest.get(), name)) return true;
            return false;
        }
        case NodeKind::ObjectPattern: {
            auto& op = static_cast<ObjectPattern&>(*node);
            for (auto& prop : op.properties)
                if (patternBindsName(prop->value.get(), name)) return true;
            if (op.rest && patternBindsName(op.rest.get(), name)) return true;
            return false;
        }
        default:
            return false;
    }
}

void ClosureScanner::scanVarDecl(VariableDeclaration& vd) {
    for (auto& d : vd.declarations) {
        if (!d) continue;
        if (strict_ && patternBindsName(d->id.get(), induction_)) {
            addCaptured(induction_, d->span);
        }
        scanMaybeExpr(d->init.get());
        declarePattern(d->id.get());
    }
}

void ClosureScanner::scanForInit(Node& init) {
    if (init.kind == NodeKind::VariableDeclaration) {
        scanVarDecl(static_cast<VariableDeclaration&>(init));
    } else if (init.kind == NodeKind::expressionstatement) {
        auto& es = static_cast<expressionstatement&>(init);
        scanMaybeExpr(es.expression.get());
    }
}

void ClosureScanner::scanSwitch(SwitchStatement& sw) {
    scanMaybeExpr(sw.discriminant.get());
    for (auto& c : sw.cases) {
        if (!c) continue;
        pushScope();
        scanMaybeExpr(c->test.get());
        for (auto& st : c->statements) {
            if (st) scanStmt(*st);
        }
        popScope();
    }
}

void ClosureScanner::scanTry(TryStatement& ts) {
    if (ts.tryBlock) scanStmt(*ts.tryBlock);
    if (ts.handler) {
        pushScope();
        declarePattern(ts.handler->param.get());
        if (ts.handler->body) scanStmt(*ts.handler->body);
        popScope();
    }
    if (ts.finallyBlock) scanStmt(*ts.finallyBlock);
}

void ClosureScanner::scanFunctionBody(Stmt* body, ParamList& params) {
    pushScope();
    for (auto& p : params) {
        if (p) declarePattern(p->name.get());
    }
    if (body) scanStmt(*body);
    popScope();
}

void ClosureScanner::scanExport(ExportDeclaration& e) {
    scanMaybeExpr(e.defaultExpr.get());
    if (e.declaration) scanStmt(*e.declaration);
}

}  // namespace parallel_detail

// =============================================================================
// Analyzer entry point
// =============================================================================
void Analyzer::checkParallelCall(CallExpr& call) {
    if (!call.callee || call.callee->kind != NodeKind::MemberExpr) return;
    auto& m = static_cast<MemberExpr&>(*call.callee);
    if (!parallel_detail::isParallelRoot(m.object.get())) return;
    if (call.nodeId != 0 && !parallelChecked_.insert(call.nodeId).second) return;

    const bool isFor = m.property == "for";
    const bool isRun = m.property == "run";
    const bool isReduce = m.property == "reduce";
    const bool isMap = m.property == "map";
    const auto& args = call.arguments;
    const Expr* firstArg = args.empty() ? nullptr : args.front().get();
    const bool firstIsRange =
        firstArg != nullptr && firstArg->kind == NodeKind::RangeExpr;
    const auto arrowAt = [&](std::size_t i) -> ArrowFunction* {
        if (i >= args.size() || !args[i]) return nullptr;
        Expr* a = args[i].get();
        if (!a || a->kind != NodeKind::ArrowFunction) return nullptr;
        return static_cast<ArrowFunction*>(a);
    };
    if (static_cast<Identifier&>(*m.object).name == "parallel" &&
        (m.property == "isIdle" || m.property == "whenIdle")) {
        if (args.size() != 1) {
            report(diagcode::kArityMismatch, call.span,
                   "parallel." + m.property + " takes one value to check");
        }
        return;
    }
    if (!isFor && !isRun && !isReduce && !isMap) {
        // `parallel.wait` / `parallel.join` / `parallel.all` /
        // `parallel.spawn`: no such member in spec §13.
        report(diagcode::kMemberNotFound, call.span,
               "parallel has no member '" + m.property + "'");
        return;
    }
    if (isMap) {
        auto* body = arrowAt(1);
        if (args.size() != 2 || !body || body->params.empty() || body->params.size() > 2) {
            report(diagcode::kArityMismatch, call.span,
                   "map takes an array and a closure with a value and optional index");
            return;
        }
    } else if (isFor || isReduce) {
        const std::size_t minArgs = isFor ? 2 : 3;
        if (args.size() != minArgs) {
            report(diagcode::kArityMismatch, call.span,
                   "arity mismatch: parallel." + m.property +
                       (isFor ? " takes a range and a closure"
                              : " takes a range, an initializer and a closure"));
            return;
        }
        if (!firstIsRange) {
            report(diagcode::kTypeMismatch, call.span,
                   "type mismatch: parallel." + m.property +
                       "'s first argument must be a range");
            return;
        }
        const std::size_t closureIndex = isFor ? 1 : 2;
        const std::size_t expectedParams = isFor ? 1 : 2;
        ArrowFunction* arrow = arrowAt(closureIndex);
        if (arrow == nullptr) {
            report(diagcode::kTypeMismatch, call.span,
                   isFor ? "parallel.for's second argument must be a closure: (i) => body"
                         : "parallel.reduce's third argument must be a closure: (acc, i) => result");
            return;
        }
        if (arrow != nullptr && arrow->params.size() != expectedParams) {
            const char* hint = isFor ? " (the index)" : " (the accumulator and the index)";
            report(diagcode::kArityMismatch, call.span,
                   "arity mismatch: parallel." + m.property +
                       "'s closure must take " +
                       std::to_string(expectedParams) + " parameter" +
                       (expectedParams == 1 ? "" : "s") + hint);
            return;
        }
    } else if (isRun) {
        if (args.empty()) {
            report(diagcode::kArityMismatch, call.span,
                   "parallel.run takes at least one callable");
            return;
        }
        for (const auto& a : args) {
            if (!a) continue;
            const Expr* e = a.get();
            if (e->kind != NodeKind::ArrowFunction) {
                report(diagcode::kTypeMismatch, call.span,
                       "type mismatch: parallel.run's arguments must be closures");
                return;
            }
        }
    }
    // `parallel.reduce` requires a `0..n` range as its first argument; the
    // diagnostic used to exist only in codegen (run mode). Expose it in the
    // frontend so check mode (the fixture corpus) reports it too: the
    // corpus's own diagnostic-location minimization pins line col to the
    // call's span.
    if (isReduce && !call.arguments.empty()) {
        const Expr* first = call.arguments.front().get();
        if (!first || first->kind != NodeKind::RangeExpr) {
            report(diagcode::kTypeMismatch, call.span,
                   "type mismatch: parallel.reduce's first argument must be a "
                   "range: parallel.reduce(0..n, init, (acc, i) => ...)");
        }
    }
    for (auto& a : call.arguments) {
        if (!a || a->kind != NodeKind::ArrowFunction) continue;
        auto& arrow = static_cast<ArrowFunction&>(*a);
        // Only the caller participates in promise scheduling.
        if (arrow.isAsync) {
            report(diagcode::kParallelClosureShape, arrow.span,
                   "a parallel.* closure cannot be async: "
                   "pool threads have no event loop, so an "
                   "await inside the closure would never be driven");
        } else if (isRun && !arrow.typeParams.empty()) {
            // `parallel.run(f1, ..., fN)` calls each closure with no
            // arguments, so a generic closure has no call site to infer its
            // type arguments from.
            report(diagcode::kParallelClosureShape, arrow.span,
                   "a parallel.run() closure cannot be generic: the call site "
                   "has no argument to infer its type parameters from");
        } else if (isRun && !arrow.params.empty()) {
            report(diagcode::kParallelClosureShape, arrow.span,
                   "a parallel.run() closure takes no parameters: the call "
                   "runs each closure with no arguments");
        }
        std::string induction;
        if (isFor && !arrow.params.empty() && arrow.params.front()) {
            induction = parallel_detail::boundName(arrow.params.front()->name.get());
        }
        parallel_detail::ClosureScanner scanner(
            induction, [this](const std::string& name) {
                Binding b;
                return lookup(name, b);
            });
        scanner.scan(arrow);
        for (parallel_detail::Finding& f : scanner.take()) {
            report(f.code, f.span, std::move(f.message));
        }
    }
}

// =============================================================================
// v0.4.0 silent proof side tables
//
// `computeFunctionEffects` (broader purity, compile-time memoization proof
// half, and interprocedural capture summaries), `computeStaticInitializers`
// (compile-time static initialization classification) and
// `computeDevirtualizedCalls` (closed-world devirtualization support).
// Every proof here is fail-closed and silent: nothing in this section
// reports a diagnostic, so observable behaviour is unchanged. A missing
// entry always means "not proved", never "proved false".
// =============================================================================
namespace {

// Names bound anywhere inside a binding pattern, in source order.
void boundNames(Node* node, std::vector<std::string>& out) {
    if (!node) return;
    switch (node->kind) {
        case NodeKind::Identifier:
            out.push_back(static_cast<Identifier&>(*node).name);
            return;
        case NodeKind::AssignmentPattern:
            boundNames(static_cast<AssignmentPattern&>(*node).left.get(), out);
            return;
        case NodeKind::RestElement:
            boundNames(static_cast<RestElement&>(*node).argument.get(), out);
            return;
        case NodeKind::ArrayPattern: {
            auto& ap = static_cast<ArrayPattern&>(*node);
            for (auto& el : ap.elements) boundNames(el.get(), out);
            if (ap.rest) boundNames(ap.rest.get(), out);
            return;
        }
        case NodeKind::ObjectPattern: {
            auto& op = static_cast<ObjectPattern&>(*node);
            for (auto& prop : op.properties) {
                if (prop) boundNames(prop->value.get(), out);
            }
            if (op.rest) boundNames(op.rest.get(), out);
            return;
        }
        default:
            return;
    }
}

bool isScalarType(const Type& t) {
    switch (t.kind) {
        case TypeKind::F64:
        case TypeKind::String:
        case TypeKind::Boolean:
        case TypeKind::Null:
        case TypeKind::Undefined:
        case TypeKind::Native:
        case TypeKind::Enum:
            return true;
        case TypeKind::Literal: {
            const Type base = t.literalBaseType();
            return base.kind == TypeKind::F64 || base.kind == TypeKind::String ||
                   base.kind == TypeKind::Boolean;
        }
        default:
            return false;
    }
}

// The std surfaces whose member calls are deterministic library code:
// arrays/strings/scalars and the Map/Set collections. User classes are
// deliberately absent - their methods are not analysed here.
bool isStdSurfaceType(const Type& t) {
    if (t.kind == TypeKind::Class) return t.name == "Map" || t.name == "Set";
    return isScalarType(t) || t.kind == TypeKind::Array;
}

struct FunctionCandidate {
    std::uint32_t nodeId = 0;
    std::string name;
    bool isArrow = false;
    bool isAsync = false;
    bool hasRefParam = false;
    bool expressionBody = true;
    bool paramShapeOk = true;   // every parameter binds exactly one name
    bool duplicateParams = false;
    ParamList* params = nullptr;
    Node* body = nullptr;
    std::vector<std::string> paramNames;
};

void fillCandidateParams(FunctionCandidate& cand, ParamList& params) {
    cand.params = &params;
    cand.hasRefParam = false;
    cand.paramShapeOk = true;
    for (auto& p : params) {
        if (!p) continue;
        if (p->isRef) cand.hasRefParam = true;
        std::vector<std::string> names;
        boundNames(p->name.get(), names);
        if (names.size() != 1) cand.paramShapeOk = false;
        for (const std::string& n : names) cand.paramNames.push_back(n);
    }
    for (std::size_t i = 0; i < cand.paramNames.size(); ++i) {
        for (std::size_t j = i + 1; j < cand.paramNames.size(); ++j) {
            if (cand.paramNames[i] == cand.paramNames[j]) cand.duplicateParams = true;
        }
    }
}

// One fail-soft enumeration walk over the whole unit: collects every
// free-function/arrow candidate, the getter names per class, the
// declarator->arrow binding map, and every CallExpr. Coverage gaps only
// ever shrink the proof set (never widen it), so kinds not descended
// here are safe.
struct UnitWalk {
    std::vector<FunctionCandidate> candidates;
    std::unordered_map<std::uint32_t, std::uint32_t> bindingToCandidate;
    std::unordered_map<std::string, std::unordered_set<std::string>> gettersByClass;
    std::vector<CallExpr*> calls;

    void addCandidate(std::uint32_t nodeId, const std::string& name, bool isArrow,
                      bool isAsync, ParamList& params, Node* body,
                      bool expressionBody) {
        if (nodeId == 0) return;
        FunctionCandidate cand;
        cand.nodeId = nodeId;
        cand.name = name;
        cand.isArrow = isArrow;
        cand.isAsync = isAsync;
        cand.expressionBody = expressionBody;
        cand.body = body;
        fillCandidateParams(cand, params);
        candidates.push_back(std::move(cand));
    }

    void pattern(Node* n) {
        if (!n) return;
        switch (n->kind) {
            case NodeKind::AssignmentPattern: {
                auto& ap = static_cast<AssignmentPattern&>(*n);
                pattern(ap.left.get());
                if (ap.right) expr(ap.right.get());
                return;
            }
            case NodeKind::RestElement:
                pattern(static_cast<RestElement&>(*n).argument.get());
                return;
            case NodeKind::ArrayPattern: {
                auto& ap = static_cast<ArrayPattern&>(*n);
                for (auto& el : ap.elements) pattern(el.get());
                if (ap.rest) pattern(ap.rest.get());
                return;
            }
            case NodeKind::ObjectPattern: {
                auto& op = static_cast<ObjectPattern&>(*n);
                for (auto& prop : op.properties) {
                    if (!prop) continue;
                    if (prop->computed && prop->key) expr(prop->key.get());
                    pattern(prop->value.get());
                }
                if (op.rest) pattern(op.rest.get());
                return;
            }
            default:
                return;
        }
    }

    void params(ParamList& list) {
        for (auto& p : list) {
            if (!p) continue;
            pattern(p->name.get());
            if (p->defaultValue) expr(p->defaultValue.get());
        }
    }

    void member(ClassMember& m, const std::string& className) {
        for (auto& d : m.decorators) if (d) expr(d.get());
        switch (m.kind) {
            case NodeKind::MethodDeclaration: {
                auto& md = static_cast<MethodDeclaration&>(m);
                if (md.key) expr(md.key.get());
                params(md.params);
                if (md.body) stmt(md.body.get());
                return;
            }
            case NodeKind::ConstructorDeclaration: {
                auto& cd = static_cast<ConstructorDeclaration&>(m);
                params(cd.params);
                if (cd.body) stmt(cd.body.get());
                return;
            }
            case NodeKind::AccessorDeclaration: {
                auto& ad = static_cast<AccessorDeclaration&>(m);
                if (ad.key) expr(ad.key.get());
                if (ad.accessor == AccessorKind::Get && !ad.computed &&
                    ad.key && !className.empty()) {
                    if (ad.key->kind == NodeKind::Identifier) {
                        gettersByClass[className].insert(
                            static_cast<Identifier&>(*ad.key).name);
                    } else if (ad.key->kind == NodeKind::StringLiteral) {
                        gettersByClass[className].insert(
                            static_cast<StringLiteral&>(*ad.key).value);
                    }
                }
                params(ad.params);
                if (ad.body) stmt(ad.body.get());
                return;
            }
            case NodeKind::PropertyDeclaration: {
                auto& pd = static_cast<PropertyDeclaration&>(m);
                if (pd.key) expr(pd.key.get());
                if (pd.initializer) expr(pd.initializer.get());
                return;
            }
            case NodeKind::StaticBlock:
                if (auto* b = static_cast<StaticBlock&>(m).body.get()) stmt(b);
                return;
            default:
                return;
        }
    }

    void stmt(Stmt* s) {
        if (!s) return;
        switch (s->kind) {
            case NodeKind::BlockStatement:
                for (auto& inner : static_cast<BlockStatement&>(*s).body) {
                    stmt(inner.get());
                }
                return;
            case NodeKind::expressionstatement: {
                auto& es = static_cast<expressionstatement&>(*s);
                if (es.expression) expr(es.expression.get());
                return;
            }
            case NodeKind::VariableDeclaration: {
                auto& vd = static_cast<VariableDeclaration&>(*s);
                for (auto& d : vd.declarations) {
                    if (!d) continue;
                    pattern(d->id.get());
                    if (d->init) expr(d->init.get());
                    if (d->id && d->id->kind == NodeKind::Identifier &&
                        d->init && d->init->kind == NodeKind::ArrowFunction &&
                        d->nodeId != 0) {
                        bindingToCandidate[d->nodeId] = d->init->nodeId;
                    }
                }
                return;
            }
            case NodeKind::FunctionDeclaration: {
                auto& fn = static_cast<FunctionDeclaration&>(*s);
                addCandidate(fn.nodeId, fn.name, false, fn.isAsync, fn.params,
                             fn.body.get(), false);
                params(fn.params);
                if (fn.body) stmt(fn.body.get());
                return;
            }
            case NodeKind::ClassDeclaration: {
                auto& cd = static_cast<ClassDeclaration&>(*s);
                for (auto& dec : cd.decorators) if (dec) expr(dec.get());
                for (auto& mem : cd.members) if (mem) member(*mem, cd.name);
                return;
            }
            case NodeKind::EnumDeclaration: {
                auto& ed = static_cast<EnumDeclaration&>(*s);
                for (auto& mem : ed.members) {
                    if (mem && mem->initializer) expr(mem->initializer.get());
                }
                return;
            }
            case NodeKind::IfStatement: {
                auto& is = static_cast<IfStatement&>(*s);
                if (is.condition) expr(is.condition.get());
                stmt(is.thenBranch.get());
                stmt(is.elseBranch.get());
                return;
            }
            case NodeKind::WhileStatement: {
                auto& w = static_cast<WhileStatement&>(*s);
                if (w.condition) expr(w.condition.get());
                stmt(w.body.get());
                return;
            }
            case NodeKind::DoWhileStatement: {
                auto& dw = static_cast<DoWhileStatement&>(*s);
                stmt(dw.body.get());
                if (dw.condition) expr(dw.condition.get());
                return;
            }
            case NodeKind::ForStatement: {
                auto& f = static_cast<ForStatement&>(*s);
                if (f.init) {
                    if (f.init->kind == NodeKind::VariableDeclaration) {
                        stmt(static_cast<Stmt*>(f.init.get()));
                    } else {
                        stmt(static_cast<Stmt*>(f.init.get()));
                    }
                }
                if (f.condition) expr(f.condition.get());
                if (f.update) expr(f.update.get());
                stmt(f.body.get());
                return;
            }
            case NodeKind::ForOfStatement: {
                auto& f = static_cast<ForOfStatement&>(*s);
                if (f.left) {
                    if (f.left->kind == NodeKind::VariableDeclaration) {
                        stmt(static_cast<Stmt*>(f.left.get()));
                    } else {
                        pattern(f.left.get());
                    }
                }
                if (f.right) expr(f.right.get());
                stmt(f.body.get());
                return;
            }
            case NodeKind::ForInStatement: {
                auto& f = static_cast<ForInStatement&>(*s);
                if (f.left) {
                    if (f.left->kind == NodeKind::VariableDeclaration) {
                        stmt(static_cast<Stmt*>(f.left.get()));
                    } else {
                        pattern(f.left.get());
                    }
                }
                if (f.right) expr(f.right.get());
                stmt(f.body.get());
                return;
            }
            case NodeKind::SwitchStatement: {
                auto& sw = static_cast<SwitchStatement&>(*s);
                if (sw.discriminant) expr(sw.discriminant.get());
                for (auto& c : sw.cases) {
                    if (!c) continue;
                    if (c->test) expr(c->test.get());
                    for (auto& inner : c->statements) stmt(inner.get());
                }
                return;
            }
            case NodeKind::TryStatement: {
                auto& ts = static_cast<TryStatement&>(*s);
                stmt(ts.tryBlock.get());
                if (ts.handler) {
                    pattern(ts.handler->param.get());
                    stmt(ts.handler->body.get());
                }
                stmt(ts.finallyBlock.get());
                return;
            }
            case NodeKind::LabeledStatement:
                stmt(static_cast<LabeledStatement&>(*s).body.get());
                return;
            case NodeKind::ReturnStatement: {
                auto& r = static_cast<ReturnStatement&>(*s);
                if (r.argument) expr(r.argument.get());
                return;
            }
            case NodeKind::ThrowStatement: {
                auto& t = static_cast<ThrowStatement&>(*s);
                if (t.argument) expr(t.argument.get());
                return;
            }
            case NodeKind::ExportDeclaration: {
                auto& e = static_cast<ExportDeclaration&>(*s);
                if (e.defaultExpr) expr(e.defaultExpr.get());
                if (e.declaration) stmt(e.declaration.get());
                return;
            }
            default:
                return;
        }
    }

    void expr(Expr* e) {
        if (!e) return;
        switch (e->kind) {
            case NodeKind::ArrowFunction: {
                auto& arrow = static_cast<ArrowFunction&>(*e);
                addCandidate(arrow.nodeId, "", true, arrow.isAsync, arrow.params,
                             arrow.body.get(), arrow.expressionBody);
                params(arrow.params);
                if (arrow.body) {
                    if (arrow.expressionBody) {
                        expr(static_cast<Expr*>(arrow.body.get()));
                    } else {
                        stmt(static_cast<Stmt*>(arrow.body.get()));
                    }
                }
                return;
            }
            case NodeKind::CallExpr: {
                auto& c = static_cast<CallExpr&>(*e);
                calls.push_back(&c);
                expr(c.callee.get());
                for (auto& a : c.arguments) if (a) expr(a.get());
                return;
            }
            case NodeKind::NewExpr: {
                auto& n = static_cast<NewExpr&>(*e);
                expr(n.callee.get());
                for (auto& a : n.arguments) if (a) expr(a.get());
                return;
            }
            case NodeKind::MemberExpr:
                expr(static_cast<MemberExpr&>(*e).object.get());
                return;
            case NodeKind::IndexExpr: {
                auto& ix = static_cast<IndexExpr&>(*e);
                expr(ix.object.get());
                expr(ix.index.get());
                return;
            }
            case NodeKind::BinaryExpr: {
                auto& b = static_cast<BinaryExpr&>(*e);
                expr(b.left.get());
                expr(b.right.get());
                return;
            }
            case NodeKind::LogicalExpr: {
                auto& l = static_cast<LogicalExpr&>(*e);
                expr(l.left.get());
                expr(l.right.get());
                return;
            }
            case NodeKind::ConditionalExpr: {
                auto& c = static_cast<ConditionalExpr&>(*e);
                expr(c.condition.get());
                expr(c.whenTrue.get());
                expr(c.whenFalse.get());
                return;
            }
            case NodeKind::UnaryExpr: {
                auto& u = static_cast<UnaryExpr&>(*e);
                expr(u.operand.get());
                return;
            }
            case NodeKind::UpdateExpr: {
                auto& u = static_cast<UpdateExpr&>(*e);
                if (u.operand) expr(u.operand.get());
                return;
            }
            case NodeKind::AssignmentExpr: {
                auto& a = static_cast<AssignmentExpr&>(*e);
                expr(a.target.get());
                expr(a.value.get());
                return;
            }
            case NodeKind::AwaitExpr:
                expr(static_cast<AwaitExpr&>(*e).argument.get());
                return;
            case NodeKind::RangeExpr: {
                auto& r = static_cast<RangeExpr&>(*e);
                expr(r.start.get());
                expr(r.end.get());
                return;
            }
            case NodeKind::AsExpr:
                expr(static_cast<AsExpr&>(*e).expression.get());
                return;
            case NodeKind::NonNullExpr:
                expr(static_cast<NonNullExpr&>(*e).expression.get());
                return;
            case NodeKind::WeakExpr:
                expr(static_cast<WeakExpr&>(*e).value.get());
                return;
            case NodeKind::SpreadElement:
                expr(static_cast<SpreadElement&>(*e).argument.get());
                return;
            case NodeKind::ArrayLiteral:
                for (auto& el : static_cast<ArrayLiteral&>(*e).elements) {
                    if (el) expr(el.get());
                }
                return;
            case NodeKind::ObjectLiteral:
                for (auto& prop : static_cast<ObjectLiteral&>(*e).properties) {
                    if (!prop) continue;
                    if (prop->key) expr(prop->key.get());
                    if (prop->value) expr(prop->value.get());
                }
                return;
            case NodeKind::TemplateLiteral:
                for (auto& sub : static_cast<TemplateLiteral&>(*e).expressions) {
                    if (sub) expr(sub.get());
                }
                return;
            default:
                return;
        }
    }
};

struct EffectEdge {
    std::uint32_t callee = 0;
    std::uint32_t callerParam = 0;
    std::uint32_t calleeParam = 0;
};

struct EffectContext {
    const SemaResult* out = nullptr;
    const std::unordered_map<std::uint32_t, FunctionCandidate>* candidates = nullptr;
    const std::unordered_map<std::uint32_t, std::uint32_t>* bindingToCandidate =
        nullptr;
    const std::unordered_map<std::string, std::unordered_set<std::string>>*
        gettersByClass = nullptr;
    const std::unordered_set<std::uint32_t>* pureSet = nullptr;
    std::function<std::optional<double>(const Expr&)> constantNumber;
    std::function<const ClassInfo*(const std::string&)> findClass;
    std::function<const ClassMemberInfo*(const ClassInfo&, const std::string&)>
        findMember;
};

// Fail-closed effect scan of one candidate body. `violates_` means "purity
// could not be proved (given the current pure-set for callees)"; every
// construct not explicitly proved harmless sets it. Parameter effects are
// tracked separately from purity (see FunctionEffects in analysis.hpp).
struct EffectScanner {
    EffectScanner(const EffectContext& ctx, const FunctionCandidate& cand)
        : ctx_(ctx), cand_(cand) {}

    const EffectContext& ctx_;
    const FunctionCandidate& cand_;
    bool violates_ = false;
    bool mayAllocate_ = false;
    bool mayTrap_ = false;
    bool mayThrow_ = false;
    bool readsMutable_ = false;
    std::vector<std::uint32_t> paramBits_;
    std::unordered_set<std::uint32_t> calleeSet_;
    std::vector<EffectEdge> edges_;

    void run() {
        if (cand_.paramShapeOk) {
            paramBits_.assign(cand_.paramNames.size(), 0);
        }
        pushScope();
        if (cand_.params != nullptr) {
            for (auto& p : *cand_.params) {
                if (!p) continue;
                patternDefaults(p->name.get());
                if (p->defaultValue) scanExpr(*p->defaultValue);
                declarePatternNames(p->name.get());
            }
        }
        if (cand_.body != nullptr) {
            if (cand_.expressionBody) {
                scanExpr(*static_cast<Expr*>(cand_.body));
            } else {
                scanStmt(*static_cast<Stmt*>(cand_.body));
            }
        }
        popScope();
    }

    // --- scope helpers -------------------------------------------------------
    void pushScope() {
        scopes_.emplace_back();
        aliases_.emplace_back();
    }
    void popScope() {
        if (!scopes_.empty()) scopes_.pop_back();
        if (!aliases_.empty()) aliases_.pop_back();
    }
    void declareName(const std::string& name) {
        if (!name.empty() && !scopes_.empty()) scopes_.back().insert(name);
    }
    void declarePatternNames(Node* pattern) {
        std::vector<std::string> names;
        boundNames(pattern, names);
        for (const std::string& n : names) declareName(n);
    }
    bool isDeclaredLocalName(const std::string& name) const {
        for (const auto& scope : scopes_) {
            if (scope.count(name) != 0) return true;
        }
        return false;
    }
    // Parameter index when `name` still denotes the parameter (not a
    // shadowing local declared in a deeper scope); -1 otherwise.
    int paramIndexVisible(const std::string& name) const {
        for (std::size_t i = scopes_.size(); i-- > 0;) {
            if (scopes_[i].count(name) == 0) continue;
            if (i != 0) return -1;
            for (std::size_t p = 0; p < cand_.paramNames.size(); ++p) {
                if (cand_.paramNames[p] == name) return static_cast<int>(p);
            }
            return -1;
        }
        return -1;
    }
    int aliasParamIndex(const std::string& name) const {
        for (std::size_t i = scopes_.size(); i-- > 0;) {
            if (scopes_[i].count(name) == 0) continue;
            const auto it = aliases_[i].find(name);
            return it == aliases_[i].end() ? -1 : static_cast<int>(it->second);
        }
        return -1;
    }
    int rootParamIndex(Expr* e) const {
        Identifier* root = parallel_detail::rootIdentifier(e);
        if (root == nullptr) return -1;
        const int direct = paramIndexVisible(root->name);
        if (direct >= 0) return direct;
        return aliasParamIndex(root->name);
    }
    void setParamBit(int idx, std::uint32_t bits) {
        if (idx < 0) return;
        if (static_cast<std::size_t>(idx) >= paramBits_.size()) return;
        paramBits_[static_cast<std::size_t>(idx)] |= bits;
    }
    void markAlias(const std::string& name, int paramIdx) {
        if (paramIdx < 0) return;
        for (std::size_t i = scopes_.size(); i-- > 0;) {
            if (scopes_[i].count(name) != 0) {
                aliases_[i][name] = static_cast<std::uint32_t>(paramIdx);
                return;
            }
        }
    }

    // --- table lookups -------------------------------------------------------
    const Type* typeOf(const Node& n) const {
        if (ctx_.out == nullptr || n.nodeId == 0) return nullptr;
        const auto it = ctx_.out->nodeTypes.find(n.nodeId);
        return it == ctx_.out->nodeTypes.end() ? nullptr : &it->second;
    }
    const SymbolInfo* symbolOf(std::uint32_t declId) const {
        if (ctx_.out == nullptr || declId == 0) return nullptr;
        const auto it = ctx_.out->symbols.find(declId);
        return it == ctx_.out->symbols.end() ? nullptr : &it->second;
    }
    std::uint32_t resolvedDecl(const Identifier& id) const {
        if (ctx_.out == nullptr || id.nodeId == 0) return 0;
        const auto it = ctx_.out->resolvedBindings.find(id.nodeId);
        return it == ctx_.out->resolvedBindings.end() ? 0 : it->second;
    }

    enum class NameClass {
        Local,
        Param,
        AliasParam,
        FunctionValue,
        ConstScalar,
        ConstObject,
        MutableGlobal,
        Unknown,
    };

    NameClass classifyName(Identifier& id) const {
        if (paramIndexVisible(id.name) >= 0) return NameClass::Param;
        if (aliasParamIndex(id.name) >= 0) return NameClass::AliasParam;
        if (isDeclaredLocalName(id.name)) return NameClass::Local;
        const SymbolInfo* sym = symbolOf(resolvedDecl(id));
        if (sym == nullptr) return NameClass::Unknown;
        if (sym->isFunction) return NameClass::FunctionValue;
        if (sym->isConst) {
            return isScalarType(sym->type) ? NameClass::ConstScalar
                                           : NameClass::ConstObject;
        }
        return NameClass::MutableGlobal;
    }

    void patternDefaults(Node* pattern) {
        if (!pattern) return;
        switch (pattern->kind) {
            case NodeKind::AssignmentPattern: {
                auto& ap = static_cast<AssignmentPattern&>(*pattern);
                patternDefaults(ap.left.get());
                if (ap.right) scanExpr(*ap.right);
                return;
            }
            case NodeKind::RestElement:
                patternDefaults(static_cast<RestElement&>(*pattern).argument.get());
                return;
            case NodeKind::ArrayPattern: {
                auto& ap = static_cast<ArrayPattern&>(*pattern);
                for (auto& el : ap.elements) patternDefaults(el.get());
                if (ap.rest) patternDefaults(ap.rest.get());
                return;
            }
            case NodeKind::ObjectPattern: {
                auto& op = static_cast<ObjectPattern&>(*pattern);
                for (auto& prop : op.properties) {
                    if (!prop) continue;
                    if (prop->computed && prop->key) scanExpr(*prop->key);
                    patternDefaults(prop->value.get());
                }
                if (op.rest) patternDefaults(op.rest.get());
                return;
            }
            default:
                return;
        }
    }

    void scanVarDecl(VariableDeclaration& vd) {
        for (auto& d : vd.declarations) {
            if (!d) continue;
            patternDefaults(d->id.get());
            int initParam = -1;
            if (d->init) {
                initParam = rootParamIndex(d->init.get());
                scanExpr(*d->init);
            }
            if (d->type) {
                // Type nodes carry no executable effect.
            }
            declarePatternNames(d->id.get());
            if (initParam >= 0) {
                std::vector<std::string> names;
                boundNames(d->id.get(), names);
                for (const std::string& n : names) markAlias(n, initParam);
            }
        }
    }

    // --- statements ------------------------------------------------------------
    void scanStmt(Stmt& s) {
        switch (s.kind) {
            case NodeKind::BlockStatement: {
                auto& b = static_cast<BlockStatement&>(s);
                pushScope();
                for (auto& inner : b.body) if (inner) scanStmt(*inner);
                popScope();
                return;
            }
            case NodeKind::expressionstatement: {
                auto& es = static_cast<expressionstatement&>(s);
                if (es.expression) scanExpr(*es.expression);
                return;
            }
            case NodeKind::VariableDeclaration:
                scanVarDecl(static_cast<VariableDeclaration&>(s));
                return;
            case NodeKind::FunctionDeclaration: {
                // A nested declaration is a closure this scan does not
                // model; fail closed and bind its name locally.
                auto& fn = static_cast<FunctionDeclaration&>(s);
                violates_ = true;
                declareName(fn.name);
                return;
            }
            case NodeKind::ClassDeclaration: {
                violates_ = true;
                declareName(static_cast<ClassDeclaration&>(s).name);
                return;
            }
            case NodeKind::EnumDeclaration: {
                auto& ed = static_cast<EnumDeclaration&>(s);
                declareName(ed.name);
                for (auto& mem : ed.members) {
                    if (mem && mem->initializer) scanExpr(*mem->initializer);
                }
                return;
            }
            case NodeKind::IfStatement: {
                auto& is = static_cast<IfStatement&>(s);
                if (is.condition) scanExpr(*is.condition);
                if (is.thenBranch) scanStmt(*is.thenBranch);
                if (is.elseBranch) scanStmt(*is.elseBranch);
                return;
            }
            case NodeKind::WhileStatement: {
                auto& w = static_cast<WhileStatement&>(s);
                if (w.condition) scanExpr(*w.condition);
                if (w.body) scanStmt(*w.body);
                return;
            }
            case NodeKind::DoWhileStatement: {
                auto& dw = static_cast<DoWhileStatement&>(s);
                if (dw.body) scanStmt(*dw.body);
                if (dw.condition) scanExpr(*dw.condition);
                return;
            }
            case NodeKind::ForStatement: {
                auto& f = static_cast<ForStatement&>(s);
                pushScope();
                if (f.init) {
                    if (f.init->kind == NodeKind::VariableDeclaration) {
                        scanStmt(static_cast<Stmt&>(*f.init));
                    } else if (f.init->kind == NodeKind::expressionstatement) {
                        scanStmt(static_cast<Stmt&>(*f.init));
                    } else {
                        violates_ = true;
                    }
                }
                if (f.condition) scanExpr(*f.condition);
                if (f.update) scanExpr(*f.update);
                if (f.body) scanStmt(*f.body);
                popScope();
                return;
            }
            case NodeKind::ForOfStatement: {
                auto& f = static_cast<ForOfStatement&>(s);
                const int rightParam = f.right ? rootParamIndex(f.right.get()) : -1;
                if (f.right) scanExpr(*f.right);
                pushScope();
                if (f.left && f.left->kind == NodeKind::VariableDeclaration) {
                    scanVarDecl(static_cast<VariableDeclaration&>(*f.left));
                } else if (f.left) {
                    patternDefaults(f.left.get());
                    declarePatternNames(f.left.get());
                }
                if (rightParam >= 0 && f.left &&
                    f.left->kind == NodeKind::VariableDeclaration) {
                    auto& leftDecl =
                        static_cast<VariableDeclaration&>(*f.left);
                    for (auto& d : leftDecl.declarations) {
                        if (!d) continue;
                        std::vector<std::string> names;
                        boundNames(d->id.get(), names);
                        for (const std::string& n : names) {
                            markAlias(n, rightParam);
                        }
                    }
                } else if (rightParam >= 0 && f.left) {
                    std::vector<std::string> names;
                    boundNames(f.left.get(), names);
                    for (const std::string& n : names) markAlias(n, rightParam);
                }
                if (f.body) scanStmt(*f.body);
                popScope();
                return;
            }
            case NodeKind::ForInStatement: {
                auto& f = static_cast<ForInStatement&>(s);
                if (f.right) scanExpr(*f.right);
                pushScope();
                if (f.left && f.left->kind == NodeKind::VariableDeclaration) {
                    scanVarDecl(static_cast<VariableDeclaration&>(*f.left));
                } else if (f.left) {
                    patternDefaults(f.left.get());
                    declarePatternNames(f.left.get());
                }
                if (f.body) scanStmt(*f.body);
                popScope();
                return;
            }
            case NodeKind::SwitchStatement: {
                auto& sw = static_cast<SwitchStatement&>(s);
                if (sw.discriminant) scanExpr(*sw.discriminant);
                for (auto& c : sw.cases) {
                    if (!c) continue;
                    pushScope();
                    if (c->test) scanExpr(*c->test);
                    for (auto& inner : c->statements) if (inner) scanStmt(*inner);
                    popScope();
                }
                return;
            }
            case NodeKind::TryStatement: {
                auto& ts = static_cast<TryStatement&>(s);
                if (ts.tryBlock) scanStmt(*ts.tryBlock);
                if (ts.handler) {
                    pushScope();
                    patternDefaults(ts.handler->param.get());
                    declarePatternNames(ts.handler->param.get());
                    if (ts.handler->body) scanStmt(*ts.handler->body);
                    popScope();
                }
                if (ts.finallyBlock) scanStmt(*ts.finallyBlock);
                return;
            }
            case NodeKind::ReturnStatement: {
                auto& r = static_cast<ReturnStatement&>(s);
                if (r.argument) {
                    const int idx = rootParamIndex(r.argument.get());
                    scanExpr(*r.argument);
                    if (idx >= 0) {
                        std::uint32_t bits = ParamEffect::kMayEscape;
                        if (r.argument->kind == NodeKind::Identifier) {
                            bits |= ParamEffect::kMayReturn;
                        }
                        setParamBit(idx, bits);
                    }
                }
                return;
            }
            case NodeKind::ThrowStatement: {
                auto& t = static_cast<ThrowStatement&>(s);
                if (t.argument) scanExpr(*t.argument);
                mayThrow_ = true;
                violates_ = true;
                return;
            }
            case NodeKind::LabeledStatement: {
                auto& l = static_cast<LabeledStatement&>(s);
                if (l.body) scanStmt(*l.body);
                return;
            }
            case NodeKind::ExportDeclaration: {
                auto& e = static_cast<ExportDeclaration&>(s);
                if (e.defaultExpr) scanExpr(*e.defaultExpr);
                if (e.declaration) scanStmt(*e.declaration);
                else violates_ = true;
                return;
            }
            case NodeKind::BreakStatement:
            case NodeKind::ContinueStatement:
            case NodeKind::EmptyStatement:
            case NodeKind::InterfaceDeclaration:
            case NodeKind::TypeAliasDeclaration:
            case NodeKind::ImportDeclaration:
                if (s.kind == NodeKind::ImportDeclaration) violates_ = true;
                return;
            default:
                violates_ = true;
                return;
        }
    }

    // --- expressions -----------------------------------------------------------
    void scanExpr(Expr& e) {
        switch (e.kind) {
            case NodeKind::NumberLiteral:
            case NodeKind::StringLiteral:
            case NodeKind::BoolLiteral:
            case NodeKind::NullLiteral:
            case NodeKind::UndefinedLiteral:
                return;
            case NodeKind::RegExpLiteral:
                mayAllocate_ = true;
                return;
            case NodeKind::Identifier:
                scanIdentifierRead(static_cast<Identifier&>(e));
                return;
            case NodeKind::ThisExpr:
                violates_ = true;
                readsMutable_ = true;
                return;
            case NodeKind::TemplateLiteral: {
                auto& tl = static_cast<TemplateLiteral&>(e);
                mayAllocate_ = true;
                for (auto& sub : tl.expressions) if (sub) scanExpr(*sub);
                return;
            }
            case NodeKind::MemberExpr:
                scanMemberRead(static_cast<MemberExpr&>(e));
                return;
            case NodeKind::IndexExpr: {
                auto& ix = static_cast<IndexExpr&>(e);
                if (ix.object) {
                    scanExpr(*ix.object);
                    if (typeOf(*ix.object) == nullptr) violates_ = true;
                } else {
                    violates_ = true;
                }
                if (ix.index) scanExpr(*ix.index);
                mayTrap_ = true;
                return;
            }
            case NodeKind::CallExpr:
                scanCall(static_cast<CallExpr&>(e));
                return;
            case NodeKind::NewExpr: {
                auto& n = static_cast<NewExpr&>(e);
                if (n.callee) scanExpr(*n.callee);
                for (auto& a : n.arguments) if (a) scanExpr(*a);
                violates_ = true;
                mayAllocate_ = true;
                for (auto& a : n.arguments) {
                    if (a) {
                        setParamBit(rootParamIndex(a.get()),
                                    ParamEffect::kMayEscape |
                                        ParamEffect::kMayMutate);
                    }
                }
                return;
            }
            case NodeKind::UnaryExpr: {
                auto& u = static_cast<UnaryExpr&>(e);
                if (u.op == UnaryOp::Delete) violates_ = true;
                if (u.operand) scanExpr(*u.operand);
                return;
            }
            case NodeKind::UpdateExpr: {
                auto& u = static_cast<UpdateExpr&>(e);
                if (u.operand) scanTarget(*u.operand);
                else violates_ = true;
                return;
            }
            case NodeKind::BinaryExpr: {
                auto& b = static_cast<BinaryExpr&>(e);
                if (b.left) scanExpr(*b.left);
                const bool rightIsOperand =
                    !(b.op == BinaryOp::Instanceof && b.right &&
                      b.right->kind == NodeKind::Identifier);
                if (b.right && rightIsOperand) scanExpr(*b.right);
                if (b.op == BinaryOp::Divide || b.op == BinaryOp::Modulo) {
                    bool proved = false;
                    if (b.right && ctx_.constantNumber) {
                        const auto v = ctx_.constantNumber(*b.right);
                        proved = v.has_value() && *v != 0.0;
                    }
                    if (!proved) mayTrap_ = true;
                } else if (b.op == BinaryOp::Power) {
                    mayTrap_ = true;
                }
                return;
            }
            case NodeKind::LogicalExpr: {
                auto& l = static_cast<LogicalExpr&>(e);
                if (l.left) scanExpr(*l.left);
                if (l.right) scanExpr(*l.right);
                return;
            }
            case NodeKind::ConditionalExpr: {
                auto& c = static_cast<ConditionalExpr&>(e);
                if (c.condition) scanExpr(*c.condition);
                if (c.whenTrue) scanExpr(*c.whenTrue);
                if (c.whenFalse) scanExpr(*c.whenFalse);
                return;
            }
            case NodeKind::AssignmentExpr: {
                auto& a = static_cast<AssignmentExpr&>(e);
                const int valueParam =
                    a.value ? rootParamIndex(a.value.get()) : -1;
                if (a.value) scanExpr(*a.value);
                if (a.target) {
                    scanTarget(*a.target);
                    if (valueParam >= 0 &&
                        a.target->kind == NodeKind::Identifier) {
                        markAlias(static_cast<Identifier&>(*a.target).name,
                                  valueParam);
                    }
                } else {
                    violates_ = true;
                }
                return;
            }
            case NodeKind::ArrowFunction:
                // Closure creation, unmodelled here: fail closed. The
                // arrow is enumerated as its own candidate elsewhere.
                violates_ = true;
                mayAllocate_ = true;
                return;
            case NodeKind::AwaitExpr: {
                auto& a = static_cast<AwaitExpr&>(e);
                if (a.argument) scanExpr(*a.argument);
                violates_ = true;
                return;
            }
            case NodeKind::RangeExpr: {
                auto& r = static_cast<RangeExpr&>(e);
                if (r.start) scanExpr(*r.start);
                if (r.end) scanExpr(*r.end);
                return;
            }
            case NodeKind::AsExpr: {
                auto& a = static_cast<AsExpr&>(e);
                if (a.expression) scanExpr(*a.expression);
                return;
            }
            case NodeKind::NonNullExpr: {
                auto& n = static_cast<NonNullExpr&>(e);
                if (n.expression) scanExpr(*n.expression);
                mayTrap_ = true;
                return;
            }
            case NodeKind::WeakExpr: {
                auto& w = static_cast<WeakExpr&>(e);
                if (w.value) scanExpr(*w.value);
                violates_ = true;
                return;
            }
            case NodeKind::SpreadElement: {
                auto& sp = static_cast<SpreadElement&>(e);
                const int idx =
                    sp.argument ? rootParamIndex(sp.argument.get()) : -1;
                const Type* at = sp.argument ? typeOf(*sp.argument) : nullptr;
                if (sp.argument) scanExpr(*sp.argument);
                if (idx >= 0) {
                    setParamBit(idx, ParamEffect::kMayEscape |
                                         ParamEffect::kMayMutate);
                }
                if (at == nullptr || (at->kind != TypeKind::Array &&
                                      at->kind != TypeKind::String)) {
                    violates_ = true;
                }
                return;
            }
            case NodeKind::ArrayLiteral: {
                auto& al = static_cast<ArrayLiteral&>(e);
                mayAllocate_ = true;
                for (auto& el : al.elements) {
                    if (!el) continue;
                    const int idx = rootParamIndex(el.get());
                    scanExpr(*el);
                    if (idx >= 0) {
                        setParamBit(idx, ParamEffect::kMayEscape);
                    }
                }
                return;
            }
            case NodeKind::ObjectLiteral: {
                auto& ol = static_cast<ObjectLiteral&>(e);
                mayAllocate_ = true;
                for (auto& prop : ol.properties) {
                    if (!prop) continue;
                    if (prop->computed && prop->key) scanExpr(*prop->key);
                    if (prop->value) {
                        const int idx = rootParamIndex(prop->value.get());
                        scanExpr(*prop->value);
                        if (idx >= 0) {
                            setParamBit(idx, ParamEffect::kMayEscape);
                        }
                    }
                }
                return;
            }
            default:
                violates_ = true;
                return;
        }
    }

    void scanIdentifierRead(Identifier& id) {
        switch (classifyName(id)) {
            case NameClass::Local:
            case NameClass::Param:
            case NameClass::AliasParam:
            case NameClass::FunctionValue:
            case NameClass::ConstScalar:
                return;
            case NameClass::ConstObject:
            case NameClass::MutableGlobal:
                violates_ = true;
                readsMutable_ = true;
                return;
            case NameClass::Unknown:
                violates_ = true;
                return;
        }
    }

    void scanMemberRead(MemberExpr& m) {
        if (m.object) scanExpr(*m.object);
        mayTrap_ = true;
        const Type* rt = m.object ? typeOf(*m.object) : nullptr;
        if (rt == nullptr) {
            violates_ = true;
            return;
        }
        if (rt->kind != TypeKind::Class) return;
        const ClassInfo* ci =
            ctx_.findClass ? ctx_.findClass(rt->name) : nullptr;
        if (ci == nullptr) {
            violates_ = true;
            return;
        }
        if (ctx_.gettersByClass != nullptr) {
            const auto git = ctx_.gettersByClass->find(rt->name);
            if (git != ctx_.gettersByClass->end() &&
                git->second.count(m.property) != 0) {
                violates_ = true;
                readsMutable_ = true;
                return;
            }
        }
        const ClassMemberInfo* mem =
            ctx_.findMember ? ctx_.findMember(*ci, m.property) : nullptr;
        if (mem == nullptr) violates_ = true;
    }

    void scanTarget(Expr& target) {
        switch (target.kind) {
            case NodeKind::Identifier: {
                auto& id = static_cast<Identifier&>(target);
                switch (classifyName(id)) {
                    case NameClass::Local:
                    case NameClass::Param:
                    case NameClass::AliasParam:
                        return;
                    default:
                        violates_ = true;
                        return;
                }
            }
            case NodeKind::MemberExpr:
            case NodeKind::IndexExpr: {
                Expr* object = target.kind == NodeKind::MemberExpr
                                   ? static_cast<MemberExpr&>(target)
                                         .object.get()
                                   : static_cast<IndexExpr&>(target)
                                         .object.get();
                Expr* index = target.kind == NodeKind::IndexExpr
                                  ? static_cast<IndexExpr&>(target)
                                        .index.get()
                                  : nullptr;
                const int idx = object ? rootParamIndex(object) : -1;
                if (object) scanExpr(*object);
                if (index) scanExpr(*index);
                if (idx >= 0) {
                    setParamBit(idx, ParamEffect::kMayMutate);
                    return;
                }
                Identifier* root =
                    object ? parallel_detail::rootIdentifier(object) : nullptr;
                if (root != nullptr && isDeclaredLocalName(root->name) &&
                    paramIndexVisible(root->name) < 0 &&
                    aliasParamIndex(root->name) < 0) {
                    return;  // write through a function-local object
                }
                violates_ = true;
                return;
            }
            case NodeKind::ArrayLiteral: {
                auto& al = static_cast<ArrayLiteral&>(target);
                for (auto& el : al.elements) {
                    if (!el) continue;
                    if (el->kind == NodeKind::SpreadElement) {
                        auto* arg =
                            static_cast<SpreadElement&>(*el).argument.get();
                        if (arg) scanTarget(*arg);
                    } else {
                        scanTarget(*el);
                    }
                }
                return;
            }
            case NodeKind::ObjectLiteral: {
                auto& ol = static_cast<ObjectLiteral&>(target);
                for (auto& prop : ol.properties) {
                    if (!prop) continue;
                    if (prop->computed && prop->key) scanExpr(*prop->key);
                    if (prop->value) scanTarget(*prop->value);
                }
                return;
            }
            default:
                scanExpr(target);
                violates_ = true;
                return;
        }
    }

    void markArgParams(const std::vector<int>& argParam, std::uint32_t bits) {
        for (int idx : argParam) setParamBit(idx, bits);
    }

    void scanCall(CallExpr& c) {
        std::vector<int> argParam;
        argParam.reserve(c.arguments.size());
        for (auto& a : c.arguments) {
            if (!a) {
                argParam.push_back(-1);
                continue;
            }
            const int idx = rootParamIndex(a.get());
            scanExpr(*a);
            argParam.push_back(idx);
        }
        const std::uint32_t kAll =
            ParamEffect::kMayEscape | ParamEffect::kMayMutate;
        if (!c.callee) {
            violates_ = true;
            markArgParams(argParam, kAll);
            return;
        }
        if (c.callee->kind == NodeKind::Identifier) {
            auto& id = static_cast<Identifier&>(*c.callee);
            const bool valueName = paramIndexVisible(id.name) >= 0 ||
                                   aliasParamIndex(id.name) >= 0 ||
                                   isDeclaredLocalName(id.name);
            if (valueName) {
                violates_ = true;
                markArgParams(argParam, kAll);
                return;
            }
            const std::uint32_t declId = resolvedDecl(id);
            std::uint32_t candId = declId;
            if (ctx_.bindingToCandidate != nullptr) {
                const auto bit = ctx_.bindingToCandidate->find(declId);
                if (bit != ctx_.bindingToCandidate->end()) candId = bit->second;
            }
            const auto cit =
                ctx_.candidates != nullptr
                    ? ctx_.candidates->find(candId)
                    : std::unordered_map<std::uint32_t,
                                         FunctionCandidate>::const_iterator{};
            if (ctx_.candidates != nullptr && cit != ctx_.candidates->end()) {
                const FunctionCandidate& callee = cit->second;
                calleeSet_.insert(candId);
                if (callee.isAsync) violates_ = true;
                if (ctx_.pureSet == nullptr ||
                    ctx_.pureSet->count(candId) == 0) {
                    violates_ = true;
                }
                for (std::size_t i = 0; i < argParam.size(); ++i) {
                    const int ap = argParam[i];
                    if (ap < 0) continue;
                    if (!cand_.paramShapeOk || !callee.paramShapeOk ||
                        i >= callee.paramNames.size()) {
                        setParamBit(ap, kAll);
                    } else {
                        edges_.push_back(EffectEdge{candId,
                                                    static_cast<std::uint32_t>(ap),
                                                    static_cast<std::uint32_t>(i)});
                    }
                }
                return;
            }
            if (declId == 0 &&
                (id.name == "isNaN" || id.name == "isFinite")) {
                return;  // whitelisted scalar builtins: deterministic
            }
            violates_ = true;
            markArgParams(argParam, kAll);
            return;
        }
        if (c.callee->kind == NodeKind::MemberExpr) {
            scanMemberCall(c, static_cast<MemberExpr&>(*c.callee), argParam);
            return;
        }
        scanExpr(*c.callee);
        violates_ = true;
        markArgParams(argParam, kAll);
    }

    void scanMemberCall(CallExpr& c, MemberExpr& m,
                        const std::vector<int>& argParam) {
        (void)c;
        const std::uint32_t kAll =
            ParamEffect::kMayEscape | ParamEffect::kMayMutate;
        const bool isMath =
            m.object && m.object->kind == NodeKind::Identifier &&
            static_cast<Identifier&>(*m.object).name == "Math" &&
            !isDeclaredLocalName("Math") && paramIndexVisible("Math") < 0 &&
            aliasParamIndex("Math") < 0 &&
            resolvedDecl(static_cast<Identifier&>(*m.object)) == 0;
        if (!isMath && m.object) scanExpr(*m.object);
        if (isMath) {
            // `Math.random` is not deterministic: the one Math member that
            // must never ride the purity whitelist.
            if (m.property == "random") {
                violates_ = true;
                markArgParams(argParam, kAll);
                return;
            }
            mayTrap_ = true;
            return;
        }
        const Type* recvType = m.object ? typeOf(*m.object) : nullptr;
        const bool stdSurface =
            recvType != nullptr && isStdSurfaceType(*recvType);
        const int recvParam = m.object ? rootParamIndex(m.object.get()) : -1;
        if (recvParam >= 0) {
            setParamBit(recvParam, kAll);
            if (stdSurface) {
                mayAllocate_ = true;
                return;
            }
            violates_ = true;
            markArgParams(argParam, kAll);
            return;
        }
        Identifier* root =
            m.object ? parallel_detail::rootIdentifier(m.object.get()) : nullptr;
        if (root != nullptr && isDeclaredLocalName(root->name) &&
            paramIndexVisible(root->name) < 0 &&
            aliasParamIndex(root->name) < 0) {
            if (stdSurface) {
                mayAllocate_ = true;
                return;
            }
            violates_ = true;
            markArgParams(argParam, kAll);
            return;
        }
        violates_ = true;
        markArgParams(argParam, kAll);
    }

    std::vector<std::unordered_set<std::string>> scopes_;
    std::vector<std::unordered_map<std::string, std::uint32_t>> aliases_;
};

}  // namespace

void Analyzer::computeFunctionEffects(Program& program) {
    UnitWalk walk;
    for (auto& stmtPtr : program.body) {
        if (stmtPtr) walk.stmt(stmtPtr.get());
    }
    if (walk.candidates.empty()) return;

    std::unordered_map<std::uint32_t, FunctionCandidate> byId;
    std::vector<std::uint32_t> order;
    for (auto& cand : walk.candidates) {
        if (cand.nodeId == 0 || byId.count(cand.nodeId) != 0) continue;
        order.push_back(cand.nodeId);
        byId.emplace(cand.nodeId, std::move(cand));
    }
    if (byId.empty()) return;

    // Same-name free functions are overload sets: `resolvedBindings`
    // names the binding, not the chosen overload, so no single summary
    // may claim a call to that name. Exclude the whole name fail-closed.
    std::unordered_map<std::string, int> nameCount;
    for (const auto& entry : byId) {
        if (!entry.second.isArrow) nameCount[entry.second.name] += 1;
    }

    std::unordered_set<std::uint32_t> pureSet;
    for (const std::uint32_t id : order) {
        const FunctionCandidate& cand = byId[id];
        if (cand.isAsync || cand.hasRefParam || cand.duplicateParams) continue;
        if (!cand.isArrow && nameCount[cand.name] > 1) continue;
        pureSet.insert(id);
    }

    EffectContext ctx;
    ctx.out = &out_;
    ctx.candidates = &byId;
    ctx.bindingToCandidate = &walk.bindingToCandidate;
    ctx.gettersByClass = &walk.gettersByClass;
    ctx.pureSet = &pureSet;
    ctx.constantNumber = [this](const Expr& e) { return constantNumber(e); };
    ctx.findClass = [this](const std::string& name) { return findClass(name); };
    ctx.findMember = [this](const ClassInfo& ci, const std::string& name) {
        return findClassMember(ci, name);
    };

    // Greatest fixpoint: start from every locally-eligible candidate and
    // remove any whose body violates purity (given the current pure set
    // for its callees) until the set is closed. This is a coinductive
    // proof: every survivor was checked against only survivors.
    bool changed = true;
    while (changed) {
        changed = false;
        const std::vector<std::uint32_t> snapshot(pureSet.begin(), pureSet.end());
        for (const std::uint32_t id : snapshot) {
            EffectScanner scanner(ctx, byId[id]);
            scanner.run();
            if (scanner.violates_) {
                pureSet.erase(id);
                changed = true;
            }
        }
    }

    std::unordered_map<std::uint32_t, std::vector<EffectEdge>> edgesById;
    for (const std::uint32_t id : order) {
        EffectScanner scanner(ctx, byId[id]);
        scanner.run();
        const FunctionCandidate& cand = byId[id];
        FunctionEffects effects;
        effects.pure = pureSet.count(id) != 0 && !scanner.violates_;
        effects.mayAllocate = scanner.mayAllocate_;
        effects.mayTrap = scanner.mayTrap_;
        effects.mayThrow = scanner.mayThrow_;
        effects.readsMutableState = scanner.readsMutable_;
        effects.isAsync = cand.isAsync;
        effects.hasRefParam = cand.hasRefParam;
        const auto fit = out_.functions.find(id);
        if (fit != out_.functions.end() &&
            fit->second.paramTypes.size() == cand.paramNames.size()) {
            effects.scalarParams = true;
            for (const Type& pt : fit->second.paramTypes) {
                if (!isScalarType(pt)) effects.scalarParams = false;
            }
        }
        if (cand.paramShapeOk) effects.paramEffects = scanner.paramBits_;
        effects.callees.assign(scanner.calleeSet_.begin(), scanner.calleeSet_.end());
        std::sort(effects.callees.begin(), effects.callees.end());
        edgesById[id] = scanner.edges_;
        out_.functionEffects[id] = std::move(effects);
    }

    // Least-fixpoint propagation of the "may" facts along call edges: a
    // caller may allocate/trap/throw/escape/mutate whatever a proven
    // callee may. Bounded by the candidate count.
    for (std::size_t round = 0; round <= order.size() + 1; ++round) {
        bool grew = false;
        for (const std::uint32_t id : order) {
            FunctionEffects& eff = out_.functionEffects[id];
            for (const std::uint32_t calleeId : eff.callees) {
                const auto cit = out_.functionEffects.find(calleeId);
                if (cit == out_.functionEffects.end()) continue;
                const FunctionEffects& calleeEff = cit->second;
                if (!eff.mayAllocate && calleeEff.mayAllocate) {
                    eff.mayAllocate = true;
                    grew = true;
                }
                if (!eff.mayTrap && calleeEff.mayTrap) {
                    eff.mayTrap = true;
                    grew = true;
                }
                if (!eff.mayThrow && calleeEff.mayThrow) {
                    eff.mayThrow = true;
                    grew = true;
                }
            }
            for (const EffectEdge& edge : edgesById[id]) {
                const auto cit = out_.functionEffects.find(edge.callee);
                if (cit == out_.functionEffects.end()) continue;
                const FunctionEffects& calleeEff = cit->second;
                if (edge.calleeParam >= calleeEff.paramEffects.size()) continue;
                if (edge.callerParam >= eff.paramEffects.size()) continue;
                const std::uint32_t bits =
                    calleeEff.paramEffects[edge.calleeParam];
                std::uint32_t& slot = eff.paramEffects[edge.callerParam];
                if ((slot & bits) != bits) {
                    slot |= bits;
                    grew = true;
                }
            }
        }
        if (!grew) break;
    }
}

void Analyzer::computeStaticInitializers(Program& program) {
    std::unordered_map<std::uint32_t, StaticInitializerInfo> folded;
    const std::function<std::optional<StaticInitializerInfo>(Expr&)> fold =
        [&](Expr& e) -> std::optional<StaticInitializerInfo> {
        switch (e.kind) {
            case NodeKind::NumberLiteral: {
                StaticInitializerInfo info;
                info.kind = StaticInitializerInfo::Kind::Number;
                info.numberValue = static_cast<NumberLiteral&>(e).value;
                return info;
            }
            case NodeKind::StringLiteral: {
                StaticInitializerInfo info;
                info.kind = StaticInitializerInfo::Kind::String;
                info.stringValue = static_cast<StringLiteral&>(e).value;
                return info;
            }
            case NodeKind::BoolLiteral: {
                StaticInitializerInfo info;
                info.kind = StaticInitializerInfo::Kind::Boolean;
                info.boolValue = static_cast<BoolLiteral&>(e).value;
                return info;
            }
            case NodeKind::NullLiteral: {
                StaticInitializerInfo info;
                info.kind = StaticInitializerInfo::Kind::Null;
                return info;
            }
            case NodeKind::UndefinedLiteral: {
                StaticInitializerInfo info;
                info.kind = StaticInitializerInfo::Kind::Undefined;
                return info;
            }
            case NodeKind::TemplateLiteral: {
                auto& tl = static_cast<TemplateLiteral&>(e);
                if (!tl.expressions.empty()) return std::nullopt;
                StaticInitializerInfo info;
                info.kind = StaticInitializerInfo::Kind::String;
                for (auto& q : tl.quasis) {
                    if (q) info.stringValue += q->cooked;
                }
                return info;
            }
            case NodeKind::UnaryExpr: {
                auto& u = static_cast<UnaryExpr&>(e);
                if (!u.operand) return std::nullopt;
                if (u.op != UnaryOp::Negate && u.op != UnaryOp::Plus) {
                    return std::nullopt;
                }
                auto inner = fold(*u.operand);
                if (!inner ||
                    inner->kind != StaticInitializerInfo::Kind::Number) {
                    return std::nullopt;
                }
                if (u.op == UnaryOp::Negate) inner->numberValue = -inner->numberValue;
                return inner;
            }
            case NodeKind::AsExpr: {
                auto& a = static_cast<AsExpr&>(e);
                if (!a.isConst || !a.expression) return std::nullopt;
                return fold(*a.expression);
            }
            case NodeKind::Identifier: {
                if (e.nodeId == 0) return std::nullopt;
                const auto rit = out_.resolvedBindings.find(e.nodeId);
                if (rit == out_.resolvedBindings.end()) return std::nullopt;
                const auto fit = folded.find(rit->second);
                if (fit == folded.end()) return std::nullopt;
                const auto sit = out_.symbols.find(rit->second);
                if (sit == out_.symbols.end() || !sit->second.isConst) {
                    return std::nullopt;
                }
                return fit->second;
            }
            default:
                return std::nullopt;
        }
    };

    const auto valueMatches = [](const StaticInitializerInfo& info,
                                 const Type& bound) {
        const Type base =
            bound.kind == TypeKind::Literal ? bound.literalBaseType() : bound;
        switch (info.kind) {
            case StaticInitializerInfo::Kind::Number:
                return base.kind == TypeKind::F64;
            case StaticInitializerInfo::Kind::String:
                return base.kind == TypeKind::String;
            case StaticInitializerInfo::Kind::Boolean:
                return base.kind == TypeKind::Boolean;
            case StaticInitializerInfo::Kind::Null:
                return bound.kind == TypeKind::Null;
            case StaticInitializerInfo::Kind::Undefined:
                return bound.kind == TypeKind::Undefined;
        }
        return false;
    };

    for (auto& stmtPtr : program.body) {
        if (!stmtPtr) continue;
        VariableDeclaration* vd = nullptr;
        if (stmtPtr->kind == NodeKind::VariableDeclaration) {
            vd = static_cast<VariableDeclaration*>(stmtPtr.get());
        } else if (stmtPtr->kind == NodeKind::ExportDeclaration) {
            auto& ed = static_cast<ExportDeclaration&>(*stmtPtr);
            if (ed.declaration &&
                ed.declaration->kind == NodeKind::VariableDeclaration) {
                vd = static_cast<VariableDeclaration*>(ed.declaration.get());
            }
        }
        if (vd == nullptr || vd->kind != VarKind::Const) continue;
        for (auto& d : vd->declarations) {
            if (!d || !d->id || d->id->kind != NodeKind::Identifier || !d->init) {
                continue;
            }
            if (d->nodeId == 0) continue;
            const auto tit = out_.nodeTypes.find(d->nodeId);
            if (tit == out_.nodeTypes.end() || tit->second.isError() ||
                tit->second.isUnknown()) {
                continue;
            }
            auto value = fold(*d->init);
            if (!value || !valueMatches(*value, tit->second)) continue;
            folded[d->nodeId] = *value;
            out_.staticInitializers[d->nodeId] = std::move(*value);
        }
    }
}

void Analyzer::computeDevirtualizedCalls(Program& program) {
    UnitWalk walk;
    for (auto& stmtPtr : program.body) {
        if (stmtPtr) walk.stmt(stmtPtr.get());
    }
    for (CallExpr* call : walk.calls) {
        if (call == nullptr || call->nodeId == 0 || call->optional ||
            !call->callee || call->callee->kind != NodeKind::MemberExpr) {
            continue;
        }
        auto& m = static_cast<MemberExpr&>(*call->callee);
        if (m.optional || !m.object ||
            m.object->kind != NodeKind::NewExpr) {
            continue;
        }
        auto& nw = static_cast<NewExpr&>(*m.object);
        if (!nw.callee || nw.callee->kind != NodeKind::Identifier) continue;
        const std::string cls =
            static_cast<Identifier&>(*nw.callee).name;
        const ClassInfo* ci = findClass(cls);
        if (ci == nullptr || ci->isAbstract) continue;
        const auto tit = out_.nodeTypes.find(nw.nodeId);
        if (tit == out_.nodeTypes.end() || tit->second.kind != TypeKind::Class ||
            tit->second.name != cls) {
            continue;
        }
        const ClassInfo* owner = nullptr;
        const ClassMemberInfo* member =
            findClassMemberChain(*ci, m.property, &owner);
        if (member == nullptr || owner == nullptr || !member->isMethod ||
            member->isAbstract || member->isStatic ||
            !member->overloads.empty() || member->sig.declNodeId == 0) {
            continue;
        }
        DevirtualizedCallInfo info;
        info.className = cls;
        info.methodName = m.property;
        info.methodDeclNodeId = member->sig.declNodeId;
        info.ownerDeclNodeId = owner->declNodeId;
        info.genericReceiver =
            !nw.typeArgs.empty() || !ci->typeParamNames.empty();
        out_.devirtualizedCalls[call->nodeId] = std::move(info);
    }
}

}  // namespace cp3
