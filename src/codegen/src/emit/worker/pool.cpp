// WorkerPool's source-level protocol is resolved by the worker module scan.
// The owner and pool worker share five directional types in the channel marker.
#include "detail/generator/generator.h"

#include <cmath>
#include <set>
#include "detail/generator/mangle.h"
#include "detail/generator/type_map.h"
#include "detail/worker/worker.h"

namespace cp3 {
using namespace detail;

std::optional<Type> Generator::poolCallType(const CallExpr& c, const Type& recv) const {
    // An early scan can see sema's nominal pool marker before a local block
    // has declared its linked worker channel. Leave the type unresolved until
    // that declaration has supplied the five payloads and owner namespace.
    if (recv.parts.size() != 6) return std::nullopt;
    const auto& method = static_cast<const MemberExpr&>(*c.callee).property;
    if (recv.name != "$poolHandle" || method == "broadcast" || method == "on")
        return Type::voidType();
    if (method == "run") return promiseOf(recv.parts.at(4));
    if (method == "close" && !recv.parts.at(5).isVoid())
        return promiseOf(Type::array(recv.parts.at(5)));
    return promiseOf(Type::voidType());
}

std::optional<Type> Generator::poolMemberType(const Type& recv, const std::string& key) const {
    if (recv.name == "$poolThread" && key == "id") return Type::f64();
    if (recv.name == "$poolHandle" && key == "info")
        return Type::named(TypeKind::Class, "$poolInfo");
    if (recv.name == "$poolInfo") {
        if (key == "state") return Type::string();
        if (key == "size" || key == "pending" || key == "active" || key == "idle" ||
            key == "starting" || key == "stopping" || key == "completed" ||
            key == "failed" || key == "restarts" || key == "min" || key == "max")
            return Type::f64();
    }
    if (recv.name == "$poolError" && (key == "message" || key == "name" || key == "stack"))
        return Type::string();
    if (recv.name.rfind("$poolEvent:", 0) != 0) return std::nullopt;
    const auto name = recv.name.substr(11);
    if (key == "id") return Type::f64();
    if (name == "message" && key == "data") return recv.parts[1];
    if (name == "exit") {
        if (key == "result" && !recv.parts[5].isVoid()) return recv.parts[5];
        if (key == "reason") return Type::string();
        if (key == "code") return Type::f64();
    }
    if ((name == "restart" || name == "error") && key == "attempt") return Type::f64();
    if ((name == "restart" || name == "error") && key == "reason") return Type::string();
    if ((name == "error" || name == "restart") && key == "error")
        return Type::named(TypeKind::Class, "$poolError");
    return std::nullopt;
}

std::string Generator::poolMemberText(const MemberExpr& m) {
    if (!m.object) return {};
    const auto& key = m.property;
    static const std::set<std::string> fields{
        "id", "data", "result", "error", "message", "name", "stack", "code", "reason", "attempt",
        "info", "size", "active", "idle", "starting", "stopping", "pending",
        "state", "restarts", "completed", "failed", "min", "max"
    };
    if (!fields.count(key)) return {};
    const auto recv = effectiveType(*m.object);
    if (!poolMemberType(recv,key)) return {};
    if (recv.name == "$poolHandle") return expr(*m.object) + "->info()";
    if (recv.name == "$poolError") return expr(*m.object) + ".asError()->" + key;
    return expr(*m.object) + "." + key;
}

std::string Generator::poolOptions(const Expr& arg, bool resize) {
    std::string init;
    std::optional<double> minimum, maximum;
    auto read = [&](auto&& self, const Expr& obj, bool size) -> void {
        if (obj.kind != NodeKind::ObjectLiteral) {
            reportWorkerCode(obj, "CP3960", "supply a WorkerPool options object literal");
            return;
        }
        std::set<std::string> seen;
        for (const auto& p : static_cast<const ObjectLiteral&>(obj).properties) {
            if (!p || !p->key) continue;
            const auto& k = *p->key;
            const std::string key = k.kind == NodeKind::Identifier
                ? static_cast<const Identifier&>(k).name
                : k.kind == NodeKind::StringLiteral ? static_cast<const StringLiteral&>(k).value : "";
            const Expr& value = p->value ? *p->value : k;
            if (p->computed || !seen.insert(key).second) {
                reportWorkerCode(k, "CP3960", "use distinct static WorkerPool option names");
                continue;
            }
            if (!size && key == "size") {
                self(self, value, true);
            } else if (!size && key == "strategy") {
                const std::string name = value.kind == NodeKind::StringLiteral
                    ? static_cast<const StringLiteral&>(value).value : "";
                if (name != "least-loaded" && name != "round-robin")
                    reportWorkerCode(value, "CP3960",
                        "WorkerPool strategy must be 'least-loaded' or 'round-robin'");
                init += name == "round-robin" ? " options.roundRobin = true;" : "";
            } else if (!size && key == "autoRestart") {
                if (value.kind == NodeKind::NumberLiteral || value.kind == NodeKind::StringLiteral)
                    reportWorkerCode(value, "CP3960", "autoRestart expects true or false");
                init += " options.autoRestart = " + expr(value) + ";";
            } else if (size && (key == "min" || key == "max" ||
                                key == "idleTimeout" || key == "shrinkBy")) {
                if (value.kind == NodeKind::NumberLiteral) {
                    const double n = static_cast<const NumberLiteral&>(value).value;
                    if (!std::isfinite(n) || n < 0 || (key != "min" && n == 0) ||
                        (key != "idleTimeout" && (std::floor(n) != n || n > UINT32_MAX)))
                        reportWorkerCode(value, "CP3960", key == "idleTimeout"
                            ? "idleTimeout must be positive, in milliseconds"
                            : key + " must be a " + (key == "min" ? "nonnegative" : "positive") +
                              " integer worker count");
                    if (key == "min") minimum = n;
                    if (key == "max") maximum = n;
                    if ((key == "min" || key == "max") && minimum && maximum && *minimum > *maximum)
                        reportWorkerCode(value, "CP3960",
                            "size.min exceeds size.max. Set min to the number of workers to keep warm and max to at least that many");
                } else if (value.kind == NodeKind::StringLiteral || value.kind == NodeKind::BoolLiteral) {
                    reportWorkerCode(value, "CP3960", key + " expects a number");
                }
                init += " options." + key + " = " + expr(value) + ";";
            } else reportWorkerCode(k, "CP3960", size ?
                "WorkerPool size accepts min, max, idleTimeout and shrinkBy" :
                "WorkerPool options accept size, strategy and autoRestart");
        }
    };
    read(read, arg, resize);
    return "([&](){ ::cp3::runtime::PoolOptions options;" + init + " return options; }())";
}

std::string Generator::emitPoolNew(const NewExpr& n, const WorkerSite& site) {
    needsWorker_ = needsEventLoop_ = true;
    const auto ns = site.inlineSite ? namesp_ : suggestNamespace(site.moduleName);
    const auto target = site.inlineSite ? "cp3_inline_worker_" + std::to_string(workerInlineIndex(n.nodeId))
                                        : "::" + ns + "::cp3_default";
    std::string args;
    for (const Type* t : {&site.in, &site.out, &site.request, &site.response, &site.closeResult}) {
        const auto cpp = workerPayloadText(*t, ns);
        if (cpp.empty()) {
            reportWorkerCode(n, "CP3961", "WorkerPool payloads must be transferable values");
            return "0.0";
        }
        if (!args.empty()) args += ", ";
        args += cpp;
    }
    const auto options = n.arguments.size() == 2 ? poolOptions(*n.arguments[1], false)
                                                : "::cp3::runtime::PoolOptions{}";
    return "::cp3::runtime::makePool<" + args + ">(&" + target + ", " + options + ")";
}

std::string Generator::poolCallback(const ArrowFunction& arrow, const Type& param,
                                    const Type& result, const std::string& cpp,
                                    const std::string& owner) {
    ++nestingDepth_;
    pushScope();
    const auto savedFrame = currentFrameId_;
    const auto savedReturn = currentReturn_;
    const auto savedType = currentReturnType_;
    const auto savedAsync = inAsyncBody_;
    currentFrameId_ = arrow.nodeId;
    currentReturn_ = workerPayloadText(result, owner);
    currentReturnType_ = result;
    inAsyncBody_ = arrow.isAsync;
    std::string body;
    std::string name = "cp3_event";
    if (!arrow.params.empty() && arrow.params[0]) {
        const auto& first = *arrow.params[0];
        if (first.name && first.name->kind == NodeKind::Identifier) {
            const auto& raw = static_cast<const Identifier&>(*first.name).name;
            name = mapIdent(raw);
            declare(raw, param);
        } else workerListenerPattern(first, param, name, body);
    }
    const auto sig = cpp.empty() ? "" : cpp + " " + name;
    const auto ret = arrow.isAsync ?
        "::cp3::runtime::Promise<" + currentReturn_ + ">" : currentReturn_;
    if (arrow.body && arrow.expressionBody) {
        if (!result.isVoid()) body += arrow.isAsync ? "co_return " : "return ";
        const Expr& expression = *static_cast<const Expr*>(arrow.body.get());
        body += (expression.kind == NodeKind::ObjectLiteral && result.kind == TypeKind::Object
                    ? objectLiteralForType(static_cast<const ObjectLiteral&>(expression), result)
                    : expr(expression)) + ";\n";
    } else if (arrow.body) stmt(*static_cast<const Stmt*>(arrow.body.get()), body, 1);
    if (arrow.isAsync && result.isVoid()) body += "co_return;\n";
    if (!result.isVoid()) body += "throw ::cp3::runtime::pool_detail::error(\"Pool handler did not return a result\");\n";
    currentFrameId_ = savedFrame;
    currentReturn_ = savedReturn;
    currentReturnType_ = savedType;
    inAsyncBody_ = savedAsync;
    popScope();
    --nestingDepth_;
    return "[=](" + sig + ") mutable -> " + ret + " {\n" + body + "}";
}

std::string Generator::emitPoolCall(const CallExpr& c, const MemberExpr& m, const Type& recv) {
    const auto& method = m.property;
    const auto ns = channelOwnerNS(recv);
    const bool worker = recv.name == "$poolThread";
    const auto object = expr(*m.object) + (worker ? "." : "->");
    const auto count = c.arguments.size();
    const auto fail = [&](const std::string& msg) {
        reportWorkerCode(c, "CP3962", msg);
        return std::string("0.0");
    };
    if (recv.parts.size() != 6)
        return fail("Cannot resolve the pool protocol. Use a WorkerPool with a typed PoolThread entry.");
    if (worker && (method == "onTask" || method == "onClose" || method == "on")) {
        if (count != 1 || c.arguments[0]->kind != NodeKind::ArrowFunction)
            return fail("PoolThread." + method + " takes one inline callback");
        const auto& arrow = static_cast<const ArrowFunction&>(*c.arguments[0]);
        const Type input = method == "onClose" ? Type::voidType() :
                           method == "onTask" ? recv.parts[3] : recv.parts[0];
        const Type output = method == "onClose" ? recv.parts[5] :
                            method == "onTask" ? recv.parts[4] : Type::voidType();
        if (method == "on" && input.isVoid())
            return fail("declare broadcast on the pool protocol to handle broadcasts");
        if (arrow.params.size() > (input.isVoid() ? 0u : 1u))
            return fail("too many parameters in PoolThread." + method);
        return object + method + "(" + poolCallback(arrow, input, output,
            input.isVoid() ? "" : workerPayloadText(input,ns), ns) + ")";
    }
    if (!worker && method == "on") {
        if (count != 2 || c.arguments[0]->kind != NodeKind::StringLiteral ||
            c.arguments[1]->kind != NodeKind::ArrowFunction)
            return fail("pool.on needs a literal event name and an inline callback");
        const auto& name = static_cast<const StringLiteral&>(*c.arguments[0]).value;
        if (name != "message" && name != "error" && name != "exit" && name != "restart")
            return fail("pool.on accepts message, error, exit or restart");
        if (name == "message" && recv.parts[1].isVoid())
            return fail("declare event in the pool protocol to listen for messages");
        const auto& arrow = static_cast<const ArrowFunction&>(*c.arguments[1]);
        if (arrow.params.size() > 1 || arrow.isAsync)
            return fail("pool.on expects a synchronous listener with at most one event parameter");
        Type event = recv;
        event.name = "$poolEvent:" + name;
        const auto cpp = "::cp3::runtime::pool_detail::Event<" + workerPayloadText(recv.parts[1], ns) +
                         ", " + workerPayloadText(recv.parts[5], ns) + ">";
        return object + "on(\"" + name + "\", " +
               poolCallback(arrow,event,Type::voidType(),cpp,ns) + ")";
    }
    if ((worker && method == "emit") || (!worker && (method == "run" || method == "broadcast"))) {
        const Type& t = recv.parts[worker ? 1 : method == "run" ? 3 : 0];
        if (count != 1 || t.isVoid()) return fail(method + " needs one declared payload");
        const Expr& arg = *c.arguments.front();
        auto actual = workerSendArgumentType(arg);
        if (!actual || !workerPayloadAccepts(t,*actual,ns)) {
            reportWorkerCode(arg, "CP3961", method + " payload does not match the pool protocol");
            return "0.0";
        }
        auto text = arg.kind == NodeKind::ObjectLiteral && t.kind == TypeKind::Object
            ? objectLiteralForType(static_cast<const ObjectLiteral&>(arg), t)
            : workerPayloadConversion(t,workerPayloadText(t,ns),*actual,expr(arg));
        return object + method + "(" + text + ")";
    }
    if (worker) return fail("PoolThread supports on, onTask, onClose and emit");
    if (count == 0 && (method == "close" || method == "terminate" ||
                       method == "initialize" || method == "whenIdle"))
        return object + method + "()";
    if (method == "resize" && count == 1)
        return object + "resize(" + poolOptions(*c.arguments[0],true) + ")";
    if (method == "warm" && count == 1)
        return object + "warm(" + expr(*c.arguments[0]) + ")";
    return fail("use initialize(), warm(count), resize(size), run(task), broadcast(data), whenIdle(), on(event, handler), close() or terminate() on WorkerPool");
}
} // namespace cp3

