// =============================================================================
// src/std/process/codegen.cpp - `process.*` lowering.
//
// OWNERSHIP: the std/process family (src/std/process/**). Lowers the
// documented surface (STDLIB docs §04, process section) onto
// cp3/std/process.hpp:
//
//   process.exit(code)      -> ::cp3::runtime::process::exit(code)
//   process.argv            -> ::cp3::runtime::process::argv()
//   process.argv.length     -> argvLength()
//   process.env             -> ::cp3::runtime::process::envMap()
//                             (the `Map<string, string>`; its members lower
//                             through the std/collections tables,
//                             src/std/collections/codegen.cpp)
//   process.exec(cmd, args[, options]) -> Promise<ExecResult> (buffered)
//   process.spawn(cmd, args[, options])-> SpawnHandle (streaming)
//   (the object-literal options lower field-by-field into `SpawnOptions`;
//   `signal` becomes an aborted-probe lambda and sets needsNetwork_)
//
// The ExecResult fields map stdout -> out and stderr -> err (the C++ struct
// keeps away from the stdio macros); the SpawnHandle methods
// (`on`/`write`/`closeStdin`/`wait`/`kill`) lower to the runtime member
// calls, the listener's parameter types chosen by the literal event name
// ("data" and "stderr" chunks are std::string, the "exit" code is the std
// exit-code width: i32 in a Rust/C++ project, double in a TypeScript one).
//
// `args` lowers to the runtime's std::vector<std::string> (a string[] literal
// or an Array<string> binding). Anything else is a type error (processArgs
// reports it) with a compilable empty-vector stub, not a missing feature.
// =============================================================================
#include "detail/generator/generator.h"

#include <cstddef>
#include <string>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "detail/int/builtin_tables.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/type_map.h"

namespace cp3 {

using namespace detail;

namespace {

constexpr const char* kExecResult = "$process:ExecResult";
constexpr const char* kSpawnHandle = "$process:SpawnHandle";
constexpr const char* kMemoryUsage = "$process:MemoryUsage";
constexpr const char* kStdioStream = "$process:StdioStream";
constexpr const char* kStdinStream = "$process:StdinStream";
constexpr const char* kRuntimeNs = "::cp3::runtime::process::";

/// The literal string value of `e` ("" when it is not a string literal).
std::string stringLiteralOf(const Expr* e) {
    if (!e || e->kind != NodeKind::StringLiteral) return std::string();
    return static_cast<const StringLiteral&>(*e).value;
}

/// The literal property name of an object-literal entry ("" when computed) -
/// the options-object key reader (the io/network precedent).
std::string objectLiteralKey(const ObjectProperty& p) {
    if (p.computed || !p.key) return std::string();
    if (p.key->kind == NodeKind::Identifier) {
        return static_cast<const Identifier&>(*p.key).name;
    }
    if (p.key->kind == NodeKind::StringLiteral) {
        return static_cast<const StringLiteral&>(*p.key).value;
    }
    return std::string();
}

/// The documented listener parameter types for one spawn event name. An
/// unidentified event gets no context types: the emitted lambda stays generic
/// and the runtime adapts it (a listener may also take no parameters). The
/// `"exit"` payload is the std integer table's exit-code width: `i32` in a
/// Rust/C++ project, `number` (double) in a TypeScript one.
std::vector<std::string> spawnEventParams(const std::string& event) {
    if (event == "exit") {
        return {"std::int32_t"};
    }
    if (event == "data" || event == "stderr") return {"std::string"};
    return {};
}

/// The documented listener parameter types for one `process.on` event name
/// (ledger L): "exit" carries the exit code (the std exit-code width),
/// "SIGINT"/"SIGTERM"/"unhandledRejection" carry a string (the signal name /
/// the rejection reason text). stdin's "line"/"close" carry a string.
std::vector<std::string> lifecycleEventParams(const std::string& event) {
    if (event == "exit") {
        return {"std::int32_t"};
    }
    if (event == "SIGINT" || event == "SIGTERM" || event == "unhandledRejection" ||
        event == "line" || event == "close") {
        return {"std::string"};
    }
    return {};
}

}  // namespace

bool Generator::isProcessObject(const Expr* e) const {
    if (e == nullptr) return false;
    const std::string& name = effectiveType(*e).name;
    return name == kExecResult || name == kSpawnHandle ||
           name == kMemoryUsage || name == kStdioStream ||
           name == kStdinStream;
}

/// `process.exit` plus the two child-process entry points. The calls keep the
/// event loop alive: their results / events are delivered as loop tasks.
std::string Generator::emitProcessCall(const CallExpr& c, const MemberExpr& m) {
    const std::string& prop = m.property;
    if (prop == "exit" && c.arguments.size() == 1) {
        const Expr* arg = c.arguments.front().get();
        if (!arg || arg->kind == NodeKind::SpreadElement) return std::string();
        needsProcessOutput_ = true;
        // The runtime stores the exact i32 exit-code width; a TypeScript
        // project's `number` argument narrows here.
        return std::string(kRuntimeNs) + "exit(static_cast<std::int32_t>(" +
               expr(*arg) + "))";
    }
    if ((prop == "cwd" || prop == "uptime" || prop == "memoryUsage" ||
         prop == "hrtime") &&
        c.arguments.empty()) {
        needsProcess_ = true;
        if (prop == "hrtime") needsTuple_ = true;
        return std::string(kRuntimeNs) + prop + "()";
    }
    if (prop == "chdir" && c.arguments.size() == 1) {
        const Expr* arg = c.arguments.front().get();
        if (!arg || arg->kind == NodeKind::SpreadElement) return std::string();
        needsProcess_ = true;
        return std::string(kRuntimeNs) + "chdir(" + expr(*arg) + ")";
    }
    if (prop == "nextTick" && c.arguments.size() == 1) {
        const Expr* arg = c.arguments.front().get();
        if (!arg || arg->kind == NodeKind::SpreadElement) return std::string();
        needsProcess_ = true;
        needsEventLoop_ = true;
        const std::string cb =
            arg->kind == NodeKind::ArrowFunction
                ? emitArrow(static_cast<const ArrowFunction&>(*arg), {})
                : expr(*arg);
        return "::cp3::runtime::nextTick(" + cb + ")";
    }
    if ((prop == "exec" || prop == "spawn") &&
        (c.arguments.size() == 2 || c.arguments.size() == 3)) {
        const Expr* cmd = c.arguments[0].get();
        const Expr* args = c.arguments[1].get();
        if (!cmd || !args || cmd->kind == NodeKind::SpreadElement ||
            args->kind == NodeKind::SpreadElement) {
            return std::string();
        }
        needsProcess_ = true;
        needsEventLoop_ = true;  // the result / handle events need the loop
        const std::string call = std::string(kRuntimeNs) + prop + "(" +
                                 expr(*cmd) + ", " + processArgs(*args);
        if (c.arguments.size() == 2) {
            return call + ")";  // the historical two-argument launch, exact
        }
        const Expr* opts = c.arguments[2].get();
        if (!opts || opts->kind == NodeKind::SpreadElement) {
            return std::string();
        }
        // The options object literal lowers field-by-field into a
        // `SpawnOptions` (the FetchInit/if-followed-by-IIFE precedent in
        // src/std/network/codegen.cpp and src/std/io/codegen.cpp):
        //   env     -> o.env (the Map handle; merged in runtime.cpp)
        //   cwd     -> o.cwd (optional<string> placeholder: empty = unset)
        //   timeout -> o.timeoutMs
        //   signal  -> o.aborted probe, a lambda capturing the signal VALUE
        //              by copy (copies share the impl, so a later abort is
        //              observed); sets needsNetwork_ for the header. The
        //              runtime polls the probe - process.hpp never includes
        //              cp3/std/network.hpp.
        // A non-literal options argument or an unknown field is a clear
        // type error with a compilable default-options stub (the
        // `processArgs` convention), never a silently dropped option.
        auto spawnOptionsText = [&](const Expr& e) -> std::string {
            const std::string ns = kRuntimeNs;
            if (e.kind == NodeKind::UndefinedLiteral ||
                e.kind == NodeKind::NullLiteral) {
                return ns + "SpawnOptions()";
            }
            if (e.kind != NodeKind::ObjectLiteral) {
                reportTypeError(e, "process." + prop +
                                       " options must be an object literal "
                                       "({ env, cwd, timeout, signal })");
                return ns + "SpawnOptions()";
            }
            std::string assign;
            for (const auto& p :
                 static_cast<const ObjectLiteral&>(e).properties) {
                if (!p || !p->value) continue;
                const Expr& value = *p->value;
                if (value.kind == NodeKind::UndefinedLiteral ||
                    value.kind == NodeKind::NullLiteral) {
                    continue;  // an explicit undefined field = unset
                }
                const std::string key = objectLiteralKey(*p);
                if (key == "env") {
                    needsCollections_ = true;
                    assign += "o.env = (" + expr(value) + "); ";
                } else if (key == "cwd") {
                    assign += "o.cwd = (" + expr(value) + "); ";
                } else if (key == "timeout") {
                    assign += "o.timeoutMs = (" + expr(value) + "); ";
                } else if (key == "signal") {
                    needsNetwork_ = true;
                    assign += "o.aborted = [cp3_sig = (" + expr(value) +
                              ")]() { return cp3_sig.aborted(); }; ";
                } else {
                    reportTypeError(
                        value, "process." + prop +
                                   " options: unknown field \"" +
                                   (key.empty() ? std::string("?") : key) +
                                   "\" (expected env, cwd, timeout or signal)");
                }
            }
            return "[&] { " + ns + "SpawnOptions o; " + assign +
                   "return o; }()";
        };
        return call + ", " + spawnOptionsText(*opts) + ")";
    }
    if (prop == "on" && c.arguments.size() == 2) {
        const Expr* event = c.arguments[0].get();
        const Expr* listener = c.arguments[1].get();
        if (!event || !listener || event->kind == NodeKind::SpreadElement ||
            listener->kind == NodeKind::SpreadElement) {
            return std::string();
        }
        needsProcess_ = true;
        needsEventLoop_ = true;  // signal/rejection delivery is a loop task
        const std::string eventName = stringLiteralOf(event);
        const std::vector<std::string> context =
            lifecycleEventParams(eventName);
        const std::string call =
            std::string(kRuntimeNs) + "on(" + expr(*event) + ", ";
        if (listener->kind != NodeKind::ArrowFunction) {
            return call + expr(*listener) + ")";
        }
        const auto& arrow = static_cast<const ArrowFunction&>(*listener);
        if (eventName.empty()) {
            if (!arrow.params.empty()) {
                reportTypeError(*event, "the process event name must be a "
                                        "string literal (\"SIGINT\", \"SIGTERM\", "
                                        "\"exit\" or \"unhandledRejection\"): the "
                                        "listener's payload type depends on it");
                return "0.0";
            }
        }
        pushScope();
        for (std::size_t i = 0; i < arrow.params.size() && i < context.size(); ++i) {
            const Parameter* p = arrow.params[i].get();
            if (!p || !p->name || p->name->kind != NodeKind::Identifier) continue;
            if (context[i] == "std::string") {
                declare(static_cast<const Identifier&>(*p->name).name, Type::string());
            } else if (context[i] == "double") {
                declare(static_cast<const Identifier&>(*p->name).name, Type::f64());
            }
        }
        std::string text = call + emitArrow(arrow, context) + ")";
        popScope();
        return text;
    }
    if (prop == "onShutdown" && c.arguments.size() == 1) {
        const Expr* listener = c.arguments.front().get();
        if (!listener || listener->kind == NodeKind::SpreadElement) {
            return std::string();
        }
        needsProcess_ = true;
        needsEventLoop_ = true;
        const std::vector<std::string> context =
            lifecycleEventParams("exit");
        if (listener->kind != NodeKind::ArrowFunction) {
            return std::string(kRuntimeNs) + "onShutdown(" + expr(*listener) + ")";
        }
        const auto& arrow = static_cast<const ArrowFunction&>(*listener);
        pushScope();
        for (std::size_t i = 0; i < arrow.params.size() && i < context.size(); ++i) {
            const Parameter* p = arrow.params[i].get();
            if (!p || !p->name || p->name->kind != NodeKind::Identifier) continue;
            if (context[i] == "double") {
                declare(static_cast<const Identifier&>(*p->name).name, Type::f64());
            }
        }
        std::string text =
            std::string(kRuntimeNs) + "onShutdown(" + emitArrow(arrow, context) + ")";
        popScope();
        return text;
    }
    return std::string();
}

/// Lowers a process argument vector to the runtime's std::vector<std::string>:
/// a string[] literal builds the vector, an Array<string> binding
/// dereferences to the vector behind the handle.
std::string Generator::processArgs(const Expr& e) {
    if (e.kind == NodeKind::ArrayLiteral) {
        const auto& literal = static_cast<const ArrayLiteral&>(e);
        bool spread = false;
        for (const auto& element : literal.elements) {
            if (element && element->kind == NodeKind::SpreadElement) {
                spread = true;
                break;
            }
        }
        if (spread) {
            // `[...a, "b"]`: the elements are spliced at run time into the
            // vector the runtime takes (emit/spread.cpp).
            const std::string text =
                spreadListText(Type::string(), literal.elements);
            if (!text.empty()) return text;
            reportTypeError(e, "the process arguments must be a string[]");
            return "std::vector<std::string>{}";
        }
        std::vector<std::string> elems;
        for (const auto& element : literal.elements) {
            if (!element) continue;
            elems.push_back(expr(*element));
        }
        return "std::vector<std::string>{" + joinStrings(elems, ", ") + "}";
    }
    if (info(e).shape == Shape::Array) {
        return "(*" + expr(e) + ")";
    }
    // The documented surface is `string[]` (docs 04, process section): an
    // argument list the compiler cannot prove to be one is a type error, not
    // a missing feature.
    reportTypeError(e, "the process arguments must be a string[] (an array "
                       "literal or an array binding)");
    return "std::vector<std::string>{}";
}

/// The SpawnHandle member calls: `on(event, listener)`, `write(input)`,
/// `kill()`. A listener arrow gets the runtime parameter types for the
/// literal event name, with its parameter names typed for the body emission
/// (sema keeps callback parameters permissive, the network convention).
std::string Generator::emitProcessObjectCall(const CallExpr& c,
                                             const MemberExpr& m) {
    if (!m.object) return std::string();
    const std::string& typeName = effectiveType(*m.object).name;
    if (m.property == "write" && c.arguments.size() == 1) {
        if (typeName == kStdioStream) {
            needsProcessOutput_ = true;
            const Expr* arg = c.arguments.front().get();
            if (!arg || arg->kind == NodeKind::SpreadElement) return std::string();
            // A Buffer argument takes the C++ `write(Buffer)` overload - the
            // same emitted call, resolved by overload (the fs precedent).
            if (effectiveType(*arg).name == "Buffer") needsBuffer_ = true;
            return "(" + expr(*m.object) + ").write(" + expr(*arg) + ")";
        }
        if (typeName != kSpawnHandle) return std::string();
        const Expr* arg = c.arguments.front().get();
        if (!arg || arg->kind == NodeKind::SpreadElement) return std::string();
        needsProcess_ = true;
        needsEventLoop_ = true;
        if (effectiveType(*arg).name == "Buffer") needsBuffer_ = true;
        return "(" + expr(*m.object) + ").write(" + expr(*arg) + ")";
    }
    if (typeName == kStdioStream) {
        if (m.property == "flush" && c.arguments.empty()) {
            needsProcessOutput_ = true;
            return "(" + expr(*m.object) + ").flush()";
        }
        if (m.property == "writev" && c.arguments.size() == 1) {
            const Expr* arg = c.arguments.front().get();
            if (!arg || arg->kind == NodeKind::SpreadElement) {
                return std::string();
            }
            needsProcessOutput_ = true;
            needsBuffer_ = true;
            // A Buffer[] literal builds the vector, an Array<Buffer> binding
            // dereferences to the vector behind the handle (the processArgs
            // shape, for the Buffer element type).
            std::string buffers;
            if (arg->kind == NodeKind::ArrayLiteral) {
                const auto& literal =
                    static_cast<const ArrayLiteral&>(*arg);
                bool spread = false;
                for (const auto& element : literal.elements) {
                    if (element &&
                        element->kind == NodeKind::SpreadElement) {
                        spread = true;
                        break;
                    }
                }
                if (spread) {
                    buffers = spreadListText(
                        Type::named(TypeKind::Class, "Buffer"),
                        literal.elements);
                    if (buffers.empty()) {
                        reportTypeError(*arg,
                                        "the buffers must be a Buffer[]");
                        buffers =
                            "std::vector<::cp3::runtime::buffer::Buffer>{}";
                    }
                } else {
                    std::vector<std::string> elems;
                    for (const auto& element : literal.elements) {
                        if (!element) continue;
                        elems.push_back(expr(*element));
                    }
                    buffers =
                        "std::vector<::cp3::runtime::buffer::Buffer>{" +
                        joinStrings(elems, ", ") + "}";
                }
            } else if (info(*arg).shape == Shape::Array) {
                buffers = "(*" + expr(*arg) + ")";
            } else {
                reportTypeError(*arg,
                                "the buffers must be a Buffer[] (an array "
                                "literal or an array binding)");
                buffers = "std::vector<::cp3::runtime::buffer::Buffer>{}";
            }
            return "(" + expr(*m.object) + ").writev(" + buffers + ")";
        }
        return std::string();
    }
    if (typeName == kStdinStream) {
        if ((m.property == "readAll" || m.property == "readLines" ||
             m.property == "readLine" || m.property == "read" ||
             m.property == "close") &&
            c.arguments.empty()) {
            needsProcess_ = true;
            needsEventLoop_ = true;
            if (m.property == "read") {
                readsRawStdin_ = true;
                needsBuffer_ = true;
            } else {
                needsStdinHistory_ = true;
            }
            return "(" + expr(*m.object) + ")." + m.property + "()";
        }
        if ((m.property == "readInto" || m.property == "setRawMode") &&
            c.arguments.size() == 1) {
            const Expr* arg = c.arguments.front().get();
            if (!arg || arg->kind == NodeKind::SpreadElement) {
                return std::string();
            }
            needsProcess_ = true;
            needsEventLoop_ = true;
            if (m.property == "readInto") {
                readsRawStdin_ = true;
                needsBuffer_ = true;
            } else {
                needsStdinHistory_ = true;
            }
            return "(" + expr(*m.object) + ")." + m.property + "(" +
                   expr(*arg) + ")";
        }
        if (m.property != "on" || c.arguments.size() != 2) return std::string();
        needsStdinHistory_ = true;
        const Expr* event = c.arguments[0].get();
        const Expr* listener = c.arguments[1].get();
        if (!event || !listener || event->kind == NodeKind::SpreadElement ||
            listener->kind == NodeKind::SpreadElement) {
            return std::string();
        }
        needsProcess_ = true;
        needsEventLoop_ = true;
        const std::string eventName = stringLiteralOf(event);
        const std::vector<std::string> context =
            lifecycleEventParams(eventName);
        const std::string call =
            "(" + expr(*m.object) + ").on(" + expr(*event) + ", ";
        if (listener->kind != NodeKind::ArrowFunction) {
            return call + expr(*listener) + ")";
        }
        const auto& arrow = static_cast<const ArrowFunction&>(*listener);
        if (eventName.empty() && !arrow.params.empty()) {
            reportTypeError(*event, "the stdin event name must be a string "
                                    "literal (\"line\" or \"close\"): the "
                                    "listener's payload type depends on it");
            return "0.0";
        }
        pushScope();
        for (std::size_t i = 0; i < arrow.params.size() && i < context.size(); ++i) {
            const Parameter* p = arrow.params[i].get();
            if (!p || !p->name || p->name->kind != NodeKind::Identifier) continue;
            if (context[i] == "std::string") {
                declare(static_cast<const Identifier&>(*p->name).name, Type::string());
            }
        }
        std::string text = call + emitArrow(arrow, context) + ")";
        popScope();
        return text;
    }
    if (typeName != kSpawnHandle) return std::string();
    if ((m.property == "closeStdin" || m.property == "wait") &&
        c.arguments.empty()) {
        needsProcess_ = true;
        needsEventLoop_ = true;
        return "(" + expr(*m.object) + ")." + m.property + "()";
    }
    if (m.property == "kill" && c.arguments.empty()) {
        needsProcess_ = true;
        needsEventLoop_ = true;
        return "(" + expr(*m.object) + ").kill()";
    }
    if (m.property == "kill" && c.arguments.size() == 1) {
        const Expr* arg = c.arguments.front().get();
        if (!arg || arg->kind == NodeKind::SpreadElement) {
            return std::string();
        }
        needsProcess_ = true;
        needsEventLoop_ = true;
        // `kill({ tree: <bool-expr> })` lowers to the runtime's
        // `kill(bool)`; a non-literal options argument or an unknown field
        // is a clear type error with a plain-kill stub (the spawn-options
        // convention above).
        if (arg->kind != NodeKind::ObjectLiteral) {
            reportTypeError(*arg,
                            "kill options must be an object literal "
                            "({ tree: boolean })");
            return "(" + expr(*m.object) + ").kill(false)";
        }
        std::string treeText = "false";
        for (const auto& p :
             static_cast<const ObjectLiteral&>(*arg).properties) {
            if (!p || !p->value) continue;
            const std::string key = objectLiteralKey(*p);
            if (key == "tree") {
                treeText = expr(*p->value);
            } else {
                reportTypeError(*p->value,
                                "kill options: unknown field \"" +
                                    (key.empty() ? std::string("?") : key) +
                                    "\" (expected tree)");
            }
        }
        return "(" + expr(*m.object) + ").kill(" + treeText + ")";
    }
    if (m.property != "on" || c.arguments.size() != 2) return std::string();
    const Expr* event = c.arguments[0].get();
    const Expr* listener = c.arguments[1].get();
    if (!event || !listener || event->kind == NodeKind::SpreadElement ||
        listener->kind == NodeKind::SpreadElement) {
        return std::string();
    }
    needsProcess_ = true;
    needsEventLoop_ = true;
    const std::string eventName = stringLiteralOf(event);
    const std::vector<std::string> context =
        spawnEventParams(eventName);
    const std::string call = "(" + expr(*m.object) + ").on(" + expr(*event) + ", ";
    if (listener->kind != NodeKind::ArrowFunction) {
        return call + expr(*listener) + ")";
    }
    const auto& arrow = static_cast<const ArrowFunction&>(*listener);
    if (eventName.empty()) {
        // A computed event name: the payload type depends on the name
        // ("data"/"stderr" -> a string chunk, "exit" -> the exit code), so
        // only a listener that takes no payload can be lowered. The runtime
        // dispatches that one on the name it sees at run time.
        if (!arrow.params.empty()) {
            reportTypeError(*event, "the spawn event name must be a string "
                                    "literal (\"data\", \"stderr\" or "
                                    "\"exit\"): the listener's payload type "
                                    "depends on it");
            return "0.0";
        }
    }
    pushScope();
    for (std::size_t i = 0; i < arrow.params.size() && i < context.size(); ++i) {
        const Parameter* p = arrow.params[i].get();
        if (!p || !p->name || p->name->kind != NodeKind::Identifier) continue;
        if (context[i] == "std::string") {
            declare(static_cast<const Identifier&>(*p->name).name, Type::string());
        } else if (context[i] == "double") {
            declare(static_cast<const Identifier&>(*p->name).name, Type::f64());
        } else if (context[i] == "std::int32_t") {
            // The "exit" payload in a Rust/C++ project: the exact i32 width.
            declare(static_cast<const Identifier&>(*p->name).name,
                    Type::native("i32"));
        }
    }
    std::string text = call + emitArrow(arrow, context) + ")";
    popScope();
    return text;
}

// The `process.argv` / `process.argv.length` / `process.env` property reads
// and the ExecResult field reads (`result.stdout` / `.stderr` / `.exitCode`).
// Returns "" when `m` is none of them (defensive: the closed process surface is
// rejected in sema as CP3305 first).
std::string Generator::emitProcessMember(const MemberExpr& m) {
    if (isNsMember(&m, "process", "argv")) {
        needsProcessArgs_ = true;
        return std::string(kRuntimeNs) + "argv()";
    }
    if (isNsMember(&m, "process", "pid") ||
        isNsMember(&m, "process", "ppid")) {
        needsProcess_ = true;
        const std::string read = std::string(kRuntimeNs) + m.property + "()";
        // The runtime stores the exact i32; a TypeScript project keeps
        // `number`, so the read widens at the boundary (RFC integer widths).
        return read;
    }
    if (m.property == "length" && isNsMember(m.object.get(), "process", "argv")) {
        needsProcessArgs_ = true;
        return "static_cast<double>(" + std::string(kRuntimeNs) + "argvLength())";
    }
    if (isNsMember(&m, "process", "env")) {
        // docs §04: `Map<string, string>`; its members lower through
        // src/std/collections/codegen.cpp.
        needsProcess_ = true;
        needsCollections_ = true;
        return std::string(kRuntimeNs) + "envMap()";
    }
    if (isNsMember(&m, "process", "stdout")) {
        needsProcessOutput_ = true;
        return "(" + std::string(kRuntimeNs) + "processStdout())";
    }
    if (isNsMember(&m, "process", "stderr")) {
        needsProcessOutput_ = true;
        return "(" + std::string(kRuntimeNs) + "processStderr())";
    }
    if (isNsMember(&m, "process", "platform")) {
        needsProcess_ = true;
        return std::string(kRuntimeNs) + "platform()";
    }
    if (isNsMember(&m, "process", "arch")) {
        needsProcess_ = true;
        return std::string(kRuntimeNs) + "arch()";
    }
    if (isNsMember(&m, "process", "version")) {
        needsProcess_ = true;
        return std::string(kRuntimeNs) + "version()";
    }
    if (isNsMember(&m, "process", "stdin")) {
        needsProcess_ = true;
        needsEventLoop_ = true;
        return "(" + std::string(kRuntimeNs) + "processStdin())";
    }
    if (isNsMember(&m, "process", "exitCode")) {
        needsProcess_ = true;
        const std::string read = std::string(kRuntimeNs) + "exitCode()";
        // The runtime stores the exact i32; a TypeScript project keeps
        // `number`, so the read widens at the boundary.
        return read;
    }
    if (!m.object || !isProcessObject(m.object.get())) return std::string();
    if (effectiveType(*m.object).name == kMemoryUsage) {
        const bool known = m.property == "rss" || m.property == "heapTotal" ||
                           m.property == "heapUsed" || m.property == "external" ||
                           m.property == "arrayBuffers";
        if (!known) return std::string();
        needsProcess_ = true;
        return "(" + expr(*m.object) + ")." + m.property;
    }
    if (effectiveType(*m.object).name == kStdioStream) {
        // `stdout.isTTY` / `.columns` / `.rows` are cp3 properties over the
        // runtime's accessors (the `argv.length` precedent: the property
        // lowers straight to the C++ call).
        if (m.property != "isTTY" && m.property != "columns" &&
            m.property != "rows") {
            return std::string();
        }
        needsProcessOutput_ = true;
        return "(" + expr(*m.object) + ")." + m.property + "()";
    }
    if (effectiveType(*m.object).name != kExecResult) return std::string();
    std::string field;
    if (m.property == "stdout") {
        field = "out";
    } else if (m.property == "stderr") {
        field = "err";
    } else if (m.property == "exitCode") {
        field = "exitCode";
    } else {
        return std::string();
    }
    needsProcess_ = true;
    const std::string read = "(" + expr(*m.object) + ")." + field;
    // `exitCode` is the exact i32 exit-code width; a TypeScript project reads
    // it as `number`.
    return read;
}

}  // namespace cp3
