// =============================================================================
// src/std/network/webserver/settings/codegen.cpp - webserver settings + view
// engine call/read/write lowering.
//
// OWNERSHIP: the std/network/webserver/settings family
// (src/std/network/webserver/settings/**). Lowers the documented receivers
// onto cp3::runtime::webserver (cp3/std/network/webserver/settings.hpp):
//
//   app.enable/disable/enabled/set/get/engine/render
//   app.locals.<k> / app.locals["k"]   (read + write)
//   res.locals.<k> / res.locals["k"]   (read + write)
//   res.render(view, options?)          req.protocol
//
// The hooks are called from the shared dispatch units (WIRING.md): the
// member-call hook runs BEFORE the network hook (so `res.render` is not
// emitted as a network member call), the member-read hook runs before the
// network read hook, and the two assignment hooks run before the model /
// family write paths. The four helpers below (`webserverSettingValueText`,
// `webserverRenderOptionsText`, `webserverSettingsArg`, `webserverSettingsArgs`)
// are declared next to the hook declarations in generator.h (WIRING.md
// step 5).
// =============================================================================
#include "detail/generator/generator.h"

#include <string>
#include <vector>

#include "detail/generator/cpp_writer.h"
#include "detail/generator/mangle.h"
#include "detail/generator/type_map.h"
#include "cp3/diag/diagnostic_codes.hpp"

namespace cp3 {

using namespace detail;

namespace {

constexpr const char* kwebserverApp = "$webserver:webserverApp";
constexpr const char* kwebserverLocals = "$webserver:Locals";
constexpr const char* kHttpRequest = "$network:HttpRequest";
constexpr const char* kHttpResponse = "$network:HttpResponse";
// Unification receivers: `createServer()` and the `webserver()` factory app
// (whose settings calls route to its owned HttpServer via `.server()`).
constexpr const char* kHttpServer = "$network:HttpServer";
constexpr const char* kNetworkwebserverApp = "$network:webserverApp";
constexpr const char* kwebserverNs = "::cp3::runtime::webserver::";

}  // namespace

// The C++ spelling of one `app.set` / locals value: the `SettingValue`
// carrier (string | number | boolean | null | string[]). A string-array
// literal becomes a `std::vector<std::string>`; anything else is a type
// error at the use site, not a silent stringification.
std::string Generator::webserverSettingValueText(const Expr& value) {
    if (value.kind == NodeKind::UndefinedLiteral) {
        return std::string(kwebserverNs) + "SettingValue()";
    }
    if (value.kind == NodeKind::ArrayLiteral) {
        const auto& literal = static_cast<const ArrayLiteral&>(value);
        std::vector<std::string> items;
        for (const auto& elementPtr : literal.elements) {
            const Expr* element = elementPtr.get();
            if (element == nullptr ||
                element->kind == NodeKind::SpreadElement) {
                reportTypeError(
                    value,
                    "type mismatch: a setting string list cannot contain a "
                    "spread element");
                return "0.0";
            }
            items.push_back(expr(*element));
        }
        return std::string(kwebserverNs) +
               "SettingValue(std::vector<std::string>{" +
               joinStrings(items, ", ") + "})";
    }
    return std::string(kwebserverNs) + "SettingValue(" + expr(value) + ")";
}

// The `Locals` value of a `res.render` / `app.render` options argument.
// An object literal becomes a bag built entry by entry (later keys win,
// like a JS object); a value of a plain object shape (a `const opts = {...}`
// binding) contributes its fields; a `Locals` value passes through;
// anything else is a type error. "" when there is no options argument.
std::string Generator::webserverRenderOptionsText(const CallExpr& call) {
    if (call.arguments.size() < 2 || !call.arguments[1]) {
        return std::string(kwebserverNs) + "Locals()";
    }
    const Expr& options = *call.arguments[1];
    if (effectiveType(options).name == kwebserverLocals) {
        return expr(options);
    }
    std::string sets;
    std::string recv;
    if (options.kind == NodeKind::ObjectLiteral) {
        const auto& literal = static_cast<const ObjectLiteral&>(options);
        for (const auto& propertyPtr : literal.properties) {
            const ObjectProperty* property = propertyPtr.get();
            if (property == nullptr || !property->value) continue;
            if (property->isMethod || !property->key) {
                reportTypeError(
                    options,
                    "type mismatch: res.render options cannot contain a "
                    "method");
                return "0.0";
            }
            if (property->value->kind == NodeKind::SpreadElement) {
                reportTypeError(
                    options,
                    "type mismatch: res.render options cannot contain a "
                    "spread element");
                return "0.0";
            }
            std::string key;
            if (property->computed) {
                key = expr(*property->key);
            } else if (property->key->kind == NodeKind::Identifier) {
                key = cppStringLiteral(
                    static_cast<const Identifier&>(*property->key).name);
            } else if (property->key->kind == NodeKind::StringLiteral) {
                key = cppStringLiteral(
                    static_cast<const StringLiteral&>(*property->key).value);
            } else {
                reportTypeError(
                    options,
                    "type mismatch: res.render options keys must be names "
                    "or strings");
                return "0.0";
            }
            sets += " cp3_options.set(" + key + ", " +
                    webserverSettingValueText(*property->value) + ");";
        }
    } else {
        // A plain object-shape value (`const opts = { title: "x" }`): its
        // primitive fields become the entries.
        Type object;
        bool optional = false;
        if (!objectReceiver(effectiveType(options), object, optional) ||
            optional) {
            reportTypeError(
                options,
                "type mismatch: res.render options must be an object "
                "literal");
            return "0.0";
        }
        std::string structName;
        std::vector<ObjectField> fields;
        if (!objectShapeOf(object, structName, fields)) {
            reportTypeError(
                options,
                "type mismatch: res.render options must be an object "
                "literal");
            return "0.0";
        }
        recv = expr(options);
        for (const ObjectField& field : fields) {
            const CppInfo info = classify(field.type);
            if (!info.representable ||
                (info.shape != Shape::String && info.shape != Shape::Number &&
                 info.shape != Shape::Bool)) {
                reportTypeError(
                    options,
                    "type mismatch: res.render options field '" + field.name +
                        "' is not a string, number, or boolean");
                return "0.0";
            }
            sets += " cp3_options.set(" + cppStringLiteral(field.name) +
                    ", " + std::string(kwebserverNs) + "SettingValue((" + recv +
                    ")->" + mapIdent(field.name) + "));";
        }
    }
    return "([&]{ " + std::string(kwebserverNs) + "Locals cp3_options;" + sets +
           " return cp3_options; }())";
}

/// One argument of an webserver settings call; an arrow (the `app.engine`
/// handler) becomes a lambda with the runtime callback's parameter types.
std::string Generator::webserverSettingsArg(const CallExpr& call,
                                          std::size_t index) {
    const Expr& arg = *call.arguments[index];
    if (arg.kind != NodeKind::ArrowFunction) return expr(arg);
    const auto& arrow = static_cast<const ArrowFunction&>(arg);
    // Declare the handler parameters in an outer scope (the networkArg
    // pattern): the options parameter carries the Locals marker so
    // `options.getOr(key)` in the body resolves to the locals lowering
    // even when sema left the parameter ambient.
    pushScope();
    const Type paramTypes[2] = {Type::string(),
                                Type(TypeKind::Object, kwebserverLocals)};
    for (std::size_t i = 0; i < arrow.params.size() && i < 2; ++i) {
        const Parameter* p = arrow.params[i].get();
        if (!p || !p->name || p->name->kind != NodeKind::Identifier) continue;
        declare(static_cast<const Identifier&>(*p->name).name, paramTypes[i]);
    }
    std::string text = emitArrow(
        arrow,
        {std::string("std::string"),
         std::string("const ::cp3::runtime::webserver::Locals&")});
    popScope();
    return text;
}

std::string Generator::webserverSettingsArgs(const CallExpr& call) {
    std::string args;
    for (std::size_t i = 0; i < call.arguments.size(); ++i) {
        if (!call.arguments[i]) continue;
        if (!args.empty()) args += ", ";
        args += webserverSettingsArg(call, i);
    }
    return args;
}

std::string Generator::emitwebserverSettingsMemberCall(const CallExpr& c,
                                                      const MemberExpr& m) {
    if (!m.object) return std::string();
    const Type receiver = effectiveType(*m.object);

    // Unification: createServer() apps and webserver() apps speak the same
    // settings dialect (the webserver() app forwards to its HttpServer).
    if (receiver.name == kHttpServer ||
        receiver.name == kNetworkwebserverApp) {
        const bool isServer = receiver.name == kHttpServer;
        const std::string recv =
            isServer ? "(" + expr(*m.object) + ")"
                     : "(" + expr(*m.object) + ").server()";
        if (m.property == "get" && c.arguments.size() == 1 &&
            c.arguments[0] &&
            c.arguments[0]->kind != NodeKind::SpreadElement) {
            needswebserverSettings_ = true;
            // The routing keys keep their pinned boolean read; everything
            // else is the settings table read.
            if (isServer && c.arguments[0]->kind == NodeKind::StringLiteral) {
                const std::string key =
                    static_cast<StringLiteral&>(*c.arguments[0]).value;
                if (key == "case sensitive routing" || key == "strict routing") {
                    return recv + ".getRoutingSetting(" +
                           expr(*c.arguments[0]) + ")";
                }
            }
            return recv + ".getSetting(" + expr(*c.arguments[0]) + ")";
        }
        if (m.property == "set" && c.arguments.size() == 2 &&
            c.arguments[0] && c.arguments[1]) {
            needswebserverSettings_ = true;
            // Preserve the cookie-secret spelling on bare servers.
            if (isServer && c.arguments[0]->kind == NodeKind::StringLiteral &&
                static_cast<StringLiteral&>(
                    *c.arguments[0])
                    .value == "secret") {
                return "(::cp3::runtime::network::webserver::setCookieSecret(" +
                       expr(*c.arguments[1]) + "), " + recv + ")";
            }
            if (c.arguments[1]->kind == NodeKind::ArrowFunction) {
                reportTypeError(
                    *c.arguments[1],
                    "type mismatch: function-valued settings are not "
                    "supported (the webserver \"trust proxy\" function form "
                    "is unsupported; use a boolean, hop count, named range "
                    "or CIDR list)");
                return "0.0";
            }
            return recv + ".setSetting(" + expr(*c.arguments[0]) + ", " +
                   webserverSettingValueText(*c.arguments[1]) + ")";
        }
        if (m.property == "enable" || m.property == "disable" ||
            m.property == "enabled") {
            needswebserverSettings_ = true;
            return recv + "." + m.property + "(" + webserverSettingsArgs(c) +
                   ")";
        }
        if (m.property == "engine" && c.arguments.size() == 2 &&
            c.arguments[0] && c.arguments[1]) {
            needswebserverSettings_ = true;
            return recv + ".setEngine(" + webserverSettingsArg(c, 0) + ", " +
                   webserverSettingsArg(c, 1) + ")";
        }
        if (m.property == "render" && !c.arguments.empty() &&
            c.arguments[0]) {
            needswebserverSettings_ = true;
            return recv + ".renderToString(" + expr(*c.arguments[0]) +
                   ", " + webserverRenderOptionsText(c) + ")";
        }
        return std::string();
    }

    if (receiver.name == kwebserverApp) {
        needswebserverSettings_ = true;
        const std::string recv = expr(*m.object);
        if (m.property == "get") {
            if (c.arguments.size() != 1 || !c.arguments[0]) {
                reportCodegenError(
                    c, diagcode::kArityMismatch,
                    "arity mismatch: app.get(name) takes exactly one argument");
                return "0.0";
            }
            return "(" + recv + ").getSetting(" + expr(*c.arguments[0]) + ")";
        }
        if (m.property == "set") {
            if (c.arguments.size() != 2 || !c.arguments[0] ||
                !c.arguments[1]) {
                reportCodegenError(
                    c, diagcode::kArityMismatch,
                    "arity mismatch: app.set(name, value) takes exactly two "
                    "arguments");
                return "0.0";
            }
            return "(" + recv + ").setSetting(" + expr(*c.arguments[0]) +
                   ", " + webserverSettingValueText(*c.arguments[1]) + ")";
        }
        if (m.property == "enable" || m.property == "disable" ||
            m.property == "enabled") {
            return "(" + recv + ")." + m.property + "(" +
                   webserverSettingsArgs(c) + ")";
        }
        if (m.property == "engine") {
            if (c.arguments.size() != 2 || !c.arguments[0] ||
                !c.arguments[1]) {
                reportCodegenError(
                    c, diagcode::kArityMismatch,
                    "arity mismatch: app.engine(ext, handler) takes exactly "
                    "two arguments");
                return "0.0";
            }
            return "(" + recv + ").setEngine(" + webserverSettingsArg(c, 0) +
                   ", " + webserverSettingsArg(c, 1) + ")";
        }
        if (m.property == "render") {
            if (c.arguments.empty() || !c.arguments[0]) {
                reportCodegenError(
                    c, diagcode::kArityMismatch,
                    "arity mismatch: app.render(view, options?) needs a view");
                return "0.0";
            }
            return "(" + recv + ").renderToString(" +
                   expr(*c.arguments[0]) + ", " +
                   webserverRenderOptionsText(c) + ")";
        }
        return std::string();
    }

    if (receiver.name == kHttpResponse && m.property == "render") {
        needswebserverSettings_ = true;
        const std::string recv = expr(*m.object);
        if (c.arguments.empty() || !c.arguments[0]) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                "arity mismatch: res.render(view, options?) needs a view");
            return "0.0";
        }
        return std::string(kwebserverNs) + "renderResponse(" + recv + ", " +
               expr(*c.arguments[0]) + ", " + webserverRenderOptionsText(c) +
               ")";
    }

    if (receiver.name == kwebserverLocals) {
        needswebserverSettings_ = true;
        const std::string recv = expr(*m.object);
        if (m.property == "get" || m.property == "getOr") {
            return "(" + recv + ").getOr(" + webserverSettingsArgs(c) + ")";
        }
        if (m.property == "set") {
            if (c.arguments.size() != 2 || !c.arguments[0] ||
                !c.arguments[1]) {
                reportCodegenError(
                    c, diagcode::kArityMismatch,
                    "arity mismatch: locals.set(name, value) takes exactly "
                    "two arguments");
                return "0.0";
            }
            return "(" + recv + ").set(" + expr(*c.arguments[0]) + ", " +
                   webserverSettingValueText(*c.arguments[1]) + ")";
        }
        if (m.property == "has") {
            return "(" + recv + ").has(" + webserverSettingsArgs(c) + ")";
        }
        return std::string();
    }

    return std::string();
}

std::string Generator::emitwebserverSettingsMemberRead(const MemberExpr& m) {
    if (!m.object) return std::string();
    const Type receiver = effectiveType(*m.object);

    if (receiver.name == kwebserverApp) {
        if (m.property == "locals" || m.property == "settings") {
            needswebserverSettings_ = true;
            return "(" + expr(*m.object) + ")." + m.property;
        }
        return std::string();
    }
    if (receiver.name == kHttpServer ||
        receiver.name == kNetworkwebserverApp) {
        needswebserverSettings_ = true;
        const std::string recv =
            receiver.name == kHttpServer
                ? "(" + expr(*m.object) + ")"
                : "(" + expr(*m.object) + ").server()";
        if (m.property == "locals") return recv + ".settingsLocals()";
        if (m.property == "settings") return recv + ".settingsTable()";
        return std::string();
    }
    if (receiver.name == kHttpResponse && m.property == "locals") {
        needswebserverSettings_ = true;
        return std::string(kwebserverNs) + "resLocalsFor(" + expr(*m.object) +
               ")";
    }
    if (receiver.name == kHttpRequest && m.property == "protocol") {
        // The `protocol` field is maintained by the server dispatch
        // (runtime_server.cpp resolves trust-proxy before storing it), so a
        // plain HttpServer reads it directly; `applyTrustProxy` refreshes it
        // for webserver-app requests as well. (Reading the webserver slot
        // via `requestProtocol` here crashed on plain dispatch: the slot
        // header lookup iterates the header map.)
        needswebserverSettings_ = true;
        return "(" + expr(*m.object) + ").protocol";
    }
    if (receiver.name == kwebserverLocals) {
        // `app.locals.title` / `res.locals.title`: a missing key reads as
        // null (Locals::getOr), never throws.
        needswebserverSettings_ = true;
        return "(" + expr(*m.object) + ").getOr(" +
               cppStringLiteral(m.property) + ")";
    }
    return std::string();
}

std::string Generator::emitwebserverLocalsIndexRead(const IndexExpr& ix) {
    if (!ix.object || !ix.index) return std::string();
    if (effectiveType(*ix.object).name != kwebserverLocals) {
        return std::string();
    }
    needswebserverSettings_ = true;
    return "(" + expr(*ix.object) + ").getOr(" + expr(*ix.index) + ")";
}

std::string Generator::emitwebserverLocalsAssign(const AssignmentExpr& a,
                                               const MemberExpr& m) {
    if (!m.object || !a.value) return std::string();
    // `res.statusMessage = "..."` (Express completion): the writable
    // reason-phrase field on the response object.
    if (effectiveType(*m.object).name == kHttpResponse &&
        m.property == "statusMessage") {
        needsNetwork_ = true;
        if (a.op != AssignOp::Assign) {
            reportCodegenError(
                a, diagcode::kInvalidAssignmentTarget,
                "invalid assignment target: `statusMessage` only supports "
                "plain assignment");
            return "0.0";
        }
        return "(" + expr(*m.object) + ").statusMessage = " + expr(*a.value);
    }
    if (effectiveType(*m.object).name != kwebserverLocals) return std::string();
    if (a.op != AssignOp::Assign) {
        reportCodegenError(
            a, diagcode::kInvalidAssignmentTarget,
            "invalid assignment target: a locals entry only supports plain "
            "assignment (read, modify, then assign instead)");
        return "0.0";
    }
    needswebserverSettings_ = true;
    return "(" + expr(*m.object) + ").set(" + cppStringLiteral(m.property) +
           ", " + webserverSettingValueText(*a.value) + ")";
}

std::string Generator::emitwebserverLocalsIndexWrite(const AssignmentExpr& a) {
    if (a.target->kind != NodeKind::IndexExpr || !a.value) {
        return std::string();
    }
    const auto& ix = static_cast<const IndexExpr&>(*a.target);
    if (!ix.object || !ix.index) return std::string();
    if (effectiveType(*ix.object).name != kwebserverLocals) return std::string();
    if (a.op != AssignOp::Assign) {
        reportCodegenError(
            a, diagcode::kInvalidAssignmentTarget,
            "invalid assignment target: a locals entry only supports plain "
            "assignment (read, modify, then assign instead)");
        return "0.0";
    }
    needswebserverSettings_ = true;
    return "(" + expr(*ix.object) + ").set(" + expr(*ix.index) + ", " +
           webserverSettingValueText(*a.value) + ")";
}

}  // namespace cp3
