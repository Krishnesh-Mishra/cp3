// =============================================================================
// src/std/io/sema.cpp - `std/io` surface typing and documentation.
//
// OWNERSHIP: the std/io family (src/std/io/**). One per-module check unit; the
// namespace dispatch row lives in std_check.cpp.
//
// Surface:
//   waitReadable(fd: f64, options?: WaitOptions): Promise<void>
//   waitWritable(fd: f64, options?: WaitOptions): Promise<void>
//   waitReadWrite(fd: f64, options?: WaitOptions): Promise<void>
//   pollUntilDone(getSocket: () => f64, checkProgress: () => f64):
//       Promise<void>
//   pollUntilDone(options: PollOptions): Promise<void>
//   waitUntil(options: WaitUntilOptions): Promise<void>
//   fromCallback<T>(executor, options?: CallbackOptions<T>): Promise<T>
//   runBlocking<T>(fn: () => T, options?: BlockingOptions<T>): Promise<T>
//   POLL_READING / POLL_WRITING / POLL_DONE / POLL_FAILED: f64
//
// The options objects are nominal `$io:*` shapes registered by the call-site
// hook (`tryInferIoMemberCall`, the env.get/network precedent): an object
// literal is checked field-by-field against the shape (wrong field types are
// CP3401, a missing required field is CP3410), which is what makes the
// status-matcher union (`f64 | f64[] | ((code: f64) => boolean)`) and the
// interval union (`f64 | PollInterval`) reject wrong shapes in `check`.
// The bare member-read table stays permissive (the env.get precedent: hook
// refines direct calls). `fromCallback<T>` infers T from the explicit type
// argument, the executor's `resolve(value)` argument, an annotated
// `options.onDone` parameter, or a contextual `Promise<T>`; `runBlocking<T>`
// infers T from the explicit type argument or the worker function's return
// and restricts it to copyable scalars (bool / number / string / enum).
// `runBlocking` additionally requires a capture-free closure: any read of a
// variable bound in an enclosing function/block scope (scopes_ index >= 3;
// index 1 is builtins and 2 is the module scope, whose bindings are
// namespace-scope globals in the emitted C++) is CP3401.
// =============================================================================
#include "detail/analyzer.h"

#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "detail/std_tables.hpp"

namespace cp3 {
namespace {

Type promiseVoid() { return promiseOf(Type::voidType()); }
Type numberThunk() { return Type::function({}, Type::f64()); }

Type pollUntilDoneType() {
    return Type::function({numberThunk(), numberThunk()}, promiseVoid());
}

/// The permissive bare-read type of an options-taking member (the env.get
/// precedent): direct calls are refined by `tryInferIoMemberCall`.
Type optionsMemberType(std::vector<Type> params, Type ret) {
    params.push_back(ambient());
    return withOptionalTail(Type::function(std::move(params), std::move(ret)));
}

const MemberRow kIoRows[] = {
    {"waitReadable",
     [] { return optionsMemberType({Type::f64()}, promiseVoid()); },
     "waitReadable(fd: f64, options?: $io:WaitOptions): Promise<void>",
     "Waits until the socket descriptor `fd` is readable. Only the awaiting "
     "async function suspends; timers and other waiters keep running. The "
     "promise rejects on poll error, hangup, or an invalid/closed descriptor. "
     "With `options`, `timeout` (ms) arms a deadline, `signal` (an "
     "AbortSignal) cancels the wait, and the `onStart`/`onDone`/`onError`/"
     "`onTimeout`/`onAbort`/`onFinally` callbacks observe the lifecycle."},
    {"waitWritable",
     [] { return optionsMemberType({Type::f64()}, promiseVoid()); },
     "waitWritable(fd: f64, options?: $io:WaitOptions): Promise<void>",
     "Waits until the socket descriptor `fd` is writable. Only the awaiting "
     "async function suspends; timers and other waiters keep running. The "
     "promise rejects on poll error, hangup, or an invalid/closed descriptor. "
     "With `options`, `timeout` (ms) arms a deadline, `signal` (an "
     "AbortSignal) cancels the wait, and the `onStart`/`onDone`/`onError`/"
     "`onTimeout`/`onAbort`/`onFinally` callbacks observe the lifecycle."},
    {"waitReadWrite",
     [] { return optionsMemberType({Type::f64()}, promiseVoid()); },
     "waitReadWrite(fd: f64, options?: $io:WaitOptions): Promise<void>",
     "Waits until the socket descriptor `fd` is readable or writable, "
     "whichever comes first. `options` carries the same timeout, signal and "
     "lifecycle callbacks as `waitReadable`."},
    {"pollUntilDone",
     [] { return pollUntilDoneType(); },
     "pollUntilDone(getSocket: () => f64, checkProgress: () => f64): Promise<void>\n"
     "pollUntilDone(options: $io:PollOptions): Promise<void>",
     "Repeatedly calls `checkProgress` and waits for the socket returned by "
     "`getSocket`. `POLL_DONE` resolves, `POLL_FAILED` rejects, "
     "`POLL_READING`/`POLL_WRITING` wait for readability/writability. "
     "`getSocket` is called again on every iteration because the fd may "
     "change during connect. The object form takes `socket`/`poll` thunks "
     "plus an optional `status` matcher map (each entry a code, a list of "
     "codes, or a `(code) => boolean` predicate), `timeout`, `signal`, and "
     "the lifecycle callbacks (`onStart`, `onPoll`, `onReading`, "
     "`onWriting`, `onDone`, `onError`, `onTimeout`, `onAbort`, `onFinally`)."},
    {"waitUntil",
     [] { return Type::function({ambient()}, promiseVoid()); },
     "waitUntil(options: $io:WaitUntilOptions): Promise<void>",
     "Polls `options.check()` until it returns `true`, waiting "
     "`options.interval` between checks (a fixed number of ms, or a "
     "`{ initial, maximum, multiplier }` back-off object). Supports "
     "`timeout`, `signal` cancellation, and the lifecycle callbacks "
     "(`onStart`, `onPoll`, `onDone`, `onError`, `onTimeout`, `onAbort`, "
     "`onFinally`)."},
    {"fromCallback",
     [] {
         return optionsMemberType({ambient()}, promiseOf(ambient()));
     },
     "fromCallback<T>(executor: (resolve: (value: T) => undefined, "
     "reject: (error: string) => undefined) => undefined, "
     "options?: $io:CallbackOptions<T>): Promise<T>",
     "Bridges a callback-style API to a promise: `executor` receives "
     "`resolve`/`reject` functions (the JS Promise-executor shape). "
     "`options` supports `timeout`, `signal`, and the lifecycle callbacks "
     "(`onStart`, `onDone`, `onError`, `onTimeout`, `onAbort`, `onFinally`). "
     "T is inferred from the explicit type argument, the value passed to "
     "`resolve`, or an annotated `onDone` parameter."},
    {"runBlocking",
     [] {
         return optionsMemberType({ambient()}, promiseOf(ambient()));
     },
     "runBlocking<T>(fn: () => T, options?: $io:BlockingOptions<T>): Promise<T>",
     "Runs `fn` on a worker thread pool and resolves with its return value. "
     "`fn` must be a capture-free closure returning a copyable scalar "
     "(bool, number, string, or enum); capturing an enclosing local is a "
     "compile error. `options.workers` sizes the pool, and `timeout`, "
     "`signal` and the lifecycle callbacks observe the run."},
    {"POLL_READING", [] { return Type::f64(); },
     "POLL_READING: f64",
     "Progress state for `pollUntilDone`: wait until the socket is readable."},
    {"POLL_WRITING", [] { return Type::f64(); },
     "POLL_WRITING: f64",
     "Progress state for `pollUntilDone`: wait until the socket is writable."},
    {"POLL_DONE", [] { return Type::f64(); },
     "POLL_DONE: f64",
     "Progress state for `pollUntilDone`: the operation is complete."},
    {"POLL_FAILED", [] { return Type::f64(); },
     "POLL_FAILED: f64",
     "Progress state for `pollUntilDone`: the operation failed; the promise "
     "rejects."},
};

/// True when `t` (after literal widening) is a copyable scalar `runBlocking`
/// may return across threads: bool, the numeric primitives and native
/// numerics, string, or an enum.
bool isBlockingScalar(const Type& raw) {
    Type t = raw;
    if (t.isLiteral()) t = t.literalBaseType();
    if (t.isBoolean() || t.isString() || t.isNumber() || t.isNative()) {
        return true;
    }
    return t.kind == TypeKind::Enum;
}

/// A concrete, classifiable value type (not a placeholder a later inference
/// could still fill): the inference probes stop at the first type like this.
bool isConcreteValue(const Type& t) {
    return !t.isUnknown() && !t.isError() && !isAmbientType(t) && !t.isVoid() &&
           !t.isUndefined();
}

/// The literal property name of an object-literal entry ("" when computed).
std::string ioObjectKey(const ObjectProperty& p) {
    if (p.computed || !p.key) return std::string();
    if (p.key->kind == NodeKind::Identifier) {
        return static_cast<const Identifier&>(*p.key).name;
    }
    if (p.key->kind == NodeKind::StringLiteral) {
        return static_cast<const StringLiteral&>(*p.key).value;
    }
    return std::string();
}

/// A scoped AST walk of one closure body that serves both call-site probes:
///   * capture detection for `runBlocking` (identifier reads that resolve
///     to an enclosing local through `enclosingLocal`), and
///   * the `fromCallback` resolve-argument probe (`probe` types the first
///     argument of a call to the `resolveName` parameter).
/// The walk is structural (no re-inference); declarations inside the body
/// shadow enclosing names. Class member bodies are not walked (a class
/// declared inside a worker closure is rare, and its methods capture by
/// construction): the documented limitation of the capture check.
struct IoClosureWalk {
    std::function<bool(const std::string&)> enclosingLocal;
    std::vector<std::pair<std::string, SourceSpan>> captures;
    std::unordered_set<std::string> reported;
    std::string resolveName;
    std::function<std::optional<Type>(Expr&)> probe;
    std::optional<Type> found;

    void push() { locals_.emplace_back(); }
    void pop() {
        if (!locals_.empty()) locals_.pop_back();
    }
    bool isLocal(const std::string& name) const {
        for (const auto& scope : locals_) {
            if (scope.count(name) != 0) return true;
        }
        return false;
    }
    void declare(const std::string& name) {
        if (!name.empty() && !locals_.empty()) locals_.back().insert(name);
    }
    void noteUse(const std::string& name, const SourceSpan& span) {
        if (name.empty() || isLocal(name) || reported.count(name) != 0) return;
        if (enclosingLocal && enclosingLocal(name)) {
            reported.insert(name);
            captures.emplace_back(name, span);
        }
    }
    void maybeExpr(Expr* e) {
        if (e) walkExpr(*e);
    }
    void maybeStmt(Stmt* s) {
        if (s) walkStmt(*s);
    }

    /// Declares every name a binding pattern introduces; pattern defaults
    /// and computed keys are walked as uses first.
    void declarePattern(Node* node) {
        if (!node) return;
        switch (node->kind) {
            case NodeKind::Identifier:
                declare(static_cast<Identifier&>(*node).name);
                return;
            case NodeKind::AssignmentPattern: {
                auto& ap = static_cast<AssignmentPattern&>(*node);
                declarePattern(ap.left.get());
                maybeExpr(ap.right.get());
                return;
            }
            case NodeKind::RestElement:
                declarePattern(static_cast<RestElement&>(*node).argument.get());
                return;
            case NodeKind::ArrayPattern: {
                auto& ap = static_cast<ArrayPattern&>(*node);
                for (auto& el : ap.elements) declarePattern(el.get());
                if (ap.rest) declarePattern(ap.rest.get());
                return;
            }
            case NodeKind::ObjectPattern: {
                auto& op = static_cast<ObjectPattern&>(*node);
                for (auto& prop : op.properties) {
                    if (!prop) continue;
                    if (prop->computed) maybeExpr(prop->key.get());
                    declarePattern(prop->value.get());
                }
                if (op.rest) declarePattern(op.rest.get());
                return;
            }
            default:
                return;
        }
    }

    /// Pattern identifiers in an assignment target are uses, not bindings.
    void walkPatternUses(Node* node) {
        if (!node) return;
        switch (node->kind) {
            case NodeKind::Identifier: {
                auto& id = static_cast<Identifier&>(*node);
                noteUse(id.name, id.span);
                return;
            }
            case NodeKind::AssignmentPattern: {
                auto& ap = static_cast<AssignmentPattern&>(*node);
                walkPatternUses(ap.left.get());
                maybeExpr(ap.right.get());
                return;
            }
            case NodeKind::RestElement:
                walkPatternUses(static_cast<RestElement&>(*node).argument.get());
                return;
            case NodeKind::ArrayPattern: {
                auto& ap = static_cast<ArrayPattern&>(*node);
                for (auto& el : ap.elements) walkPatternUses(el.get());
                if (ap.rest) walkPatternUses(ap.rest.get());
                return;
            }
            case NodeKind::ObjectPattern: {
                auto& op = static_cast<ObjectPattern&>(*node);
                for (auto& prop : op.properties) {
                    if (!prop) continue;
                    if (prop->computed) maybeExpr(prop->key.get());
                    walkPatternUses(prop->value.get());
                }
                if (op.rest) walkPatternUses(op.rest.get());
                return;
            }
            default:
                maybeExpr(static_cast<Expr*>(node));
                return;
        }
    }

    void walkArrow(ArrowFunction& arrow) {
        push();
        for (auto& p : arrow.params) {
            if (!p) continue;
            declarePattern(p->name.get());
            maybeExpr(p->defaultValue.get());
        }
        if (arrow.body) {
            if (arrow.expressionBody) {
                maybeExpr(static_cast<Expr*>(arrow.body.get()));
            } else {
                maybeStmt(static_cast<Stmt*>(arrow.body.get()));
            }
        }
        pop();
    }

    void walkExpr(Expr& e) {
        switch (e.kind) {
            case NodeKind::Identifier: {
                auto& id = static_cast<Identifier&>(e);
                noteUse(id.name, id.span);
                return;
            }
            case NodeKind::MemberExpr:
                maybeExpr(static_cast<MemberExpr&>(e).object.get());
                return;
            case NodeKind::CallExpr: {
                auto& c = static_cast<CallExpr&>(e);
                if (!found && !resolveName.empty() && probe && c.callee &&
                    c.callee->kind == NodeKind::Identifier &&
                    static_cast<Identifier&>(*c.callee).name == resolveName &&
                    !c.arguments.empty() && c.arguments.front()) {
                    found = probe(*c.arguments.front());
                }
                maybeExpr(c.callee.get());
                for (auto& a : c.arguments) maybeExpr(a.get());
                return;
            }
            case NodeKind::NewExpr: {
                auto& n = static_cast<NewExpr&>(e);
                maybeExpr(n.callee.get());
                for (auto& a : n.arguments) maybeExpr(a.get());
                return;
            }
            case NodeKind::ArrowFunction:
                walkArrow(static_cast<ArrowFunction&>(e));
                return;
            case NodeKind::BinaryExpr: {
                auto& b = static_cast<BinaryExpr&>(e);
                maybeExpr(b.left.get());
                maybeExpr(b.right.get());
                return;
            }
            case NodeKind::LogicalExpr: {
                auto& b = static_cast<LogicalExpr&>(e);
                maybeExpr(b.left.get());
                maybeExpr(b.right.get());
                return;
            }
            case NodeKind::UnaryExpr:
                maybeExpr(static_cast<UnaryExpr&>(e).operand.get());
                return;
            case NodeKind::UpdateExpr:
                maybeExpr(static_cast<UpdateExpr&>(e).operand.get());
                return;
            case NodeKind::AssignmentExpr: {
                auto& a = static_cast<AssignmentExpr&>(e);
                if (a.target) {
                    if (a.target->kind == NodeKind::ArrayPattern ||
                        a.target->kind == NodeKind::ObjectPattern ||
                        a.target->kind == NodeKind::AssignmentPattern ||
                        a.target->kind == NodeKind::RestElement) {
                        walkPatternUses(a.target.get());
                    } else {
                        walkExpr(*a.target);
                    }
                }
                maybeExpr(a.value.get());
                return;
            }
            case NodeKind::ConditionalExpr: {
                auto& c = static_cast<ConditionalExpr&>(e);
                maybeExpr(c.condition.get());
                maybeExpr(c.whenTrue.get());
                maybeExpr(c.whenFalse.get());
                return;
            }
            case NodeKind::AwaitExpr:
                maybeExpr(static_cast<AwaitExpr&>(e).argument.get());
                return;
            case NodeKind::WeakExpr:
                maybeExpr(static_cast<WeakExpr&>(e).value.get());
                return;
            case NodeKind::NonNullExpr:
                maybeExpr(static_cast<NonNullExpr&>(e).expression.get());
                return;
            case NodeKind::AsExpr:
                maybeExpr(static_cast<AsExpr&>(e).expression.get());
                return;
            case NodeKind::SpreadElement:
                maybeExpr(static_cast<SpreadElement&>(e).argument.get());
                return;
            case NodeKind::IndexExpr: {
                auto& ix = static_cast<IndexExpr&>(e);
                maybeExpr(ix.object.get());
                maybeExpr(ix.index.get());
                return;
            }
            case NodeKind::ArrayLiteral:
                for (auto& el : static_cast<ArrayLiteral&>(e).elements) {
                    maybeExpr(el.get());
                }
                return;
            case NodeKind::ObjectLiteral:
                for (auto& p : static_cast<ObjectLiteral&>(e).properties) {
                    if (!p) continue;
                    if (p->computed) maybeExpr(p->key.get());
                    maybeExpr(p->value.get());
                }
                return;
            case NodeKind::TemplateLiteral:
                for (auto& ex : static_cast<TemplateLiteral&>(e).expressions) {
                    maybeExpr(ex.get());
                }
                return;
            case NodeKind::RangeExpr: {
                auto& r = static_cast<RangeExpr&>(e);
                maybeExpr(r.start.get());
                maybeExpr(r.end.get());
                return;
            }
            case NodeKind::ArrayPattern:
            case NodeKind::ObjectPattern:
            case NodeKind::AssignmentPattern:
            case NodeKind::RestElement:
                walkPatternUses(&e);
                return;
            default:
                return;
        }
    }

    void walkStmt(Stmt& s) {
        switch (s.kind) {
            case NodeKind::BlockStatement: {
                push();
                for (auto& st : static_cast<BlockStatement&>(s).body) {
                    maybeStmt(st.get());
                }
                pop();
                return;
            }
            case NodeKind::expressionstatement:
                maybeExpr(static_cast<expressionstatement&>(s).expression.get());
                return;
            case NodeKind::VariableDeclaration: {
                for (auto& d : static_cast<VariableDeclaration&>(s).declarations) {
                    if (!d) continue;
                    maybeExpr(d->init.get());
                    declarePattern(d->id.get());
                }
                return;
            }
            case NodeKind::FunctionDeclaration: {
                auto& fn = static_cast<FunctionDeclaration&>(s);
                declare(fn.name);
                push();
                for (auto& p : fn.params) {
                    if (!p) continue;
                    declarePattern(p->name.get());
                    maybeExpr(p->defaultValue.get());
                }
                maybeStmt(fn.body.get());
                pop();
                return;
            }
            case NodeKind::ClassDeclaration: {
                auto& cd = static_cast<ClassDeclaration&>(s);
                declare(cd.name);
                maybeExpr(cd.extendsExpr.get());
                return;
            }
            case NodeKind::EnumDeclaration: {
                auto& en = static_cast<EnumDeclaration&>(s);
                declare(en.name);
                for (auto& member : en.members) {
                    if (member) maybeExpr(member->initializer.get());
                }
                return;
            }
            case NodeKind::ReturnStatement:
                maybeExpr(static_cast<ReturnStatement&>(s).argument.get());
                return;
            case NodeKind::ThrowStatement:
                maybeExpr(static_cast<ThrowStatement&>(s).argument.get());
                return;
            case NodeKind::IfStatement: {
                auto& is = static_cast<IfStatement&>(s);
                maybeExpr(is.condition.get());
                maybeStmt(is.thenBranch.get());
                maybeStmt(is.elseBranch.get());
                return;
            }
            case NodeKind::WhileStatement: {
                auto& w = static_cast<WhileStatement&>(s);
                maybeExpr(w.condition.get());
                maybeStmt(w.body.get());
                return;
            }
            case NodeKind::DoWhileStatement: {
                auto& d = static_cast<DoWhileStatement&>(s);
                maybeStmt(d.body.get());
                maybeExpr(d.condition.get());
                return;
            }
            case NodeKind::ForStatement: {
                auto& f = static_cast<ForStatement&>(s);
                push();
                if (f.init) walkNode(f.init.get());
                maybeExpr(f.condition.get());
                maybeExpr(f.update.get());
                maybeStmt(f.body.get());
                pop();
                return;
            }
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement: {
                Node* left = s.kind == NodeKind::ForOfStatement
                                 ? static_cast<ForOfStatement&>(s).left.get()
                                 : static_cast<ForInStatement&>(s).left.get();
                Expr* right = s.kind == NodeKind::ForOfStatement
                                  ? static_cast<ForOfStatement&>(s).right.get()
                                  : static_cast<ForInStatement&>(s).right.get();
                Stmt* body = s.kind == NodeKind::ForOfStatement
                                 ? static_cast<ForOfStatement&>(s).body.get()
                                 : static_cast<ForInStatement&>(s).body.get();
                push();
                maybeExpr(right);
                if (left) {
                    if (left->kind == NodeKind::VariableDeclaration) {
                        walkStmt(static_cast<Stmt&>(*left));
                    } else if (left->kind == NodeKind::Identifier ||
                               left->kind == NodeKind::MemberExpr ||
                               left->kind == NodeKind::IndexExpr) {
                        walkExpr(static_cast<Expr&>(*left));
                    } else {
                        declarePattern(left);
                    }
                }
                maybeStmt(body);
                pop();
                return;
            }
            case NodeKind::SwitchStatement: {
                auto& sw = static_cast<SwitchStatement&>(s);
                maybeExpr(sw.discriminant.get());
                for (auto& c : sw.cases) {
                    if (!c) continue;
                    push();
                    maybeExpr(c->test.get());
                    for (auto& st : c->statements) maybeStmt(st.get());
                    pop();
                }
                return;
            }
            case NodeKind::TryStatement: {
                auto& ts = static_cast<TryStatement&>(s);
                maybeStmt(ts.tryBlock.get());
                if (ts.handler) {
                    push();
                    declarePattern(ts.handler->param.get());
                    maybeStmt(ts.handler->body.get());
                    pop();
                }
                maybeStmt(ts.finallyBlock.get());
                return;
            }
            case NodeKind::LabeledStatement:
                maybeStmt(static_cast<LabeledStatement&>(s).body.get());
                return;
            case NodeKind::ExportDeclaration: {
                auto& ex = static_cast<ExportDeclaration&>(s);
                maybeExpr(ex.defaultExpr.get());
                maybeStmt(ex.declaration.get());
                return;
            }
            default:
                return;
        }
    }

    void walkNode(Node* node) {
        if (!node) return;
        if (node->kind == NodeKind::VariableDeclaration ||
            node->kind == NodeKind::expressionstatement) {
            walkStmt(static_cast<Stmt&>(*node));
        } else {
            walkExpr(static_cast<Expr&>(*node));
        }
    }

  private:
    std::vector<std::unordered_set<std::string>> locals_;
};

}  // namespace

std::optional<Type> Analyzer::ioMember(const std::string& prop) {
    return lookupMember(kIoRows, prop);
}

std::vector<std::string> ioMemberNames() { return memberNames(kIoRows); }

StdMemberDoc ioMemberDoc(const std::string& prop) {
    return memberDoc(kIoRows, prop);
}

// The call-site hook (the tryInferEnvCall / tryInferNetworkMemberCall
// precedent): direct `io.*(...)` calls are refined here — options shapes
// are registered only now (the member table's factories cannot reach the
// shape table), generics are inferred per call site, and `runBlocking`'s
// capture freedom and scalar result are checked. Bare member reads keep
// the permissive table types above.
bool Analyzer::tryInferIoMemberCall(CallExpr& call, MemberExpr& m, Type& out) {
    if (!m.object || m.object->kind != NodeKind::Identifier ||
        static_cast<const Identifier&>(*m.object).name != "io") {
        return false;
    }
    const std::string& prop = m.property;
    const bool isWait = prop == "waitReadable" || prop == "waitWritable" ||
                        prop == "waitReadWrite";
    if (!isWait && prop != "pollUntilDone" && prop != "waitUntil" &&
        prop != "fromCallback" && prop != "runBlocking") {
        return false;
    }

    // --- the `$io:*` options shapes -----------------------------------------
    Type abortSignal(TypeKind::Object, "$network:AbortSignal");
    auto cb0 = [] { return Type::function({}, Type::undefined()); };
    auto cbOf = [](Type param) {
        return Type::function({std::move(param)}, Type::undefined());
    };
    auto makeShape = [this](const char* marker, std::vector<Field> fields) {
        Type t = makeObjectType(std::move(fields), false, false, {});
        const auto it = shapes_.find(t.name);
        if (it != shapes_.end()) shapes_[marker] = it->second;
        t.name = marker;
        return t;
    };
    auto waitOptionsType = [&]() {
        return makeShape("$io:WaitOptions",
                         {Field{"timeout", Type::f64(), true},
                          Field{"signal", abortSignal, true},
                          Field{"onStart", cb0(), true},
                          Field{"onDone", cb0(), true},
                          Field{"onError", cbOf(Type::string()), true},
                          Field{"onTimeout", cb0(), true},
                          Field{"onAbort", cb0(), true},
                          Field{"onFinally", cb0(), true}});
    };
    auto pollStatusType = [&]() {
        const Type matcher = Type::unionOf(
            {Type::f64(), Type::array(Type::f64()),
             Type::function({Type::f64()}, Type::boolean())});
        return makeShape("$io:PollStatus",
                         {Field{"reading", matcher, true},
                          Field{"writing", matcher, true},
                          Field{"readWrite", matcher, true},
                          Field{"done", matcher, true},
                          Field{"failed", matcher, true}});
    };
    auto pollOptionsType = [&]() {
        return makeShape("$io:PollOptions",
                         {Field{"socket", numberThunk(), false},
                          Field{"poll", numberThunk(), false},
                          Field{"status", pollStatusType(), true},
                          Field{"timeout", Type::f64(), true},
                          Field{"signal", abortSignal, true},
                          Field{"onStart", cb0(), true},
                          Field{"onPoll", cbOf(Type::f64()), true},
                          Field{"onReading", cb0(), true},
                          Field{"onWriting", cb0(), true},
                          Field{"onDone", cbOf(Type::f64()), true},
                          Field{"onError", cbOf(Type::string()), true},
                          Field{"onTimeout", cb0(), true},
                          Field{"onAbort", cb0(), true},
                          Field{"onFinally", cb0(), true}});
    };
    auto pollIntervalType = [&]() {
        return makeShape("$io:PollInterval",
                         {Field{"initial", Type::f64(), true},
                          Field{"maximum", Type::f64(), true},
                          Field{"multiplier", Type::f64(), true}});
    };
    auto waitUntilOptionsType = [&]() {
        const Type interval =
            Type::unionOf({Type::f64(), pollIntervalType()});
        return makeShape("$io:WaitUntilOptions",
                         {Field{"check",
                                Type::function({}, Type::boolean()), false},
                          Field{"interval", interval, true},
                          Field{"timeout", Type::f64(), true},
                          Field{"signal", abortSignal, true},
                          Field{"onStart", cb0(), true},
                          Field{"onPoll", cbOf(Type::boolean()), true},
                          Field{"onDone", cb0(), true},
                          Field{"onError", cbOf(Type::string()), true},
                          Field{"onTimeout", cb0(), true},
                          Field{"onAbort", cb0(), true},
                          Field{"onFinally", cb0(), true}});
    };
    auto callbackOptionsType = [&](const Type& value) {
        return makeShape("$io:CallbackOptions",
                         {Field{"timeout", Type::f64(), true},
                          Field{"signal", abortSignal, true},
                          Field{"onStart", cb0(), true},
                          Field{"onDone", cbOf(value), true},
                          Field{"onError", cbOf(Type::string()), true},
                          Field{"onTimeout", cb0(), true},
                          Field{"onAbort", cb0(), true},
                          Field{"onFinally", cb0(), true}});
    };
    auto blockingOptionsType = [&](const Type& value) {
        const Type workers =
            Type::unionOf({Type::f64(), Type::native("i32")});
        return makeShape("$io:BlockingOptions",
                         {Field{"workers", workers, true},
                          Field{"timeout", Type::f64(), true},
                          Field{"signal", abortSignal, true},
                          Field{"onStart", cb0(), true},
                          Field{"onDone", cbOf(value), true},
                          Field{"onError", cbOf(Type::string()), true},
                          Field{"onTimeout", cb0(), true},
                          Field{"onAbort", cb0(), true},
                          Field{"onFinally", cb0(), true}});
    };

    auto runSig = [&](std::vector<Type> params, std::vector<bool> optional,
                      const Type& ret) {
        FuncSig sig;
        sig.annotatedReturn = true;
        sig.name = "io." + prop;
        sig.params = std::move(params);
        sig.optional = std::move(optional);
        sig.ret = ret;
        checkArgs(sig, call);
    };
    auto arityError = [&](const std::string& message) {
        report(diagcode::kArityMismatch, call.span, message);
        inferArgs(call);
    };
    // Infers one argument with a contextual type recorded (checkArgs'
    // arrow-context mechanics) and returns its type.
    auto inferWithContext = [&](Expr& arg, const Type& contextual) {
        const bool contextualArrow = arg.kind == NodeKind::ArrowFunction &&
                                     contextual.kind == TypeKind::Function &&
                                     arg.nodeId != 0;
        if (contextualArrow) contextualArrowTypes_[arg.nodeId] = contextual;
        Type at = inferExpr(arg);
        if (contextualArrow) contextualArrowTypes_.erase(arg.nodeId);
        return at;
    };
    // Checks an optional options argument against its shape; an explicit
    // `undefined` means "no options" (the fetch precedent).
    auto checkOptionsArg = [&](Expr& arg, const Type& shape) {
        if (arg.kind == NodeKind::UndefinedLiteral ||
            arg.kind == NodeKind::NullLiteral) {
            return;
        }
        const Type at = inferExpr(arg);
        checkAssign(at, shape, arg.span, false);
    };

    if (isWait) {
        runSig({Type::f64(), waitOptionsType()}, {false, true}, promiseVoid());
        out = withType(call, promiseVoid());
        return true;
    }
    if (prop == "pollUntilDone") {
        if (call.arguments.size() == 2) {
            runSig({numberThunk(), numberThunk()}, {false, false},
                   promiseVoid());
        } else if (call.arguments.size() == 1) {
            runSig({pollOptionsType()}, {false}, promiseVoid());
        } else {
            arityError("arity mismatch: io.pollUntilDone takes "
                       "(getSocket, checkProgress) or (options), got " +
                       std::to_string(call.arguments.size()) + " arguments");
        }
        out = withType(call, promiseVoid());
        return true;
    }
    if (prop == "waitUntil") {
        runSig({waitUntilOptionsType()}, {false}, promiseVoid());
        out = withType(call, promiseVoid());
        return true;
    }

    // --- the generic pair -----------------------------------------------------
    // A concrete-type probe over already-inferred expressions (literal
    // widening, placeholders rejected), shared by both inference paths.
    auto probeType = [this](Expr& e) -> std::optional<Type> {
        Type t = typeOfExpr(e);
        if (t.isLiteral()) t = t.literalBaseType();
        if (!isConcreteValue(t)) return std::nullopt;
        return t;
    };
    // The contextual `Promise<T>` scan (the Promise.resolve precedent):
    // a recorded contextual call type, else a unique unpublished
    // Promise-typed binding in the innermost scope.
    auto contextualValue = [&]() -> std::optional<Type> {
        if (call.nodeId != 0) {
            const auto ctx = contextualArrowTypes_.find(call.nodeId);
            if (ctx != contextualArrowTypes_.end() &&
                isPromiseType(ctx->second) &&
                ctx->second.parts.size() == 1) {
                Type cand = promiseValue(ctx->second);
                if (cand.isLiteral()) cand = cand.literalBaseType();
                if (isConcreteValue(cand)) return cand;
            }
        }
        if (!scopes_.empty()) {
            int candidates = 0;
            Type found;
            for (const auto& entry : scopes_.back()) {
                const Binding& b = entry.second;
                if (b.publish || b.declNodeId != 0 || b.isFunction) continue;
                if (!isPromiseType(b.type) || b.type.parts.size() != 1) {
                    continue;
                }
                const Type cand = b.type.parts.front();
                if (!isConcreteValue(cand) && !cand.isLiteral()) continue;
                if (cand.kind == TypeKind::TypeParam) continue;
                found = cand;
                ++candidates;
            }
            if (candidates == 1) {
                if (found.isLiteral()) found = found.literalBaseType();
                return found;
            }
        }
        return std::nullopt;
    };

    if (prop == "fromCallback") {
        if (call.arguments.size() < 1 || call.arguments.size() > 2 ||
            !call.arguments.front()) {
            arityError("arity mismatch: io.fromCallback(executor, "
                       "options?) takes one or two arguments");
            out = withType(call, promiseOf(ambient()));
            return true;
        }
        Expr* executor = call.arguments.front().get();
        const Type executorFn = Type::function(
            {Type::function({ambient()}, Type::undefined()),
             Type::function({Type::string()}, Type::undefined())},
            Type::undefined());
        const Type executorType = inferWithContext(*executor, executorFn);
        checkAssign(executorType, executorFn, executor->span, false);

        std::optional<Type> value;
        if (!call.typeArgs.empty() && call.typeArgs.front()) {
            value = resolveType(*call.typeArgs.front());
        }
        if (!value && executor->kind == NodeKind::ArrowFunction) {
            auto& arrow = static_cast<ArrowFunction&>(*executor);
            std::string resolveName;
            if (!arrow.params.empty() && arrow.params.front() &&
                arrow.params.front()->name &&
                arrow.params.front()->name->kind == NodeKind::Identifier) {
                resolveName = static_cast<Identifier&>(
                                  *arrow.params.front()->name)
                                  .name;
            }
            if (!resolveName.empty()) {
                IoClosureWalk walk;
                walk.resolveName = resolveName;
                walk.probe = probeType;
                walk.walkArrow(arrow);
                value = walk.found;
            }
        }
        if (!value && call.arguments.size() == 2 && call.arguments[1] &&
            call.arguments[1]->kind == NodeKind::ObjectLiteral) {
            const auto& literal =
                static_cast<const ObjectLiteral&>(*call.arguments[1]);
            for (const auto& p : literal.properties) {
                if (!p || !p->value || ioObjectKey(*p) != "onDone") continue;
                if (p->value->kind != NodeKind::ArrowFunction) break;
                const auto& doneArrow =
                    static_cast<const ArrowFunction&>(*p->value);
                if (!doneArrow.params.empty() && doneArrow.params.front() &&
                    doneArrow.params.front()->type) {
                    value = resolveType(*doneArrow.params.front()->type);
                }
                break;
            }
        }
        if (!value) value = contextualValue();
        if (!value) {
            report(diagcode::kTypeMismatch, call.span,
                   "type mismatch: io.fromCallback cannot infer its value "
                   "type T; use io.fromCallback<T>(...), pass a value to "
                   "`resolve(...)` in the executor, annotate the parameter "
                   "of `options.onDone`, or annotate the binding "
                   "`Promise<T>`");
            value = ambient();
        } else if (value->isLiteral()) {
            value = value->literalBaseType();
        }
        // The runtime templates support a void value (the executor's
        // `resolve()` carries nothing); `undefined` normalizes to it.
        if (value->isUndefined()) value = Type::voidType();
        // Re-record the executor params with the inferred value type.
        // inferWithContext above recorded them with the ambient
        // Promise-executor shapes ((value: ambient) => undefined), whose
        // C++ spellings cannot bind to the runtime executor signature;
        // codegen declares the lambda params from these recorded types.
        if (executor->kind == NodeKind::ArrowFunction) {
            const auto& arrow = static_cast<const ArrowFunction&>(*executor);
            const auto fit = out_.functions.find(arrow.nodeId);
            if (fit != out_.functions.end()) {
                std::vector<Type> pts;
                pts.push_back(value->isVoid()
                                  ? Type::function({}, Type::undefined())
                                  : Type::function({*value},
                                                   Type::undefined()));
                pts.push_back(
                    Type::function({Type::string()}, Type::undefined()));
                pts.resize(arrow.params.size(), Type::unknown());
                fit->second.paramTypes = pts;
            }
        }
        if (call.arguments.size() == 2 && call.arguments[1]) {
            checkOptionsArg(*call.arguments[1], callbackOptionsType(*value));
        }
        out = withType(call, promiseOf(*value));
        return true;
    }

    // runBlocking
    if (call.arguments.size() < 1 || call.arguments.size() > 2 ||
        !call.arguments.front()) {
        arityError("arity mismatch: io.runBlocking(fn, options?) takes one "
                   "or two arguments");
        out = withType(call, promiseOf(ambient()));
        return true;
    }
    Expr* fn = call.arguments.front().get();
    const Type fnType = Type::function({}, ambient());
    const Type fnInferred = inferWithContext(*fn, fnType);
    checkAssign(fnInferred, fnType, fn->span, false);

    std::optional<Type> value;
    if (!call.typeArgs.empty() && call.typeArgs.front()) {
        value = resolveType(*call.typeArgs.front());
    }
    if (!value) {
        Type ret = fnInferred;
        if (ret.kind == TypeKind::Function && !ret.parts.empty()) {
            ret = ret.parts.back();
        }
        if (ret.isLiteral()) ret = ret.literalBaseType();
        if (isConcreteValue(ret)) value = ret;
    }
    if (!value) value = contextualValue();
    if (!value) {
        report(diagcode::kTypeMismatch, call.span,
               "type mismatch: io.runBlocking cannot infer its result "
               "type T; use io.runBlocking<T>(...), return a value from "
               "the worker function, or annotate the binding `Promise<T>`");
        value = ambient();
    } else if (value->isLiteral()) {
        value = value->literalBaseType();
    }
    // An async worker is rejected below; don't cascade its Promise<T>
    // return into misleading scalar/assignment errors here.
    const bool fnIsAsync =
        fn->kind == NodeKind::ArrowFunction &&
        static_cast<const ArrowFunction&>(*fn).isAsync;
    if (fnIsAsync) {
        value = ambient();
    } else if (isConcreteValue(*value) && !isBlockingScalar(*value)) {
        report(diagcode::kTypeMismatch, call.span,
               "type mismatch: io.runBlocking's result type T must be a "
               "copyable scalar (bool, number, string, or enum), got '" +
                   pretty(*value) + "'");
    }

    if (fn->kind == NodeKind::ArrowFunction) {
        auto& arrow = static_cast<ArrowFunction&>(*fn);
        if (arrow.isAsync) {
            report(diagcode::kTypeMismatch, fn->span,
                   "type mismatch: io.runBlocking's worker function must "
                   "not be `async` (a worker thread has no event loop to "
                   "drive its awaits)");
        }
        if (!arrow.params.empty()) {
            report(diagcode::kTypeMismatch, fn->span,
                   "type mismatch: io.runBlocking's worker function takes "
                   "no parameters");
        }
        // Capture freedom: a read of a name bound in an enclosing
        // function/block scope (scopes_ index >= 2; 0 is the builtins
        // scope, 1 the module scope whose bindings are namespace-scope
        // globals in the emitted C++) would dangle or race on the
        // worker thread.
        IoClosureWalk walk;
        walk.enclosingLocal = [this](const std::string& name) {
            for (std::size_t i = scopes_.size(); i-- > 0;) {
                if (scopes_[i].find(name) != scopes_[i].end()) return i >= 2;
            }
            return false;
        };
        walk.walkArrow(arrow);
        if (!walk.captures.empty()) {
            const auto& first = walk.captures.front();
            report(diagcode::kTypeMismatch, first.second,
                   "type mismatch: io.runBlocking's worker function must "
                   "be capture-free, but it captures '" +
                       first.first +
                       "' from the enclosing scope; move the function to "
                       "module scope or pass the value in as an argument "
                       "of a capture-free closure");
        }
    }
    if (call.arguments.size() == 2 && call.arguments[1]) {
        checkOptionsArg(*call.arguments[1], blockingOptionsType(*value));
    }
    out = withType(call, promiseOf(*value));
    return true;
}

}  // namespace cp3
