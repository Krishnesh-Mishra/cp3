// =============================================================================
// src/std/io/codegen.cpp - `std/io` lowering.
//
// OWNERSHIP: the std/io family (src/std/io/**). The namespace dispatch arms
// live in emit/std/common.cpp:
//
//   io.waitReadable(fd)            -> ::cp3::runtime::io::waitReadable(fd)
//   io.waitReadable(fd, options)   -> ::cp3::runtime::io::waitReadable(fd, WaitOptions{...})
//   io.waitWritable / waitReadWrite likewise
//   io.pollUntilDone(a, b)         -> ::cp3::runtime::io::pollUntilDone(a, b)   (legacy, exact)
//   io.pollUntilDone(options)      -> ::cp3::runtime::io::pollUntilDone(PollOptions{...})
//   io.waitUntil(options)          -> ::cp3::runtime::io::waitUntil(WaitUntilOptions{...})
//   io.fromCallback(exec, opts?)   -> ::cp3::runtime::io::fromCallback<T>(exec, CallbackOptions<T>{...})
//   io.runBlocking(fn, opts?)      -> ::cp3::runtime::io::runBlocking<T>(fn, BlockingOptions<T>{...})
//   io.POLL_READING/...            -> ::cp3::runtime::io::POLL_...
//
// Options objects lower field-by-field into the runtime structs (the
// FetchInit precedent in src/std/network/codegen.cpp): both object literals
// and options held in a binding (read off the generated value shape) are
// supported. An `options.signal` becomes a runtime CancelToken wired to the
// AbortSignal (aborted check first, then the abort listener, then the
// signal's own timeout deadline) and sets needsNetwork_ so the TU includes
// cp3/std/network.hpp. The runtime header is included by
// module_writer/program assembly when needsIo_ is set.
// =============================================================================
#include "detail/generator/generator.h"

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "detail/class/structural_walk.h"
#include "detail/generator/mangle.h"
#include "detail/int/builtin_tables.h"

namespace cp3 {

using namespace detail;

namespace {
constexpr const char* kRuntimeNs = "::cp3::runtime::io::";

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

bool isNumericMatcherType(const Type& raw) {
    Type t = raw.isLiteral() ? raw.literalBaseType() : raw;
    return t.kind == TypeKind::F64 || t.isNative() ||
           t.kind == TypeKind::Enum;
}

}  // namespace

std::string Generator::emitIoCall(const CallExpr& c, const MemberExpr& m) {
    if (!isNamespaceObject(m.object.get(), "io")) return std::string();
    const std::string& prop = m.property;

    // One normalized options entry: a literal value expression, or a field
    // read off a binding-held options object (`recv->field`), with the
    // entry's sema type when known.
    struct OptEntry {
        std::string key;
        const Expr* expr = nullptr;
        std::string text;
        Type type;
        bool hasType = false;
    };
    struct OptEntries {
        std::vector<OptEntry> entries;
        std::string prologue;
    };

    auto put = [](std::string& assign, const std::string& stmt) {
        assign += stmt + "; ";
    };
    auto valueText = [this](const OptEntry& e) -> std::string {
        return e.expr ? expr(*e.expr) : e.text;
    };
    auto callbackText = [this, &valueText](const OptEntry& e,
                               const std::vector<std::string>& context) {
        if (e.expr && e.expr->kind == NodeKind::ArrowFunction) {
            return emitArrow(static_cast<const ArrowFunction&>(*e.expr),
                             context);
        }
        return valueText(e);
    };

    // Entries of an options expression: an object literal by property, or a
    // binding-held object by its generated shape fields (the
    // fetchInitFromFields precedent). The binding form is evaluated once
    // into `cp3_opts` (prologue) so field reads never re-run the source
    // expression.
    std::function<OptEntries(const Expr&)> entriesOf =
        [&](const Expr& e) -> OptEntries {
        OptEntries out;
        if (e.kind == NodeKind::UndefinedLiteral ||
            e.kind == NodeKind::NullLiteral) {
            return out;
        }
        if (e.kind == NodeKind::ObjectLiteral) {
            for (const auto& p : static_cast<const ObjectLiteral&>(e).properties) {
                if (!p || !p->value) continue;
                OptEntry entry;
                entry.key = ioObjectKey(*p);
                if (entry.key.empty()) continue;
                entry.expr = p->value.get();
                entry.type = effectiveType(*p->value);
                entry.hasType = true;
                out.entries.push_back(std::move(entry));
            }
            return out;
        }
        const Type shape = effectiveType(e);
        std::string structName;
        std::vector<ObjectField> fields;
        if (shape.kind == TypeKind::Object &&
            objectShapeOf(shape, structName, fields)) {
            out.prologue = "auto cp3_opts = (" + expr(e) + ")";
            for (const ObjectField& f : fields) {
                OptEntry entry;
                entry.key = f.name;
                entry.text = "cp3_opts->" + mapIdent(f.name);
                entry.type = f.type;
                entry.hasType = true;
                out.entries.push_back(std::move(entry));
            }
            return out;
        }
        reportTypeError(e,
                        "type mismatch: the io options must be an object "
                        "literal (an options object)");
        return out;
    };
    // Entries nested under one field (status / interval): the field's own
    // literal, or reads off the field value when it is held in a binding.
    auto entriesOfField = [&](const OptEntry& parent) -> OptEntries {
        if (parent.expr) return entriesOf(*parent.expr);
        OptEntries out;
        std::string structName;
        std::vector<ObjectField> fields;
        if (parent.hasType && parent.type.kind == TypeKind::Object &&
            objectShapeOf(parent.type, structName, fields)) {
            const std::string recv = "(" + parent.text + ")";
            for (const ObjectField& f : fields) {
                OptEntry entry;
                entry.key = f.name;
                entry.text = recv + "->" + mapIdent(f.name);
                entry.type = f.type;
                entry.hasType = true;
                out.entries.push_back(std::move(entry));
            }
        }
        return out;
    };

    // `options.signal` -> the runtime token: `aborted()` first (this also
    // flips a lazy AbortSignal.timeout deadline), then the abort listener,
    // then the signal's own deadline. `options.timeout` is NOT armed here;
    // the runtime arms its own timer from `timeoutMs`.
    auto signalAssign = [&](const OptEntry& e, std::string& assign) {
        needsNetwork_ = true;
        put(assign, "auto cp3_signal = (" + valueText(e) + ")");
        put(assign,
            "if (cp3_signal.aborted()) cp3_token->requestAbort(cp3_signal.reason())");
        put(assign,
            "else cp3_signal.addEventListener(\"abort\", [cp3_token, "
            "cp3_signal]() { cp3_token->requestAbort(cp3_signal.reason()); })");
        put(assign,
            "if (cp3_signal.hasTimeout()) "
            "cp3_token->armDeadline(cp3_signal.timeoutRemainingMs())");
        put(assign, "o.cancel = cp3_token");
    };

    // One status matcher entry: number -> value vector, array -> all
    // elements, predicate -> the predicates vector.
    auto statusMatcher = [&](const OptEntry& e, const std::string& valueField,
                             const std::string& predField,
                             std::string& assign, const Expr& where) {
        if (e.expr && e.expr->kind == NodeKind::ArrowFunction) {
            // A provided key replaces that state's default matcher.
            put(assign, valueField + ".clear()");
            put(assign, predField + ".clear()");
            put(assign, predField + ".push_back(" +
                            callbackText(e, {"double"}) + ")");
            return;
        }
        Type t = e.hasType ? e.type
                           : (e.expr ? effectiveType(*e.expr) : Type::unknown());
        Type base = t.isLiteral() ? t.literalBaseType() : t;
        if (e.expr && (e.expr->kind == NodeKind::UndefinedLiteral ||
                       e.expr->kind == NodeKind::NullLiteral)) {
            return;
        }
        if (isNumericMatcherType(t)) {
            put(assign, valueField + ".clear()");
            put(assign, predField + ".clear()");
            put(assign, valueField + ".push_back(" + valueText(e) + ")");
        } else if (base.kind == TypeKind::Array) {
            put(assign, valueField + ".clear()");
            put(assign, predField + ".clear()");
            put(assign, "auto cp3_status_arr = (" + valueText(e) + ")");
            // CP3 arrays are shared handles over the element vector.
            put(assign, "for (const auto& cp3_v : *cp3_status_arr) " +
                            valueField + ".push_back(cp3_v)");
        } else if (base.kind == TypeKind::Function) {
            put(assign, valueField + ".clear()");
            put(assign, predField + ".clear()");
            put(assign, predField + ".push_back(" + valueText(e) + ")");
        } else {
            reportTypeError(where,
                            "type mismatch: a poll status entry must be a "
                            "number, a number array, or a (code) => boolean "
                            "predicate");
        }
    };
    auto statusAssign = [&](const OptEntry& e, std::string& assign) {
        OptEntries subs = entriesOfField(e);
        if (!subs.prologue.empty()) put(assign, subs.prologue);
        for (const OptEntry& sub : subs.entries) {
            std::string valueField;
            std::string predField;
            if (sub.key == "reading") {
                valueField = "o.status.reading";
                predField = "o.status.readingPredicates";
            } else if (sub.key == "writing") {
                valueField = "o.status.writing";
                predField = "o.status.writingPredicates";
            } else if (sub.key == "readWrite") {
                valueField = "o.status.readWrite";
                predField = "o.status.readWritePredicates";
            } else if (sub.key == "done") {
                valueField = "o.status.done";
                predField = "o.status.donePredicates";
            } else if (sub.key == "failed") {
                valueField = "o.status.failed";
                predField = "o.status.failedPredicates";
            } else {
                continue;
            }
            statusMatcher(sub, valueField, predField, assign,
                          e.expr ? *e.expr : c);
        }
    };

    // `interval`: a number fixes initial=max with multiplier 1; an object
    // fills the fields with the pinned defaults (initial 5, maximum =
    // initial, multiplier 1).
    auto intervalAssign = [&](const OptEntry& e, std::string& assign) {
        auto fromEntries = [&](const std::vector<OptEntry>& subs) {
            std::string initial;
            std::string maximum;
            std::string multiplier;
            for (const OptEntry& sub : subs) {
                if (sub.key == "initial") initial = valueText(sub);
                if (sub.key == "maximum") maximum = valueText(sub);
                if (sub.key == "multiplier") multiplier = valueText(sub);
            }
            put(assign, "o.initialIntervalMs = " +
                            (initial.empty() ? std::string("5.0") : initial));
            put(assign, "o.maxIntervalMs = " +
                            (maximum.empty() ? std::string("o.initialIntervalMs")
                                             : maximum));
            put(assign, "o.multiplier = " +
                            (multiplier.empty() ? std::string("1.0")
                                                : multiplier));
        };
        if (e.expr && e.expr->kind == NodeKind::ObjectLiteral) {
            OptEntries subs = entriesOf(*e.expr);
            fromEntries(subs.entries);
            return;
        }
        Type t = e.hasType ? e.type
                           : (e.expr ? effectiveType(*e.expr) : Type::unknown());
        if (isNumericMatcherType(t)) {
            const std::string text = valueText(e);
            put(assign, "o.initialIntervalMs = " + text);
            put(assign, "o.maxIntervalMs = o.initialIntervalMs");
            put(assign, "o.multiplier = 1.0");
            return;
        }
        OptEntries subs = entriesOfField(e);
        if (!subs.prologue.empty()) put(assign, subs.prologue);
        if (subs.entries.empty() && !e.hasType) {
            reportTypeError(e.expr ? *e.expr : c,
                            "type mismatch: io waitUntil 'interval' must "
                            "be a number or an object literal");
            return;
        }
        fromEntries(subs.entries);
    };

    // The shared lifecycle/timeout/signal fields. `doneContext` is the
    // onDone parameter spelling ("" for a no-parameter onDone).
    auto handleCommon = [&](const OptEntry& e, std::string& assign,
                            const std::string& doneContext) {
        if (e.key == "timeout") {
            put(assign, "o.timeoutMs = " + valueText(e));
        } else if (e.key == "signal") {
            signalAssign(e, assign);
        } else if (e.key == "onStart" || e.key == "onDone" ||
                   e.key == "onTimeout" || e.key == "onAbort" ||
                   e.key == "onFinally") {
            const std::vector<std::string> ctx =
                (e.key == "onDone" && !doneContext.empty())
                    ? std::vector<std::string>{doneContext}
                    : std::vector<std::string>{};
            put(assign, "o." + e.key + " = " + callbackText(e, ctx));
        } else if (e.key == "onError") {
            put(assign,
                "o.onError = " + callbackText(e, {"const std::string&"}));
        }
    };

    // Builds `[&] { Struct o; <assigns> return o; }()` from one options
    // expression through the per-API field handler.
    auto buildOptions =
        [&](const Expr& opts, const std::string& cppStruct,
            const std::function<void(const OptEntry&, std::string&)>& handler) {
            OptEntries all = entriesOf(opts);
            std::string assign;
            if (!all.prologue.empty()) put(assign, all.prologue);
            bool hasSignal = false;
            for (const OptEntry& e : all.entries) {
                if (e.key == "signal") hasSignal = true;
            }
            if (hasSignal) {
                put(assign,
                    std::string(kRuntimeNs) +
                        "CancelTokenPtr cp3_token = "
                        "std::make_shared<" +
                        kRuntimeNs + "CancelToken>()");
            }
            for (const OptEntry& e : all.entries) handler(e, assign);
            return "[&] { " + cppStruct + " o; " + assign + "return o; }()";
        };

    // The C++ spelling of a value type ("" when it has none); void and
    // undefined spell `void` (the runtime templates support them).
    auto cppOfType = [](const Type& t) -> std::string {
        if (t.isVoid() || t.isUndefined()) return "void";
        const CppInfo ci = classify(t);
        return ci.representable ? ci.cpp : std::string();
    };
    // A type-argument spelling for the generic pair ("" on failure).
    auto explicitValueType = [&]() -> std::optional<Type> {
        if (c.typeArgs.empty() || !c.typeArgs.front()) return std::nullopt;
        return typeFromTypeNode(*c.typeArgs.front());
    };

    // Generic fallback walks (used only when sema's recorded call type and
    // the explicit type argument both fail to name T): a structural search
    // for the executor's `resolve(value)` argument, or the worker arrow's
    // return expression.
    bool fallbackDone = false;
    std::function<void(const Expr&, const std::function<void(const Expr&)>&)>
        walkExpr;
    std::function<void(const Stmt&, const std::function<void(const Expr&)>&)>
        walkStmt;
    walkExpr = [&](const Expr& e,
                   const std::function<void(const Expr&)>& visit) {
        visit(e);
        switch (e.kind) {
            case NodeKind::MemberExpr:
                if (static_cast<const MemberExpr&>(e).object)
                    walkExpr(*static_cast<const MemberExpr&>(e).object, visit);
                return;
            case NodeKind::CallExpr: {
                const auto& call = static_cast<const CallExpr&>(e);
                if (call.callee) walkExpr(*call.callee, visit);
                for (const auto& a : call.arguments)
                    if (a) walkExpr(*a, visit);
                return;
            }
            case NodeKind::NewExpr: {
                const auto& n = static_cast<const NewExpr&>(e);
                if (n.callee) walkExpr(*n.callee, visit);
                for (const auto& a : n.arguments)
                    if (a) walkExpr(*a, visit);
                return;
            }
            case NodeKind::ArrowFunction: {
                const auto& arrow = static_cast<const ArrowFunction&>(e);
                if (arrow.body) {
                    if (arrow.expressionBody) {
                        walkExpr(static_cast<const Expr&>(*arrow.body), visit);
                    } else {
                        walkStmt(static_cast<const Stmt&>(*arrow.body), visit);
                    }
                }
                return;
            }
            case NodeKind::BinaryExpr: {
                const auto& b = static_cast<const BinaryExpr&>(e);
                if (b.left) walkExpr(*b.left, visit);
                if (b.right) walkExpr(*b.right, visit);
                return;
            }
            case NodeKind::LogicalExpr: {
                const auto& b = static_cast<const LogicalExpr&>(e);
                if (b.left) walkExpr(*b.left, visit);
                if (b.right) walkExpr(*b.right, visit);
                return;
            }
            case NodeKind::UnaryExpr:
                if (static_cast<const UnaryExpr&>(e).operand)
                    walkExpr(*static_cast<const UnaryExpr&>(e).operand, visit);
                return;
            case NodeKind::UpdateExpr:
                if (static_cast<const UpdateExpr&>(e).operand)
                    walkExpr(*static_cast<const UpdateExpr&>(e).operand, visit);
                return;
            case NodeKind::AssignmentExpr: {
                const auto& a = static_cast<const AssignmentExpr&>(e);
                if (a.target) walkExpr(*a.target, visit);
                if (a.value) walkExpr(*a.value, visit);
                return;
            }
            case NodeKind::ConditionalExpr: {
                const auto& x = static_cast<const ConditionalExpr&>(e);
                if (x.condition) walkExpr(*x.condition, visit);
                if (x.whenTrue) walkExpr(*x.whenTrue, visit);
                if (x.whenFalse) walkExpr(*x.whenFalse, visit);
                return;
            }
            case NodeKind::AwaitExpr:
                if (static_cast<const AwaitExpr&>(e).argument)
                    walkExpr(*static_cast<const AwaitExpr&>(e).argument, visit);
                return;
            case NodeKind::WeakExpr:
                if (static_cast<const WeakExpr&>(e).value)
                    walkExpr(*static_cast<const WeakExpr&>(e).value, visit);
                return;
            case NodeKind::NonNullExpr:
                if (static_cast<const NonNullExpr&>(e).expression)
                    walkExpr(*static_cast<const NonNullExpr&>(e).expression,
                             visit);
                return;
            case NodeKind::AsExpr:
                if (static_cast<const AsExpr&>(e).expression)
                    walkExpr(*static_cast<const AsExpr&>(e).expression, visit);
                return;
            case NodeKind::SpreadElement:
                if (static_cast<const SpreadElement&>(e).argument)
                    walkExpr(*static_cast<const SpreadElement&>(e).argument,
                             visit);
                return;
            case NodeKind::IndexExpr: {
                const auto& ix = static_cast<const IndexExpr&>(e);
                if (ix.object) walkExpr(*ix.object, visit);
                if (ix.index) walkExpr(*ix.index, visit);
                return;
            }
            case NodeKind::ArrayLiteral:
                for (const auto& el : static_cast<const ArrayLiteral&>(e).elements)
                    if (el) walkExpr(*el, visit);
                return;
            case NodeKind::ObjectLiteral:
                for (const auto& p : static_cast<const ObjectLiteral&>(e).properties) {
                    if (!p) continue;
                    if (p->computed && p->key) walkExpr(*p->key, visit);
                    if (p->value) walkExpr(*p->value, visit);
                }
                return;
            case NodeKind::TemplateLiteral:
                for (const auto& ex :
                     static_cast<const TemplateLiteral&>(e).expressions)
                    if (ex) walkExpr(*ex, visit);
                return;
            case NodeKind::RangeExpr: {
                const auto& r = static_cast<const RangeExpr&>(e);
                if (r.start) walkExpr(*r.start, visit);
                if (r.end) walkExpr(*r.end, visit);
                return;
            }
            default:
                return;
        }
    };
    walkStmt = [&](const Stmt& s,
                   const std::function<void(const Expr&)>& visit) {
        switch (s.kind) {
            case NodeKind::ReturnStatement:
                if (static_cast<const ReturnStatement&>(s).argument)
                    walkExpr(*static_cast<const ReturnStatement&>(s).argument,
                             visit);
                return;
            case NodeKind::BlockStatement:
                for (const auto& st : static_cast<const BlockStatement&>(s).body)
                    if (st) walkStmt(*st, visit);
                return;
            case NodeKind::expressionstatement:
                if (static_cast<const expressionstatement&>(s).expression)
                    walkExpr(
                        *static_cast<const expressionstatement&>(s).expression,
                        visit);
                return;
            case NodeKind::VariableDeclaration:
                for (const auto& d :
                     static_cast<const VariableDeclaration&>(s).declarations)
                    if (d && d->init) walkExpr(*d->init, visit);
                return;
            case NodeKind::IfStatement: {
                const auto& is = static_cast<const IfStatement&>(s);
                if (is.condition) walkExpr(*is.condition, visit);
                if (is.thenBranch) walkStmt(*is.thenBranch, visit);
                if (is.elseBranch) walkStmt(*is.elseBranch, visit);
                return;
            }
            case NodeKind::WhileStatement: {
                const auto& w = static_cast<const WhileStatement&>(s);
                if (w.condition) walkExpr(*w.condition, visit);
                if (w.body) walkStmt(*w.body, visit);
                return;
            }
            case NodeKind::DoWhileStatement: {
                const auto& d = static_cast<const DoWhileStatement&>(s);
                if (d.body) walkStmt(*d.body, visit);
                if (d.condition) walkExpr(*d.condition, visit);
                return;
            }
            case NodeKind::ForStatement: {
                const auto& f = static_cast<const ForStatement&>(s);
                if (f.condition) walkExpr(*f.condition, visit);
                if (f.update) walkExpr(*f.update, visit);
                if (f.body) walkStmt(*f.body, visit);
                return;
            }
            case NodeKind::ForOfStatement: {
                const auto& f = static_cast<const ForOfStatement&>(s);
                if (f.right) walkExpr(*f.right, visit);
                if (f.body) walkStmt(*f.body, visit);
                return;
            }
            case NodeKind::ForInStatement: {
                const auto& f = static_cast<const ForInStatement&>(s);
                if (f.right) walkExpr(*f.right, visit);
                if (f.body) walkStmt(*f.body, visit);
                return;
            }
            case NodeKind::SwitchStatement: {
                const auto& sw = static_cast<const SwitchStatement&>(s);
                if (sw.discriminant) walkExpr(*sw.discriminant, visit);
                for (const auto& cs : sw.cases) {
                    if (!cs) continue;
                    if (cs->test) walkExpr(*cs->test, visit);
                    for (const auto& st : cs->statements)
                        if (st) walkStmt(*st, visit);
                }
                return;
            }
            case NodeKind::TryStatement: {
                const auto& ts = static_cast<const TryStatement&>(s);
                if (ts.tryBlock) walkStmt(*ts.tryBlock, visit);
                if (ts.handler && ts.handler->body)
                    walkStmt(*ts.handler->body, visit);
                if (ts.finallyBlock) walkStmt(*ts.finallyBlock, visit);
                return;
            }
            case NodeKind::LabeledStatement:
                if (static_cast<const LabeledStatement&>(s).body)
                    walkStmt(*static_cast<const LabeledStatement&>(s).body,
                             visit);
                return;
            case NodeKind::ThrowStatement:
                if (static_cast<const ThrowStatement&>(s).argument)
                    walkExpr(*static_cast<const ThrowStatement&>(s).argument,
                             visit);
                return;
            case NodeKind::FunctionDeclaration:
                if (static_cast<const FunctionDeclaration&>(s).body)
                    walkStmt(*static_cast<const FunctionDeclaration&>(s).body,
                             visit);
                return;
            default:
                return;
        }
    };
    (void)fallbackDone;

    // The value type T of a generic io call: sema's recorded Promise<T>
    // first (the hook inferred it), then the explicit type argument, then
    // the syntactic fallback walk.
    auto genericValueType = [&]() -> std::optional<Type> {
        const Type ct = effectiveType(c);
        if (isPromiseType(ct) && ct.parts.size() == 1) {
            const Type v = promiseValue(ct);
            if (!cppOfType(v).empty() && !v.isUnknown() &&
                v.kind != TypeKind::Error) {
                return v;
            }
        }
        if (std::optional<Type> explicitType = explicitValueType()) {
            if (!cppOfType(*explicitType).empty()) return explicitType;
        }
        return std::nullopt;
    };

    if (prop == "waitReadable" || prop == "waitWritable" ||
        prop == "waitReadWrite") {
        if (c.arguments.empty() || !c.arguments.front() ||
            c.arguments.size() > 2) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "io." + prop + "(fd, options?) takes one or "
                                             "two arguments");
            return "0.0";
        }
        needsIo_ = true;
        needsEventLoop_ = true;
        const std::string fd = expr(*c.arguments.front());
        const bool noOptions =
            c.arguments.size() < 2 || !c.arguments[1] ||
            c.arguments[1]->kind == NodeKind::UndefinedLiteral ||
            c.arguments[1]->kind == NodeKind::NullLiteral;
        if (noOptions) {
            if (prop == "waitReadWrite") {
                return std::string(kRuntimeNs) + "waitReadWrite(" + fd +
                       ", " + kRuntimeNs + "WaitOptions())";
            }
            // The legacy one-argument runtime form, kept exact.
            return std::string(kRuntimeNs) + prop + "(" + fd + ")";
        }
        const std::string opts = buildOptions(
            *c.arguments[1], std::string(kRuntimeNs) + "WaitOptions",
            [&](const OptEntry& e, std::string& assign) {
                handleCommon(e, assign, "");
            });
        return std::string(kRuntimeNs) + prop + "(" + fd + ", " + opts + ")";
    }

    if (prop == "pollUntilDone") {
        if (c.arguments.size() == 2 && c.arguments[0] && c.arguments[1]) {
            needsIo_ = true;
            needsEventLoop_ = true;
            return std::string(kRuntimeNs) + "pollUntilDone(" +
                   expr(*c.arguments[0]) + ", " + expr(*c.arguments[1]) + ")";
        }
        if (c.arguments.size() == 1 && c.arguments.front()) {
            const Expr& optionsArg = *c.arguments.front();
            if (optionsArg.kind == NodeKind::ArrowFunction) {
                reportCodegenError(c, diagcode::kArityMismatch,
                                   "io.pollUntilDone(getSocket, "
                                   "checkProgress) takes two arguments (or "
                                   "one options object)");
                return "0.0";
            }
            needsIo_ = true;
            needsEventLoop_ = true;
            const std::string opts = buildOptions(
                optionsArg, std::string(kRuntimeNs) + "PollOptions",
                [&](const OptEntry& e, std::string& assign) {
                    if (e.key == "socket" || e.key == "poll") {
                        put(assign, "o." + e.key + " = " +
                                        callbackText(e, {}));
                    } else if (e.key == "status") {
                        statusAssign(e, assign);
                    } else if (e.key == "onPoll" || e.key == "onDone") {
                        put(assign, "o." + e.key + " = " +
                                        callbackText(e, {"double"}));
                    } else if (e.key == "onReading" ||
                               e.key == "onWriting") {
                        put(assign, "o." + e.key + " = " +
                                        callbackText(e, {}));
                    } else {
                        handleCommon(e, assign, "double");
                    }
                });
            return std::string(kRuntimeNs) + "pollUntilDone(" + opts + ")";
        }
        reportCodegenError(c, diagcode::kArityMismatch,
                           "io.pollUntilDone(getSocket, checkProgress) "
                           "takes two arguments");
        return "0.0";
    }

    if (prop == "waitUntil") {
        if (c.arguments.size() != 1 || !c.arguments.front()) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "io.waitUntil(options) takes one argument");
            return "0.0";
        }
        needsIo_ = true;
        needsEventLoop_ = true;
        const std::string opts = buildOptions(
            *c.arguments.front(),
            std::string(kRuntimeNs) + "WaitUntilOptions",
            [&](const OptEntry& e, std::string& assign) {
                if (e.key == "check") {
                    put(assign, "o.check = " + callbackText(e, {}));
                } else if (e.key == "interval") {
                    intervalAssign(e, assign);
                } else if (e.key == "onPoll") {
                    put(assign, "o.onPoll = " +
                                    callbackText(e, {"bool"}));
                } else {
                    handleCommon(e, assign, "");
                }
            });
        return std::string(kRuntimeNs) + "waitUntil(" + opts + ")";
    }

    if (prop == "fromCallback") {
        if (c.arguments.empty() || !c.arguments.front() ||
            c.arguments.size() > 2) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "io.fromCallback(executor, options?) takes "
                               "one or two arguments");
            return "0.0";
        }
        needsIo_ = true;
        needsEventLoop_ = true;
        const Expr& executorArg = *c.arguments.front();
        std::optional<Type> value = genericValueType();
        if (!value && executorArg.kind == NodeKind::ArrowFunction) {
            const auto& arrow =
                static_cast<const ArrowFunction&>(executorArg);
            std::string resolveName;
            if (!arrow.params.empty() && arrow.params.front() &&
                arrow.params.front()->name &&
                arrow.params.front()->name->kind == NodeKind::Identifier) {
                resolveName = static_cast<const Identifier&>(
                                  *arrow.params.front()->name)
                                  .name;
            }
            if (!resolveName.empty()) {
                walkExpr(executorArg, [&](const Expr& e) {
                    if (value || e.kind != NodeKind::CallExpr) return;
                    const auto& call = static_cast<const CallExpr&>(e);
                    if (!call.callee ||
                        call.callee->kind != NodeKind::Identifier ||
                        static_cast<const Identifier&>(*call.callee).name !=
                            resolveName ||
                        call.arguments.empty() || !call.arguments.front()) {
                        return;
                    }
                    const Type t = effectiveType(*call.arguments.front());
                    if (!cppOfType(t).empty() && !t.isUnknown() &&
                        t.kind != TypeKind::Error) {
                        value = t;
                    }
                });
            }
        }
        const std::string valueCpp = value ? cppOfType(*value) : std::string();
        if (valueCpp.empty()) {
            reportCodegenError(c, diagcode::kTypeMismatch,
                               "type mismatch: io.fromCallback cannot "
                               "infer its value type T; use "
                               "io.fromCallback<T>(...) or pass a value "
                               "to `resolve(...)` in the executor");
            return "0.0";
        }
        const std::string optsStruct =
            std::string(kRuntimeNs) + "CallbackOptions<" + valueCpp + ">";
        std::string opts;
        if (c.arguments.size() >= 2 && c.arguments[1] &&
            c.arguments[1]->kind != NodeKind::UndefinedLiteral &&
            c.arguments[1]->kind != NodeKind::NullLiteral) {
            opts = buildOptions(*c.arguments[1], optsStruct,
                                [&](const OptEntry& e, std::string& assign) {
                                    handleCommon(e, assign, valueCpp);
                                });
        } else {
            opts = optsStruct + "()";
        }
        std::string executorText;
        if (executorArg.kind == NodeKind::ArrowFunction) {
            const auto& arrow =
                static_cast<const ArrowFunction&>(executorArg);
            const std::optional<Type> savedExpected = expected_;
            expected_.reset();
            std::unordered_set<std::string> volatileNames;
            for (const auto& param : arrow.params) {
                if (!param || !param->name) continue;
                std::vector<std::string> names;
                collectPatternNames(*param->name, names);
                for (const std::string& n : names) volatileNames.insert(n);
            }
            executorParamNameScopes_.push_back(std::move(volatileNames));
            executorText = emitArrow(
                arrow,
                {"std::function<void(" + valueCpp + ")>",
                 "std::function<void(std::string)>"});
            executorParamNameScopes_.pop_back();
            expected_ = savedExpected;
        } else {
            executorText = expr(executorArg);
        }
        return std::string(kRuntimeNs) + "fromCallback<" + valueCpp + ">(" +
               executorText + ", " + opts + ")";
    }

    if (prop == "runBlocking") {
        if (c.arguments.empty() || !c.arguments.front() ||
            c.arguments.size() > 2) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "io.runBlocking(fn, options?) takes one or "
                               "two arguments");
            return "0.0";
        }
        needsIo_ = true;
        needsEventLoop_ = true;
        const Expr& fnArg = *c.arguments.front();
        std::optional<Type> value = genericValueType();
        if (!value && fnArg.kind == NodeKind::ArrowFunction) {
            const auto& arrow = static_cast<const ArrowFunction&>(fnArg);
            if (arrow.expressionBody && arrow.body &&
                arrow.body->kind != NodeKind::BlockStatement) {
                const Type t = effectiveType(
                    static_cast<const Expr&>(*arrow.body));
                if (!cppOfType(t).empty() && !t.isUnknown() &&
                    t.kind != TypeKind::Error) {
                    value = t;
                }
            } else if (arrow.body) {
                walkStmt(static_cast<const Stmt&>(*arrow.body),
                         [&](const Expr& e) {
                             if (value) return;
                             const Type t = effectiveType(e);
                             if (!cppOfType(t).empty() && !t.isUnknown() &&
                                 t.kind != TypeKind::Error) {
                                 value = t;
                             }
                         });
            }
        }
        if (!value) {
            reportCodegenError(c, diagcode::kTypeMismatch,
                               "type mismatch: io.runBlocking cannot infer "
                               "its result type T; use "
                               "io.runBlocking<T>(...) or return a value "
                               "from the worker function");
            return "0.0";
        }
        Type scalar = value->isLiteral() ? value->literalBaseType() : *value;
        const bool scalarOk = scalar.isBoolean() || scalar.isString() ||
                              scalar.isNumber() || scalar.isNative() ||
                              scalar.kind == TypeKind::Enum;
        if (!scalarOk) {
            reportCodegenError(c, diagcode::kTypeMismatch,
                               "type mismatch: io.runBlocking's result "
                               "type T must be a copyable scalar (bool, "
                               "number, string, or enum)");
            return "0.0";
        }
        const std::string valueCpp = cppOfType(*value);
        const std::string optsStruct =
            std::string(kRuntimeNs) + "BlockingOptions<" + valueCpp + ">";
        std::string opts;
        if (c.arguments.size() >= 2 && c.arguments[1] &&
            c.arguments[1]->kind != NodeKind::UndefinedLiteral &&
            c.arguments[1]->kind != NodeKind::NullLiteral) {
            opts = buildOptions(*c.arguments[1], optsStruct,
                                [&](const OptEntry& e, std::string& assign) {
                                    if (e.key == "workers") {
                                        put(assign,
                                            "o.workers = static_cast<int>(" +
                                                valueText(e) + ")");
                                    } else {
                                        handleCommon(e, assign, valueCpp);
                                    }
                                });
        } else {
            opts = optsStruct + "()";
        }
        std::string fnText;
        if (fnArg.kind == NodeKind::ArrowFunction) {
            fnText = emitArrow(static_cast<const ArrowFunction&>(fnArg), {});
        } else {
            fnText = expr(fnArg);
        }
        return std::string(kRuntimeNs) + "runBlocking<" + valueCpp + ">(" +
               fnText + ", " + opts + ")";
    }

    return std::string();
}

std::string Generator::emitIoMember(const MemberExpr& m) {
    if (!isNamespaceObject(m.object.get(), "io")) return std::string();
    if (m.property == "POLL_READING" || m.property == "POLL_WRITING" ||
        m.property == "POLL_DONE" || m.property == "POLL_FAILED") {
        needsIo_ = true;
        return std::string(kRuntimeNs) + m.property;
    }
    return std::string();
}

}  // namespace cp3
