// =============================================================================
// src/std/network/codegen.cpp - `std/network` lowering.
//
// OWNERSHIP: the std/network family (src/std/network/**). The namespace dispatch
// row lives in emit/std/common.cpp (emitBuiltinCall / emitBuiltinMember); the
// named-import hooks live where bare calls and `new` are lowered
// (emit/call.cpp, emit/expr.cpp). Everything lowers onto cp3/std/network.hpp:
//
//   fetch(url[, init])       -> ::cp3::runtime::network::fetch(url[, FetchInit])
//                              (`init` is an options object literal, an options
//                              object in a binding, or `undefined`/`null` for
//                              "no options")
//   createServer()           -> ::cp3::runtime::network::HttpServer()
//   new WebSocket(url)       -> ::cp3::runtime::network::WebSocket(url)
//   new WebSocketServer(o)   -> ::cp3::runtime::network::WebSocketServer(port[, path])
//   every other documented member (app.get/post/use/listen, ws.on/send/close,
//   wss.on/close, res.status/text/json/send/write/end, res.status/ok/statusText,
//   req.method/path/params/query/headers, res.headers/arrayBuffer)
//   becomes the plain C++ member call/read.
//   `app.delete(...)` maps to the runtime `del` member (`delete` is a C++
//   keyword), `res.json<T>()` carries its explicit T through (a registered
//   interface T through the json record tables), `res.json({ ... })` through
//   the json dynamic value tree, the Map-shaped fields (`res.headers`,
//   `req.params/query/headers`) delegate their member calls to the collections
//   lowering (exprTypeHints_), and a middleware body calling `next()` lowers to
//   the runtime continuation call.
//
// The member call/read surface (argument typing, the Map-shaped field reads,
// the json dispatch and the known read list) lives in the sibling
// codegen_methods.cpp; this unit owns receiver recognition plus the
// construction/entry lowering.
//
// SEAMS (blocked on an in-flight or unlanded family; each is marked where it
// fires): req.body -> the fs ReadStream (fs) and a streaming request pipeline.
// Async HTTP handlers are lowered here as coroutine lambdas
// (codegen_methods.cpp) and awaited by the server dispatcher.
//
// The fetch-headers ambiguity is closed (D77): RequestInit.headers is the
// documented `Map<string, string>`, so an object literal in that position is a
// type error at the use site, not a skip.
//
// Receivers are recognised by the `$network:` marker names sema publishes
// (src/std/network/sema.cpp). Handler arrows are emitted with declared parameter types
// (`contextParams`), because the sema side keeps callback parameters permissive.
// Each path sets needsNetwork_ (the include) and needsEventLoop_ (handlers run
// on the runtime loop, so `main` must drive it even without an `await`).
// =============================================================================
#include "detail/generator/generator.h"

#include <charconv>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "detail/generator/cpp_writer.h"
#include "detail/generator/mangle.h"
#include "detail/generator/type_map.h"
#include "cp3/diag/diagnostic_codes.hpp"

namespace cp3 {

using namespace detail;

namespace {

constexpr const char* kFetchResponse = "$network:FetchResponse";
constexpr const char* kHttpRequest = "$network:HttpRequest";
constexpr const char* kHttpResponse = "$network:HttpResponse";
constexpr const char* kHttpServer = "$network:HttpServer";
constexpr const char* kWebSocket = "$network:WebSocket";
constexpr const char* kWebSocketServer = "$network:WebSocketServer";
constexpr const char* kTlsOptions = "$network:TlsOptions";
constexpr const char* kHeaders = "$network:Headers";  // Ledger L (appended)
constexpr const char* kRequest = "$network:Request";
constexpr const char* kResponse = "$network:Response";
constexpr const char* kFormData = "$network:FormData";
constexpr const char* kAbortSignal = "$network:AbortSignal";
constexpr const char* kRouter = "$network:Router";        // Router agent
constexpr const char* kRoute = "$network:Route";          // Router agent
constexpr const char* kRouteChain = "$network:RouteChain";  // Routing agent
constexpr const char* kwebserverApp = "$network:webserverApp";  // Routing agent
constexpr const char* kHttpError = "$network:HttpError";  // Errors agent
// Raw-socket families (src/std/network/{tcp,udp,tls}).
constexpr const char* kTcpSocket = "$network:TcpSocket";
constexpr const char* kTcpServer = "$network:TcpServer";
constexpr const char* kUdpSocket = "$network:UdpSocket";
constexpr const char* kUdpRemoteInfo = "$network:UdpRemoteInfo";
constexpr const char* kTlsSocket = "$network:TlsSocket";
constexpr const char* kTlsServer = "$network:TlsServer";

constexpr const char* kRuntimeNs = "::cp3::runtime::network::";
constexpr const char* kTcpNs = "::cp3::runtime::network::tcp::";
constexpr const char* kTlsNs = "::cp3::runtime::network::tls::";

/// The marker type a middleware's `next` parameter carries in the temporary
/// handler scope below: the `$network:` prefix matches the sema markers, so a
/// body call to `next()` is recognised as the runtime continuation and lowers
/// to the plain `next()` member call (`Next::operator()`).
constexpr const char* kNextMarker = "$network:Next";

/// The literal property name of an object-literal entry ("" when computed).
std::string objectKey(const ObjectProperty& p) {
    if (p.computed || !p.key) return std::string();
    if (p.key->kind == NodeKind::Identifier) {
        return static_cast<const Identifier&>(*p.key).name;
    }
    if (p.key->kind == NodeKind::StringLiteral) {
        return static_cast<const StringLiteral&>(*p.key).value;
    }
    if (p.key->kind == NodeKind::NumberLiteral) {
        return static_cast<const NumberLiteral&>(*p.key).raw;
    }
    return std::string();
}

/// Ledger L (appended): `new Headers/Request/Response/FormData/AbortSignal`
/// construction text, shared by emitNetworkNew and bare-call lowering.
std::string networkClassText(const std::string& name, const ExprList& args,
                             const std::function<std::string(const Expr&)>& emit,
                             const std::function<std::string(const Expr&)>& typeName) {
    const std::string ns = kRuntimeNs;
    if (name == "Headers") {
        if (args.empty() || !args.front()) return ns + "Headers()";
        const Expr& a = *args.front();
        if (a.kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(a);
            std::string pairs;
            for (const auto& p : lit.properties) {
                if (!p || !p->value) continue;
                if (!pairs.empty()) pairs += ", ";
                pairs += "{\"\"" + objectKey(*p) + "\", " + emit(*p->value) + "}";
            }
            return ns + "Headers(std::vector<std::pair<std::string, std::string>>{" + pairs + "})";
        }
        return ns + "Headers(" + emit(a) + ")";
    }
    if (name == "FormData" || name == "AbortSignal") return ns + name + "()";
    if (name == "Request") {
        if (args.empty() || !args.front()) return ns + "Request()";
        std::string text = ns + "Request(" + emit(*args.front());
        if (args.size() >= 2 && args[1] && args[1]->kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(*args[1]);
            std::string init = ns + "RequestInit{";
            std::string method, body, headers, signal, form;
            bool hasBody = false;
            bool headersIsObj = false;
            for (const auto& p : lit.properties) {
                if (!p || !p->value) continue;
                const std::string key = objectKey(*p);
                if (key == "method") method = emit(*p->value);
                else if (key == "body") {
                    if (typeName(*p->value) == kFormData) form = emit(*p->value);
                    else { body = emit(*p->value); hasBody = true; }
                } else if (key == "headers") {
                    if (typeName(*p->value) == kHeaders) { headers = emit(*p->value); headersIsObj = true; }
                    else headers = emit(*p->value);
                } else if (key == "signal") signal = "std::make_shared<" + ns + "AbortSignal>(" + emit(*p->value) + ")";
            }
            init += (method.empty() ? "std::string(\"GET\")" : method) + ", " + body + ", " +
                    (hasBody ? "true" : "false") + ", " +
                    ((headers.empty() || headersIsObj) ? ns + "StringMap()" : headers) + ", " +
                    (headersIsObj ? "std::make_shared<" + ns + "Headers>(" + headers + ")" : "nullptr") + ", ";
            if (!form.empty()) init += "std::make_shared<" + ns + "FormData>(" + form + "), ";
            else init += "nullptr, ";
            if (!signal.empty()) init += signal;
            init += "}";
            text += ", " + init;
        } else if (args.size() >= 2 && args[1]) {
            text += ", " + ns + "RequestInit{}";
        }
        return text + ")";
    }
    if (name == "Response") {
        if (args.empty() || !args.front()) return ns + "Response()";
        std::string text = ns + "Response(" + emit(*args.front());
        if (args.size() >= 2 && args[1] && args[1]->kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(*args[1]);
            std::string status = "200.0", headers = ns + "Headers()";
            for (const auto& p : lit.properties) {
                if (!p || !p->value) continue;
                const std::string key = objectKey(*p);
                if (key == "status") status = emit(*p->value);
                else if (key == "headers") {
                    if (typeName(*p->value) == kHeaders) headers = emit(*p->value);
                    else headers = ns + "Headers(" + emit(*p->value) + ")";
                }
            }
            text += ", " + status + ", " + headers;
        }
        return text + ")";
    }
    return std::string();
}

}  // namespace

bool Generator::isNetworkObject(const Expr* e) const {
    if (e == nullptr) return false;
    const std::string& name = effectiveType(*e).name;
    if (name == kFetchResponse || name == kHttpRequest || name == kHttpResponse ||
        name == kHttpServer || name == kWebSocket || name == kWebSocketServer ||
        name == kHeaders || name == kRequest || name == kResponse ||
        name == kFormData || name == kAbortSignal || name == kRouter ||
        name == kRoute || name == kRouteChain || name == kwebserverApp ||
        name == kTcpSocket || name == kTcpServer || name == kUdpSocket ||
        name == kUdpRemoteInfo || name == kTlsSocket || name == kTlsServer) {
        return true;
    }
    // `res.status(404).text(...)` / `res.header(...).send(...)`: the chainable
    // members hand back the same receiver, and sema types the chain permissively
    // (its `res` is an un-annotated handler parameter), so the enclosing member
    // call still belongs to the receiver's table.
    if (e->kind != NodeKind::CallExpr) return false;
    const auto& call = static_cast<const CallExpr&>(*e);
    if (!call.callee || call.callee->kind != NodeKind::MemberExpr) return false;
    const auto& inner = static_cast<const MemberExpr&>(*call.callee);
    if (inner.property != "status" && inner.property != "header" &&
        inner.property != "set" && inner.property != "append" &&
        inner.property != "type" && inner.property != "links" &&
        inner.property != "location" && inner.property != "vary" &&
        inner.property != "attach" && inner.property != "cookie") return false;
    return isNetworkObject(inner.object.get());
}

// =============================================================================
// fetch / createServer
// =============================================================================

/// The RequestInit fields of an options object held in a binding: the
/// generated value struct carries the fields by name, so the FetchInit reads
/// them off the object. "" when a field has a type the runtime cannot carry.
std::string fetchInitFromFields(const std::string& recv,
                                const std::vector<ObjectField>& fields) {
    std::string method = "std::string(\"GET\")";
    std::string body = "std::string()";
    std::string timeout = "0.0";
    bool hasBody = false;
    for (const ObjectField& field : fields) {
        const std::string member = mapIdent(field.name);
        if (field.name == "method") {
            if (field.cpp != "std::string") return std::string();
            method = recv + "->" + member;
        } else if (field.name == "body") {
            if (field.cpp != "std::string") return std::string();
            body = recv + "->" + member;
            hasBody = true;
        } else if (field.name == "timeout") {
            if (field.cpp != "double") return std::string();
            timeout = recv + "->" + member;
        }
    }
    return std::string(kRuntimeNs) + "FetchInit{" + method + ", " + body + ", " +
           (hasBody ? "true" : "false") + ", " + timeout + "}";
}

/// `{ method, body, timeout, headers }` ->
/// `FetchInit{method, body, hasBody, timeoutMs, headers}` (the positional
/// generated-code contract in cp3/std/network.hpp). "" when the options are
/// `undefined` or `null` (the JS "no options" spelling: `fetch(url, undefined)`
/// is `fetch(url)`).
std::string Generator::fetchInitText(const Expr& init) {
    if (init.kind == NodeKind::UndefinedLiteral ||
        init.kind == NodeKind::NullLiteral) {
        return std::string();
    }
    if (init.kind != NodeKind::ObjectLiteral) {
        // An options object in a binding: the fields are read off the shape.
        const Type shape = effectiveType(init);
        std::string structName;
        std::vector<ObjectField> fields;
        if (shape.kind == TypeKind::Object &&
            objectShapeOf(shape, structName, fields)) {
            const std::string text =
                fetchInitFromFields("(" + expr(init) + ")", fields);
            if (!text.empty()) return text;
        }
        reportTypeError(init,
                        "type mismatch: the fetch options must be an object "
                        "literal (a RequestInit)");
        return std::string(kRuntimeNs) + "FetchInit{}";
    }
    const auto& literal = static_cast<const ObjectLiteral&>(init);
    std::string method = "std::string(\"GET\")";
    std::string body = "std::string()";
    std::string timeout = "0.0";
    std::string headers;
    std::string signal;  // Ledger L (appended)
    std::string formBody;
    bool hasBody = false;
    for (const auto& p : literal.properties) {
        if (!p || !p->value) continue;
        const std::string key = objectKey(*p);
        if (key == "method") {
            method = expr(*p->value);
        } else if (key == "body") {
            if (effectiveType(*p->value).name == kFormData) formBody = expr(*p->value);
            else body = expr(*p->value);
            hasBody = true;
        } else if (key == "signal") {
            signal = expr(*p->value);
        } else if (key == "timeout") {
            timeout = expr(*p->value);
        } else if (key == "headers") {
            // RequestInit.headers is `Map<string, string>` (docs 04 §network,
            // D77): the Map expression reaches FetchInit.headers and
            // buildRequest (runtime_fetch.cpp) writes one `Name: value` line
            // per entry. A plain object literal in that position is off the
            // documented surface, so it is a type error at the use site (the
            // lead's D77 ruling: the Map wins, the doc's object-literal
            // example was the doc side of the disagreement).
            if (p->value->kind == NodeKind::ObjectLiteral) {
                reportTypeError(*p->value,
                                "type mismatch: fetch options 'headers' is a "
                                "Map<string, string>, not an object literal");
                continue;
            }
            // Ledger L: a Headers object lowers through its toMap().
            if (effectiveType(*p->value).name == kHeaders) {
                headers = "(" + expr(*p->value) + ").toMap()";
            } else {
                headers = expr(*p->value);
            }
            needsCollections_ = true;
        }
    }
    std::string text = std::string(kRuntimeNs) + "FetchInit{" + method + ", " + body +
                       ", " + (hasBody ? "true" : "false") + ", " + timeout;
    if (!headers.empty()) text += ", " + headers;
    else if (!signal.empty()) text += ", ::cp3::runtime::network::StringMap()";
    if (!signal.empty()) text += ", std::make_shared<::cp3::runtime::network::AbortSignal>(" + signal + ")";
    text += "}";
    if (!formBody.empty()) text = std::string(kRuntimeNs) + "withFormData(" + text + ", " + formBody + ")";
    return text;
}

std::string Generator::emitNetworkFetch(const CallExpr& c, const ExprList& args) {
    needsNetwork_ = true;
    needsEventLoop_ = true;
    if (args.empty() || !args.front()) {
        // `fetch(url, options?)` (docs 04 §network): the URL is required.
        // Sema reports the arity error (src/std/network/sema.cpp); this is the
        // defensive path for a unit that reaches codegen without it.
        reportCodegenError(c, diagcode::kArityMismatch,
                           "fetch(url, options?) takes one or two arguments");
        return "0.0";
    }
    // Ledger L (appended): `fetch(request)`.
    if (effectiveType(*args.front()).name == kRequest) {
        return std::string(kRuntimeNs) + "fetch(" + expr(*args.front()) + ")";
    }
    const std::string url = expr(*args.front());
    if (args.size() < 2 || !args[1]) {
        return std::string(kRuntimeNs) + "fetch(" + url + ")";
    }
    // `fetch(url, undefined)` (and `null`) is `fetch(url)`: the options are
    // optional.
    const std::string init = fetchInitText(*args[1]);
    if (init.empty()) return std::string(kRuntimeNs) + "fetch(" + url + ")";
    return std::string(kRuntimeNs) + "fetch(" + url + ", " + init + ")";
}

/// The named-import call sites: `fetch(...)` / `createServer()`. Returns "" when
/// the identifier is not part of the documented surface.
std::string Generator::emitNetworkIdentifier(const CallExpr& c, const std::string& name) {
    if (name == "tls") {
        // `tls({ cert, key, ca?, passphrase?, minProtocol? })` ->
        // ::cp3::runtime::network::makeTlsOptions(...) (arguments in the fixed
        // order; missing entries are "").
        needsNetwork_ = true;
        std::string cert = "std::string()", key = "std::string()", ca = "std::string()",
                    pass = "std::string()", minp = "std::string()";
        if (c.arguments.size() == 1 && c.arguments.front()) {
            const Expr* arg = c.arguments.front().get();
            if (arg->kind == NodeKind::ObjectLiteral) {
                const auto& lit = static_cast<const ObjectLiteral&>(*arg);
                for (const auto& p : lit.properties) {
                    if (!p || !p->value) continue;
                    const std::string keyName_ = objectKey(*p);
                    const std::string valueText = expr(*p->value);
                    if (keyName_ == "cert") cert = valueText;
                    else if (keyName_ == "key") key = valueText;
                    else if (keyName_ == "ca") ca = valueText;
                    else if (keyName_ == "passphrase") pass = valueText;
                    else if (keyName_ == "minProtocol") minp = valueText;
                }
            }
        }
        return std::string(kRuntimeNs) + "makeTlsOptions(" + cert + ", " + key + ", " +
               ca + ", " + pass + ", " + minp + ")";
    }
    if (name == "fetch") return emitNetworkFetch(c, c.arguments);
    if (name == "lookup") {
        needsNetwork_ = true;
        needsEventLoop_ = true;
        if (c.arguments.empty() || !c.arguments.front()) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "dns.lookup(hostname) takes exactly one argument");
            return "0.0";
        }
        return std::string(kRuntimeNs) + "dnsResolve(" +
               expr(*c.arguments.front()) + ")";
    }
    if (name == "createTcpServer") {
        needsNetwork_ = true;
        needsEventLoop_ = true;
        std::string options = std::string(kTcpNs) + "TcpServerOptions{}";
        if (!c.arguments.empty() && c.arguments.front() &&
            c.arguments.front()->kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(*c.arguments.front());
            std::string inner;
            for (const auto& p : lit.properties) {
                if (!p || !p->value) continue;
                const std::string key = objectKey(*p);
                if (key == "threads" || key == "maxConnections" ||
                    key == "idleTimeout" || key == "maxWriteBuffer") {
                    inner += "o." + key + " = " + expr(*p->value) + "; ";
                } else {
                    reportTypeError(*p->value,
                        "type mismatch: unknown createTcpServer() option '" +
                            key + "'");
                }
            }
            options = "[&] { " + std::string(kTcpNs) + "TcpServerOptions o; " +
                      inner + "return o; }()";
        } else if (!c.arguments.empty() && c.arguments.front()) {
            reportTypeError(*c.arguments.front(),
                "type mismatch: createTcpServer() options must be an object"
                " literal");
        }
        return std::string(kTcpNs) + "createTcpServer(" + options + ")";
    }
    if (name == "connectTcp") {
        needsNetwork_ = true;
        needsEventLoop_ = true;
        if (c.arguments.empty() || !c.arguments.front()) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "connectTcp(options) or connectTcp(host, port,"
                               " timeout?) takes at least one argument");
            return "0.0";
        }
        const Expr* first = c.arguments.front().get();
        if (first->kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(*first);
            std::string inner;
            for (const auto& p : lit.properties) {
                if (!p || !p->value) continue;
                const std::string key = objectKey(*p);
                if (key == "host") inner += "o.host = " + expr(*p->value) + "; ";
                else if (key == "port") inner += "o.port = " + expr(*p->value) + "; ";
                else if (key == "timeout") inner += "o.timeout = " + expr(*p->value) + "; ";
                else if (key == "idleTimeout") inner += "o.idleTimeout = " + expr(*p->value) + "; ";
                else if (key == "maxWriteBuffer") inner += "o.maxWriteBuffer = " + expr(*p->value) + "; ";
                else {
                    reportTypeError(*p->value,
                        "type mismatch: unknown connectTcp() option '" + key +
                            "'");
                }
            }
            return std::string(kTcpNs) + "connectTcp([&] { " +
                   std::string(kTcpNs) + "TcpConnectOptions o; " +
                   inner + "return o; }())";
        }
        // connectTcp(host, port, timeout?) convenience spelling.
        std::string args = expr(*first);
        if (c.arguments.size() >= 2 && c.arguments[1]) args += ", " + expr(*c.arguments[1]);
        if (c.arguments.size() >= 3 && c.arguments[2]) args += ", " + expr(*c.arguments[2]);
        return std::string(kTcpNs) + "connectTcp(" + args + ")";
    }
    if (name == "createUdpSocket") {
        needsNetwork_ = true;
        needsEventLoop_ = true;
        if (c.arguments.empty() || !c.arguments.front()) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "createUdpSocket(type) takes one argument");
            return "0.0";
        }
        return std::string(kRuntimeNs) + "createUdpSocket(" +
               expr(*c.arguments.front()) + ")";
    }
    if (name == "createTlsServer") {
        needsNetwork_ = true;
        needsEventLoop_ = true;
        std::string options = std::string(kTlsNs) + "TlsOptions{}";
        std::string handler = "std::function<void(::cp3::runtime::network::tls::TlsSocket&)>()";
        if (c.arguments.empty() || !c.arguments.front()) {
            return std::string(kTlsNs) + "createTlsServer(" + options + ")";
        }
        if (c.arguments.front()->kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(*c.arguments.front());
            std::string inner;
            for (const auto& p : lit.properties) {
                if (!p || !p->value) continue;
                const std::string key = objectKey(*p);
                // PEM-path-or-text keys (file paths per the docs).
                if (key == "host" || key == "port" || key == "servername" ||
                    key == "ca" || key == "cert" || key == "key" ||
                    key == "keyPassphrase" || key == "minProtocol" ||
                    key == "maxProtocol" || key == "ciphers" ||
                    key == "handshakeTimeoutMs" ||
                    key == "maxHandshakesPerSecond" ||
                    key == "maxConcurrentHandshakes" || key == "maxSendFragment") {
                    inner += "o." + key + " = " + expr(*p->value) + "; ";
                } else if (key == "rejectUnauthorized" || key == "checkServerIdentity" ||
                           key == "allowHalfOpen" || key == "readable" ||
                           key == "writable") {
                    inner += "o." + key + " = " + expr(*p->value) + "; ";
                } else if (key == "alpnProtocols") {
                    inner += "o.alpnProtocols = " + expr(*p->value) + "; ";
                } else {
                    reportTypeError(*p->value,
                        "type mismatch: unknown createTlsServer() option '" +
                            key + "'");
                }
            }
            options = "[&] { " + std::string(kTlsNs) + "TlsOptions o; " +
                      inner + "return o; }()";
        } else {
            reportTypeError(*c.arguments.front(),
                "type mismatch: createTlsServer() options must be an object"
                " literal");
        }
        if (c.arguments.size() >= 2 && c.arguments[1]) {
            // The secureConnection handler rides through unchanged; sema types
            // it permissively and networkArgs packs the arrow with its typed
            // context parameters.
            handler = "std::function<void(::cp3::runtime::network::tls::TlsSocket&)>(" +
                      expr(*c.arguments[1]) + ")";
            return std::string(kTlsNs) + "createTlsServer(" + options + ", " +
                   handler + ")";
        }
        return std::string(kTlsNs) + "createTlsServer(" + options + ")";
    }
    if (name == "connectTls") {
        needsNetwork_ = true;
        needsEventLoop_ = true;
        if (c.arguments.empty() || !c.arguments.front()) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "connectTls(options) or connectTls(host, port?,"
                               " extra?) takes at least one argument");
            return "0.0";
        }
        const Expr* first = c.arguments.front().get();
        if (c.arguments.size() == 1 && first->kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(*first);
            std::string inner;
            for (const auto& p : lit.properties) {
                if (!p || !p->value) continue;
                const std::string key = objectKey(*p);
                if (key == "host" || key == "port" || key == "servername" ||
                    key == "ca" || key == "cert" || key == "key" ||
                    key == "keyPassphrase" || key == "minProtocol" ||
                    key == "maxProtocol" || key == "ciphers" ||
                    key == "handshakeTimeoutMs" ||
                    key == "rejectUnauthorized" || key == "checkServerIdentity" ||
                    key == "allowHalfOpen" || key == "readable" ||
                    key == "writable" || key == "alpnProtocols" ||
                    key == "maxHandshakesPerSecond" ||
                    key == "maxConcurrentHandshakes" || key == "maxSendFragment") {
                    if (key == "alpnProtocols") {
                        inner += "o.alpnProtocols = " + expr(*p->value) + "; ";
                    } else {
                        inner += "o." + key + " = " + expr(*p->value) + "; ";
                    }
                } else {
                    reportTypeError(*p->value,
                        "type mismatch: unknown connectTls() option '" + key +
                            "'");
                }
            }
            return std::string(kTlsNs) + "connectTls([&] { " +
                   std::string(kTlsNs) + "TlsOptions o; " + inner +
                   "return o; }())";
        }
        // connectTls(host, port?, extra?): host is a string; port is optional.
        std::string args = expr(*first);
        if (c.arguments.size() >= 2 && c.arguments[1]) args += ", " + expr(*c.arguments[1]);
        if (c.arguments.size() >= 3 && c.arguments[2]) args += ", " + expr(*c.arguments[2]);
        return std::string(kTlsNs) + "connectTls(" + args + ")";
    }
    if (name == "TcpSocket") {
        // `new TcpSocket(host, port, timeout?)` (the class-shaped namespace
        // member; sema types the call position as the same marker).
        needsNetwork_ = true;
        needsEventLoop_ = true;
        if (c.arguments.size() < 2 || c.arguments.size() > 3) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "new TcpSocket(host, port, timeout?) takes two or "
                               "three arguments");
            return "0.0";
        }
        std::string args;
        for (std::size_t i = 0; i < c.arguments.size() && i < 3; ++i) {
            if (!c.arguments[i]) continue;
            if (!args.empty()) args += ", ";
            args += expr(*c.arguments[i]);
        }
        return std::string(kTcpNs) + "TcpSocket(" + args + ")";
    }
    if (name == "UdpSocket") {
        needsNetwork_ = true;
        needsEventLoop_ = true;
        if (c.arguments.size() != 1 || !c.arguments.front()) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "new UdpSocket(type) takes exactly one argument");
            return "0.0";
        }
        return std::string(kRuntimeNs) + "UdpSocket(" +
               expr(*c.arguments.front()) + ")";
    }
    if (name == "createServer") {
        needsNetwork_ = true;
        needsEventLoop_ = true;
        // D79: `createServer({ threads: n })` lowers to the runtime's scaled
        // constructor. No argument (and an object without `threads`) keeps the
        // exact no-arg lowering. The merged v0.2 config surface
        // (tls/cors/static/bodyLimit/trustProxy/views/onError) lowers into
        // `CreateServerConfig` + `createServerWithConfig` (same TU as the
        // middleware factories, selected by its marker).
        std::string threads;
        std::vector<std::pair<std::string, const ObjectProperty*>> configProps;
        if (!c.arguments.empty() && c.arguments.front()) {
            const Expr* options = c.arguments.front().get();
            if (options->kind == NodeKind::ObjectLiteral) {
                const auto& literal = static_cast<const ObjectLiteral&>(*options);
                for (const auto& prop : literal.properties) {
                    if (!prop || !prop->value) continue;
                    const std::string key = objectKey(*prop);
                    if (key == "threads") threads = expr(*prop->value);
                    else configProps.emplace_back(key, prop.get());
                }
            }
        }
        if (configProps.empty()) {
            if (threads.empty()) return std::string(kRuntimeNs) + "HttpServer()";
            return std::string(kRuntimeNs) + "HttpServer(" + threads + ")";
        }
        const Type serverReceiver(TypeKind::Class, "$network:HttpServer");
        std::string body = "{ " + std::string(kRuntimeNs) + "CreateServerConfig cfg;";
        if (!threads.empty()) body += " cfg.threads = " + threads + ";";
        for (const auto& [key, prop] : configProps) {
            const Expr& value = *prop->value;
            if (key == "tls") {
                // `tls` accepts: `true`/`false` (defaults; cert/key required at
                // runtime), an inline options object, any value of the
                // `$network:TlsOptions` type (the `tls({...})` factory) - the
                // last two lower into cfg.tlsOptions.
                const std::string valueType = effectiveType(value).name;
                if (value.kind == NodeKind::ObjectLiteral) {
                    body += " cfg.tls = true; cfg.tlsOptionsSet = true;";
                    const auto& tlsLit = static_cast<const ObjectLiteral&>(value);
                    std::string cert = "std::string()", keyText = "std::string()",
                                ca = "std::string()", pass = "std::string()",
                                minp = "std::string()";
                    for (const auto& tp : tlsLit.properties) {
                        if (!tp || !tp->value) continue;
                        const std::string tkey = objectKey(*tp);
                        const std::string tval = expr(*tp->value);
                        if (tkey == "cert") cert = tval;
                        else if (tkey == "key") keyText = tval;
                        else if (tkey == "ca") ca = tval;
                        else if (tkey == "passphrase") pass = tval;
                        else if (tkey == "minProtocol") minp = tval;
                    }
                    body += " cfg.tlsOptions = " + std::string(kRuntimeNs) +
                            "makeTlsOptions(" + cert + ", " + keyText + ", " + ca +
                            ", " + pass + ", " + minp + ");";
                } else if (valueType == kTlsOptions) {
                    body += " cfg.tls = true; cfg.tlsOptionsSet = true; cfg.tlsOptions = " +
                            expr(value) + ";";
                } else {
                    body += " cfg.tls = " + expr(value) + ";";
                }
            } else if (key == "cors") {
                body += " cfg.hasCors = true;";
                if (value.kind == NodeKind::ObjectLiteral) {
                    const auto& corsLit = static_cast<const ObjectLiteral&>(value);
                    for (const auto& cp : corsLit.properties) {
                        if (!cp || !cp->value) continue;
                        const std::string ckey = objectKey(*cp);
                        if (ckey == "origin") body += " cfg.cors.origin = " + expr(*cp->value) + ";";
                        else if (ckey == "methods") body += " cfg.cors.methods = " + expr(*cp->value) + ";";
                        else if (ckey == "headers") body += " cfg.cors.headers = " + expr(*cp->value) + ";";
                        else if (ckey == "credentials") body += " cfg.cors.credentials = " + expr(*cp->value) + ";";
                        else if (ckey == "maxAge") body += " cfg.cors.maxAge = " + expr(*cp->value) + ";";
                    }
                }
            } else if (key == "static") {
                body += " cfg.hasStatic = true;";
                if (value.kind == NodeKind::ObjectLiteral) {
                    const auto& staticLit = static_cast<const ObjectLiteral&>(value);
                    for (const auto& cp : staticLit.properties) {
                        if (!cp || !cp->value) continue;
                        if (objectKey(*cp) == "dir") body += " cfg.staticDir = " + expr(*cp->value) + ";";
                    }
                } else {
                    body += " cfg.staticDir = " + expr(value) + ";";
                }
            } else if (key == "bodyLimit") {
                body += " cfg.hasBodyLimit = true; cfg.bodyLimit = " + expr(value) + ";";
            } else if (key == "trustProxy") {
                body += " cfg.trustProxy = " + expr(value) + ";";
            } else if (key == "views") {
                body += " cfg.hasViews = true;";
                if (value.kind == NodeKind::ObjectLiteral) {
                    const auto& viewsLit = static_cast<const ObjectLiteral&>(value);
                    for (const auto& cp : viewsLit.properties) {
                        if (!cp || !cp->value) continue;
                        if (objectKey(*cp) == "dir") body += " cfg.viewsDir = " + expr(*cp->value) + ";";
                    }
                } else {
                    body += " cfg.viewsDir = " + expr(value) + ";";
                }
            } else if (key == "onError") {
                // `cfg.onError` is the dispatcher's uniform ErrorFn
                // (Promise-returning); `makeErrorHandler` wraps a sync or
                // async user handler into it, exactly as the `app.onError`
                // template member does.
                body += " cfg.hasOnError = true; cfg.onError = " +
                        std::string(kRuntimeNs) + "detail::makeErrorHandler(" +
                        networkArg(serverReceiver, "onError", c, value, 0) +
                        ");";
            }
            // Reserved limit keys (maxConnections/idleTimeout/maxWriteBuffer/
            // timeout/json/urlencoded/timeouts): accepted by sema, ignored.
        }
        body += " return " + std::string(kRuntimeNs) + "createServerWithConfig(cfg); }";
        return "[&] " + body + "()";
    }
    // Ledger L (appended): middleware factories + bare class constructions.
    if (name == "static") {
        needsNetwork_ = true;
        std::string dir = c.arguments.empty() || !c.arguments.front() ? "std::string()" : expr(*c.arguments.front());
        return std::string(kRuntimeNs) + "makeStaticMiddleware(" + dir + ")";
    }
    if (name == "bodyLimit") {
        needsNetwork_ = true;
        std::string limit = c.arguments.empty() || !c.arguments.front() ? "0.0" : expr(*c.arguments.front());
        return std::string(kRuntimeNs) + "makeBodyLimitMiddleware(" + limit + ")";
    }
    if (name == "compression") {
        needsNetwork_ = true;
        const std::string ns = kRuntimeNs;
        if (c.arguments.empty() || !c.arguments.front() ||
            c.arguments.front()->kind != NodeKind::ObjectLiteral) {
            return ns + "makeCompressionMiddleware()";
        }
        std::string options = "[&] { " + ns + "CompressionOptions o; ";
        const auto& literal = static_cast<const ObjectLiteral&>(*c.arguments.front());
        for (const auto& property : literal.properties) {
            if (!property || !property->value) continue;
            const auto key = objectKey(*property);
            const auto& value = *property->value;
            if (key == "threshold") {
                const auto type = effectiveType(value).literalBaseType();
                options += "o.threshold = " + ns +
                    (type.kind == TypeKind::String ? "compressionThreshold(" : "compressionByteCount(") +
                    expr(value) + "); ";
            } else if (key == "chunkSize") {
                options += "o.chunkSize = " + ns + "compressionByteCount(" + expr(value) + "); ";
            } else if (key == "level" || key == "memLevel" || key == "strategy" || key == "windowBits") {
                options += "o." + key + " = " + ns + "compressionInteger(" + expr(value) + "); ";
            } else if (key == "enforceEncoding") {
                options += "o.enforceEncoding = " + expr(value) + "; ";
            } else if (key == "filter") {
                options += "o.filter = " + ns + "makeCompressionFilter(" +
                    networkArg(Type::unknown(), "compressionFilter", c, value, 0) + "); ";
            } else if (key == "brotli" && value.kind == NodeKind::ObjectLiteral) {
                for (const auto& child : static_cast<const ObjectLiteral&>(value).properties) {
                    if (!child || !child->value || objectKey(*child) != "params" ||
                        child->value->kind != NodeKind::ObjectLiteral) continue;
                    const auto& params = static_cast<const ObjectLiteral&>(*child->value);
                    for (const auto& param : params.properties) {
                        if (!param || !param->value) continue;
                        const auto name = objectKey(*param);
                        int id = 0;
                        const auto parsed = std::from_chars(name.data(), name.data() + name.size(), id);
                        if (parsed.ec != std::errc{} || parsed.ptr != name.data() + name.size()) continue;
                        options += "o.brotliParams.emplace_back(" + std::to_string(id) +
                            ", " + ns + "compressionBrotliValue(" + expr(*param->value) + ")); ";
                    }
                }
            }
        }
        return ns + "makeCompressionMiddleware(" + options + "return o; }())";
    }
    if (name == "cors") {
        needsNetwork_ = true;
        std::string opts = std::string(kRuntimeNs) + "CorsOptions()";
        if (!c.arguments.empty() && c.arguments.front() &&
            c.arguments.front()->kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(*c.arguments.front());
            std::string inner;
            for (const auto& p : lit.properties) {
                if (!p || !p->value) continue;
                const std::string key = objectKey(*p);
                if (key == "origin") inner += "o.origin = " + expr(*p->value) + "; ";
                else if (key == "methods") inner += "o.methods = " + expr(*p->value) + "; ";
                else if (key == "headers") inner += "o.headers = " + expr(*p->value) + "; ";
                else if (key == "credentials") inner += "o.credentials = " + expr(*p->value) + "; ";
                else if (key == "maxAge") inner += "o.maxAge = " + expr(*p->value) + "; ";
            }
            opts = "[&] { " + std::string(kRuntimeNs) + "CorsOptions o; " + inner + "return o; }()";
        } else if (!c.arguments.empty() && c.arguments.front()) {
            reportTypeError(*c.arguments.front(), "type mismatch: cors() options must be an object literal");
        }
        return std::string(kRuntimeNs) + "makeCorsMiddleware(" + opts + ")";
    }
    if (name == "Headers" || name == "FormData" || name == "Request" ||
        name == "Response" || name == "AbortSignal") {
        needsNetwork_ = true;
        needsEventLoop_ = name == "Request";
        return networkClassText(name, c.arguments,
            [this](const Expr& e) { return expr(e); },
            [this](const Expr& e) { return effectiveType(e).name; });
    }
    // Cookie agent: cookieParser(secret?).
    if (name == "cookieParser") {
        needsNetwork_ = true;
        if (c.arguments.empty() || !c.arguments.front()) {
            return std::string(kRuntimeNs) + "webserver::makeCookieParserMiddleware()";
        }
        return std::string(kRuntimeNs) + "webserver::makeCookieParserMiddleware(" +
               expr(*c.arguments.front()) + ")";
    }
    // Body-parse agent: json/urlencoded/text/raw(options?).
    if (name == "json" || name == "urlencoded" || name == "text" || name == "raw") {
        needsNetwork_ = true;
        std::string opts;
        // Options object literal: limit (number -> limitBytes, string ->
        // parseLimitText), strict/extended (bool), type (string).
        std::string inner;
        if (!c.arguments.empty() && c.arguments.front() &&
            c.arguments.front()->kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(*c.arguments.front());
            for (const auto& p : lit.properties) {
                if (!p || !p->value) continue;
                const std::string key = objectKey(*p);
                if (key == "limit") {
                    if (p->value->kind == NodeKind::StringLiteral) {
                        inner += "o.limitBytes = ::cp3::runtime::network::webserver::body_parse::parseLimitText(" + expr(*p->value) + "); ";
                    } else {
                        inner += "o.limitBytes = " + expr(*p->value) + "; ";
                    }
                } else if (key == "strict" || key == "extended") {
                    inner += "o." + key + " = " + expr(*p->value) + "; ";
                } else if (key == "type") {
                    inner += "o.type = " + expr(*p->value) + "; ";
                }
            }
        }
        const std::string optType = name == "json" ? "JsonBodyOptions"
            : name == "urlencoded" ? "UrlEncodedBodyOptions"
            : name == "text" ? "TextBodyOptions" : "RawBodyOptions";
        const std::string factory = name == "json" ? "makeJsonMiddleware"
            : name == "urlencoded" ? "makeUrlEncodedMiddleware"
            : name == "text" ? "makeTextMiddleware" : "makeRawMiddleware";
        opts = "[&] { ::cp3::runtime::network::webserver::body_parse::" + optType + " o; " + inner + "return o; }()";
        return std::string(kRuntimeNs) + "webserver::body_parse::" + factory + "(" + opts + ")";
    }
    // Router/routing agents: bare Router() / webserver().
    if (name == "Router") {
        needsNetwork_ = true;
        std::string options = std::string(kRuntimeNs) + "webserver::RouterOptions{}";
        if (!c.arguments.empty() && c.arguments.front() &&
            c.arguments.front()->kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(*c.arguments.front());
            std::string inner;
            for (const auto& p : lit.properties) {
                if (!p || !p->value) continue;
                const std::string key = objectKey(*p);
                if (key == "caseSensitive") inner += "o.caseSensitive = " + expr(*p->value) + "; ";
                else if (key == "strict") inner += "o.strict = " + expr(*p->value) + "; ";
                else if (key == "mergeParams") inner += "o.mergeParams = " + expr(*p->value) + "; ";
            }
            options = "[&] { " + std::string(kRuntimeNs) + "webserver::RouterOptions o; " + inner + "return o; }()";
        }
        return std::string(kRuntimeNs) + "webserver::Router(" + options + ")";
    }
    if (name == "webserver") {
        needsNetwork_ = true;
        return std::string(kRuntimeNs) + "webserver::makewebserverApp()";
    }
    // Errors agent: httpError(status, message).
    if (name == "httpError") {
        needsNetwork_ = true;
        std::string args;
        for (std::size_t i = 0; i < c.arguments.size(); ++i) {
            if (!c.arguments[i]) continue;
            if (!args.empty()) args += ", ";
            args += expr(*c.arguments[i]);
        }
        return std::string(kRuntimeNs) + "webserver::errors::httpError(" + args + ")";
    }
    return std::string();
}

/// The fallback for a bare call to a name that is not a function declared in
/// this unit: the `std/network` named imports are lowered first, and everything
/// else is a value that is not callable (an intrinsic outside this surface,
/// console.* handled earlier, must be a program error rather than an undeclared
/// C++ name). The seam lives here so emitCall itself stays inside the
/// function-length budget.
std::string Generator::emitUnresolvedCall(const CallExpr& c, const std::string& name) {
    std::string net = emitNetworkIdentifier(c, name);
    if (!net.empty()) return net;
    // A middleware body calling `next()` (docs 04 §network): the parameter is
    // typed with the `$network:Next` marker in the temporary handler scope
    // (networkArg), so the call lowers to the runtime continuation.
    const std::optional<detail::Binding> binding = lookup(name);
    if (binding && binding->type.name == kNextMarker) {
        needsNetwork_ = true;
        // Middleware/errors agents: next("route") and next(err).
        if (c.arguments.size() == 1 && c.arguments[0] &&
            c.arguments[0]->kind == NodeKind::StringLiteral &&
            static_cast<const StringLiteral&>(*c.arguments[0]).value == "route") {
            return mapIdent(name) + ".route()";
        }
        if (c.arguments.size() == 1 && c.arguments[0]) {
            // next(err): divert to the error handler (Next::error throws,
            // the dispatcher routes it to app.onError()/500).
            return mapIdent(name) + ".error(" + expr(*c.arguments[0]) + ")";
        }
        if (!c.arguments.empty()) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "arity mismatch: the std/network next() "
                               "continuation takes at most one argument (the "
                               "error, or \"route\"), got " +
                                   std::to_string(c.arguments.size()));
            return "0.0";
        }
        return mapIdent(name) + "()";
    }
    // The name has no declaration in this unit and no lowering of its own: it
    // is a namespace object or a class, not a function. The same call on a
    // user class reports "not callable" (CP3404), so this is the house rule.
    reportCodegenError(c, diagcode::kNotCallable,
                       "value of type '" + name + "' is not callable");
    return "0.0";
}

// =============================================================================
// `new WebSocket(...)` / `new WebSocketServer(...)`
// =============================================================================

std::string Generator::emitNetworkNew(const NewExpr& n) {
    if (!n.callee || n.callee->kind != NodeKind::Identifier) return std::string();
    const std::string name = static_cast<const Identifier&>(*n.callee).name;
    // Raw-socket families (src/std/network/{tcp,udp,tls}).
    if (name == "TcpSocket") {
        needsNetwork_ = true;
        needsEventLoop_ = true;
        if (n.arguments.size() < 2 || n.arguments.size() > 3) {
            reportCodegenError(n, diagcode::kArityMismatch,
                               "new TcpSocket(host, port, timeout?) takes two or "
                               "three arguments");
            return "0.0";
        }
        std::string args;
        for (std::size_t i = 0; i < n.arguments.size() && i < 3; ++i) {
            if (!n.arguments[i]) continue;
            if (!args.empty()) args += ", ";
            args += expr(*n.arguments[i]);
        }
        return std::string(kTcpNs) + "TcpSocket(" + args + ")";
    }
    if (name == "TcpServer") {
        // Same options lowering as `createTcpServer(...)`.
        needsNetwork_ = true;
        needsEventLoop_ = true;
        std::string options = std::string(kTcpNs) + "TcpServerOptions{}";
        if (!n.arguments.empty() && n.arguments.front() &&
            n.arguments.front()->kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(*n.arguments.front());
            std::string inner;
            for (const auto& p : lit.properties) {
                if (!p || !p->value) continue;
                const std::string key = objectKey(*p);
                if (key == "threads" || key == "maxConnections" ||
                    key == "idleTimeout" || key == "maxWriteBuffer") {
                    inner += "o." + key + " = " + expr(*p->value) + "; ";
                } else {
                    reportTypeError(*p->value,
                        "type mismatch: unknown new TcpServer() option '" +
                            key + "'");
                }
            }
            options = "[&] { " + std::string(kTcpNs) + "TcpServerOptions o; " +
                      inner + "return o; }()";
        } else if (!n.arguments.empty() && n.arguments.front()) {
            reportTypeError(*n.arguments.front(),
                "type mismatch: new TcpServer() options must be an object"
                " literal");
        }
        return std::string(kTcpNs) + "createTcpServer(" + options + ")";
    }
    if (name == "UdpSocket") {
        needsNetwork_ = true;
        needsEventLoop_ = true;
        if (n.arguments.size() != 1 || !n.arguments.front()) {
            reportCodegenError(n, diagcode::kArityMismatch,
                               "new UdpSocket(type) takes exactly one argument");
            return "0.0";
        }
        return std::string(kRuntimeNs) + "UdpSocket(" +
               expr(*n.arguments.front()) + ")";
    }
    if (name == "Router") {
        needsNetwork_ = true;
        std::string options = std::string(kRuntimeNs) + "webserver::RouterOptions{}";
        if (!n.arguments.empty() && n.arguments.front() &&
            n.arguments.front()->kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(*n.arguments.front());
            std::string inner;
            for (const auto& p : lit.properties) {
                if (!p || !p->value) continue;
                const std::string key = objectKey(*p);
                if (key == "caseSensitive") inner += "o.caseSensitive = " + expr(*p->value) + "; ";
                else if (key == "strict") inner += "o.strict = " + expr(*p->value) + "; ";
                else if (key == "mergeParams") inner += "o.mergeParams = " + expr(*p->value) + "; ";
            }
            options = "[&] { " + std::string(kRuntimeNs) + "webserver::RouterOptions o; " + inner + "return o; }()";
        } else if (!n.arguments.empty() && n.arguments.front()) {
            reportTypeError(*n.arguments.front(), "type mismatch: new Router() options must be an object literal");
        }
        return std::string(kRuntimeNs) + "webserver::Router(" + options + ")";
    }
    // Ledger L (appended): `new Headers/Request/Response/FormData/AbortSignal`.
    if (name == "Headers" || name == "Request" || name == "Response" ||
        name == "FormData" || name == "AbortSignal") {
        needsNetwork_ = true;
        return networkClassText(name, n.arguments,
            [this](const Expr& e) { return expr(e); },
            [this](const Expr& e) { return effectiveType(e).name; });
    }
    if (name == "WebSocket") {
        needsNetwork_ = true;
        needsEventLoop_ = true;
        if (n.arguments.empty() || !n.arguments.front()) {
            // `new WebSocket(url)` (docs 04 §network): the URL is required.
            // Sema reports the arity error (src/std/network/sema.cpp).
            reportCodegenError(n, diagcode::kArityMismatch,
                               "new WebSocket(url) takes one argument");
            return "0.0";
        }
        return std::string(kRuntimeNs) + "WebSocket(" + expr(*n.arguments.front()) + ")";
    }
    if (name != "WebSocketServer") return std::string();
    needsNetwork_ = true;
    needsEventLoop_ = true;
    if (n.arguments.empty() || !n.arguments.front()) {
        // `new WebSocketServer({ port, path? })` (docs 04 §network): the
        // options object is required. Sema reports the arity error.
        reportCodegenError(n, diagcode::kArityMismatch,
                           "new WebSocketServer(options) takes one argument");
        return "0.0";
    }
    const Expr* first = n.arguments.front().get();
    if (first->kind != NodeKind::ObjectLiteral) {
        return std::string(kRuntimeNs) + "WebSocketServer(" + expr(*first) + ")";
    }
    const auto& literal = static_cast<const ObjectLiteral&>(*first);
    std::string port = "0.0";
    std::string path;
    std::string tlsText;
    for (const auto& p : literal.properties) {
        if (!p || !p->value) continue;
        const std::string key = objectKey(*p);
        if (key == "port") {
            port = expr(*p->value);
        } else if (key == "path") {
            path = expr(*p->value);
        } else if (key == "tls") {
            const Expr& v = *p->value;
            if (v.kind == NodeKind::ObjectLiteral) {
                const auto& tlsLit = static_cast<const ObjectLiteral&>(v);
                std::string cert = "std::string()", keyText = "std::string()",
                            ca = "std::string()", pass = "std::string()",
                            minp = "std::string()";
                for (const auto& tp : tlsLit.properties) {
                    if (!tp || !tp->value) continue;
                    const std::string tkey = objectKey(*tp);
                    const std::string tval = expr(*tp->value);
                    if (tkey == "cert") cert = tval;
                    else if (tkey == "key") keyText = tval;
                    else if (tkey == "ca") ca = tval;
                    else if (tkey == "passphrase") pass = tval;
                    else if (tkey == "minProtocol") minp = tval;
                }
                tlsText = std::string(kRuntimeNs) + "makeTlsOptions(" + cert + ", " + keyText +
                          ", " + ca + ", " + pass + ", " + minp + ")";
            } else if (effectiveType(v).name == kTlsOptions) {
                tlsText = expr(v);
            } else if (v.kind == NodeKind::BoolLiteral &&
                       static_cast<const BoolLiteral&>(v).value) {
                tlsText = std::string(kRuntimeNs) +
                          "makeTlsOptions(std::string(), std::string())";
            }
        }
    }
    std::string text = std::string(kRuntimeNs) + "WebSocketServer(" + port;
    if (!path.empty()) text += ", " + path;
    if (!tlsText.empty()) {
        if (path.empty()) text += ", std::string(\"*\")";  // keep path positional
        text += ", " + tlsText;
    }
    return text + ")";
}

// =============================================================================
// The namespace corner: `network.fetch(...)` and friends
// =============================================================================

std::string Generator::emitNetworkCall(const CallExpr& c, const MemberExpr& m) {
    // Ledger L (appended): `AbortSignal.timeout(ms)` (also reached via the
    // lead's `AbortSignal` dispatch line, see wiring notes).
    if (m.property == "timeout" && m.object &&
        m.object->kind == NodeKind::Identifier &&
        static_cast<const Identifier&>(*m.object).name == "AbortSignal") {
        needsNetwork_ = true;
        std::string ms = c.arguments.empty() || !c.arguments.front() ? "0.0" : expr(*c.arguments.front());
        return std::string(kRuntimeNs) + "AbortSignal::timeout(" + ms + ")";
    }
    if (m.property == "fetch") return emitNetworkFetch(c, c.arguments);
    if (m.property == "lookup") return emitNetworkIdentifier(c, "lookup");
    if (m.property == "createServer") return emitNetworkIdentifier(c, "createServer");
    if (m.property == "compression") return emitNetworkIdentifier(c, "compression");
    if (m.property == "createTcpServer" || m.property == "TcpServer") {
        return emitNetworkIdentifier(c, "createTcpServer");
    }
    if (m.property == "TcpSocket") return emitNetworkIdentifier(c, "TcpSocket");
    if (m.property == "connectTcp") return emitNetworkIdentifier(c, "connectTcp");
    if (m.property == "createUdpSocket" || m.property == "UdpSocket") {
        return emitNetworkIdentifier(c, "createUdpSocket");
    }
    if (m.property == "createTlsServer") return emitNetworkIdentifier(c, "createTlsServer");
    if (m.property == "connectTls") return emitNetworkIdentifier(c, "connectTls");
    // Body-parse + router agents: webserver.json() / webserver.Router() etc.
    if (m.property == "json" || m.property == "urlencoded" ||
        m.property == "text" || m.property == "raw" || m.property == "Router" ||
        m.property == "webserver") {
        if (m.object && m.object->kind == NodeKind::Identifier &&
            static_cast<const Identifier&>(*m.object).name == "webserver") {
            return emitNetworkIdentifier(c, m.property);
        }
    }
    if (m.property == "WebSocket" || m.property == "WebSocketServer") {
        // The class-shaped namespace member: `network.WebSocket(url)`.
        needsNetwork_ = true;
        needsEventLoop_ = true;
        if (c.arguments.empty() || !c.arguments.front()) return std::string();
        return std::string(kRuntimeNs) + m.property + "(" + expr(*c.arguments.front()) + ")";
    }
    return std::string();
}

}  // namespace cp3
