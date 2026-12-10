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
//   new WebSocket(url[, p[, options]])
//                            -> ::cp3::runtime::network::WebSocket(url[, p[, WebSocketClientOptions]])
//   new WebSocketServer(o)   -> ::cp3::runtime::network::WebSocketServer(port[, path[, tls[, host[, protocols[, maxPayload[, perMessageDeflate[, verifyClient[, handleProtocols[, backlog[, clientTracking]]]]]]]]]])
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
constexpr const char* kVerifyInfo = "$network:VerifyInfo";  // WS advanced extras
constexpr const char* kTlsOptions = "$network:TlsOptions";
constexpr const char* kHeaders = "$network:Headers";  // Ledger L (appended)
constexpr const char* kRequest = "$network:Request";
constexpr const char* kResponse = "$network:Response";
constexpr const char* kFormData = "$network:FormData";
constexpr const char* kAbortSignal = "$network:AbortSignal";
constexpr const char* kAbortController = "$network:AbortController";  // FETCH overhaul
constexpr const char* kFetchBodyStream = "$network:FetchBodyStream";  // FETCH overhaul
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
    if (name == "FormData" || name == "AbortSignal" || name == "AbortController")
        return ns + name + "()";
    if (name == "Request") {
        if (args.empty() || !args.front()) return ns + "Request()";
        std::string text = ns + "Request(" + emit(*args.front());
        if (args.size() >= 2 && args[1] && args[1]->kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(*args[1]);
            // Named assignments (order-proof, like fetchInitText): method,
            // body (string/Buffer bytes/Blob bytes/FormData), headers
            // (Map or Headers object), the AbortSignal VALUE, and the
            // FETCH-overhaul stored options.
            std::string assign;
            for (const auto& p : lit.properties) {
                if (!p || !p->value) continue;
                const std::string key = objectKey(*p);
                const std::string val = emit(*p->value);
                if (key == "method") assign += "o.method = " + val + "; ";
                else if (key == "body") {
                    if (typeName(*p->value) == kFormData) {
                        assign += "o.form = std::make_shared<" + ns +
                                  "FormData>(" + val + "); ";
                    } else if (typeName(*p->value) == "Buffer") {
                        assign += "o.body = (" + val + ").bytes(); ";
                    } else if (typeName(*p->value) == "Blob" ||
                               typeName(*p->value) == "File") {
                        assign += "o.body = (" + val + ").rawBytes(); ";
                    } else {
                        assign += "o.body = " + val + "; ";
                    }
                    assign += "o.hasBody = true; ";
                } else if (key == "headers") {
                    if (typeName(*p->value) == kHeaders) {
                        assign += "o.headersObj = std::make_shared<" + ns +
                                  "Headers>(" + val + "); ";
                    } else {
                        assign += "o.headers = " + val + "; ";
                    }
                } else if (key == "signal") {
                    assign += "o.signal = " + val + "; ";  // AbortSignal VALUE
                } else if (key == "mode" || key == "credentials" ||
                           key == "cache" || key == "redirect" ||
                           key == "referrer" || key == "integrity" ||
                           key == "keepalive") {
                    assign += "o." + key + " = " + val + "; ";
                }
            }
            text += ", [&] { " + ns + "RequestInit o; " + assign +
                    "return o; }()";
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

// WS advanced extras: `perMessageDeflate` (boolean or an options object
// literal / options object) -> a PerMessageDeflateOptions aggregate built
// by IIFE, shared by the WebSocket client (3rd argument) and the
// WebSocketServer options. Field reads are by name, so literal key order
// does not matter; numeric fields narrow through static_cast.
std::string wsPerMessageDeflateText(
    const Expr& v, const std::function<std::string(const Expr&)>& emit,
    const std::function<Type(const Expr&)>& typeOf,
    const std::function<void(const Expr&, const std::string&)>& report) {
    const std::string ns = kRuntimeNs;
    std::string assign;
    if (v.kind == NodeKind::BoolLiteral) {
        assign = std::string("o.enabled = ") +
                 (static_cast<const BoolLiteral&>(v).value ? "true" : "false") +
                 "; ";
    } else if (v.kind == NodeKind::ObjectLiteral) {
        for (const auto& p : static_cast<const ObjectLiteral&>(v).properties) {
            if (!p || !p->value) continue;
            const std::string key = objectKey(*p);
            const std::string val = emit(*p->value);
            if (key == "enabled" || key == "clientNoContextTakeover" ||
                key == "serverNoContextTakeover") {
                assign += "o." + key + " = " + val + "; ";
            } else if (key == "level" || key == "serverMaxWindowBits" ||
                       key == "concurrencyLimit") {
                assign += "o." + key + " = static_cast<int>(" + val + "); ";
            } else if (key == "threshold") {
                assign += "o.threshold = static_cast<std::size_t>(" + val + "); ";
            }
        }
    } else if (typeOf(v).literalBaseType().kind == TypeKind::Boolean) {
        assign = "o.enabled = (" + emit(v) + "); ";
    } else {
        std::string structName;
        std::vector<ObjectField> fields;
        const Type shape = typeOf(v);
        if (shape.kind == TypeKind::Object &&
            objectShapeOf(shape, structName, fields)) {
            const std::string recv = "(" + emit(v) + ")";
            for (const ObjectField& field : fields) {
                const std::string read = recv + "->" + mapIdent(field.name);
                if (field.name == "enabled" ||
                    field.name == "clientNoContextTakeover" ||
                    field.name == "serverNoContextTakeover") {
                    assign += "o." + field.name + " = " + read + "; ";
                } else if (field.name == "level" ||
                           field.name == "serverMaxWindowBits" ||
                           field.name == "concurrencyLimit") {
                    assign += "o." + field.name + " = static_cast<int>(" + read + "); ";
                } else if (field.name == "threshold") {
                    assign += "o.threshold = static_cast<std::size_t>(" + read + "); ";
                }
            }
        } else {
            report(v, "type mismatch: perMessageDeflate must be a boolean or "
                      "an options object");
        }
    }
    return "[&] { " + ns + "PerMessageDeflateOptions o; " + assign +
           "return o; }()";
}

// WS advanced extras: the WebSocket client options (3rd argument) ->
// a WebSocketClientOptions aggregate by IIFE. Literal fields map by name;
// a variable options object reads its shape fields (the fetchInitFromFields
// pattern). `headers` is a Map or a Headers value, converted through the
// runtime `headerPairs` helpers (a plain object literal in that slot is
// accepted as a pairs list).
std::string wsClientOptionsText(
    const Expr& v, const std::function<std::string(const Expr&)>& emit,
    const std::function<Type(const Expr&)>& typeOf,
    const std::function<void(const Expr&, const std::string&)>& report) {
    const std::string ns = kRuntimeNs;
    if (v.kind == NodeKind::UndefinedLiteral || v.kind == NodeKind::NullLiteral) {
        return ns + "WebSocketClientOptions{}";
    }
    const auto headersText = [&emit, &ns](const Expr& hv) -> std::string {
        if (hv.kind == NodeKind::ObjectLiteral) {
            std::string pairs;
            for (const auto& p :
                 static_cast<const ObjectLiteral&>(hv).properties) {
                if (!p || !p->value) continue;
                if (!pairs.empty()) pairs += ", ";
                pairs += "{\"\"" + objectKey(*p) + "\", " + emit(*p->value) + "}";
            }
            return "std::vector<std::pair<std::string, std::string>>{" + pairs + "}";
        }
        return ns + "headerPairs(" + emit(hv) + ")";
    };
    std::string assign;
    if (v.kind == NodeKind::ObjectLiteral) {
        for (const auto& p : static_cast<const ObjectLiteral&>(v).properties) {
            if (!p || !p->value) continue;
            const std::string key = objectKey(*p);
            if (key == "headers") {
                assign += "o.headers = " + headersText(*p->value) + "; ";
            } else if (key == "origin" || key == "maxPayload" ||
                       key == "handshakeTimeout" || key == "skipUTF8Validation") {
                assign += "o." + key + " = " + emit(*p->value) + "; ";
            } else if (key == "perMessageDeflate") {
                assign += "o.perMessageDeflate = " +
                          wsPerMessageDeflateText(*p->value, emit, typeOf, report) +
                          "; o.hasPerMessageDeflate = true; ";
            }
        }
        return "[&] { " + ns + "WebSocketClientOptions o; " + assign +
               "return o; }()";
    }
    std::string structName;
    std::vector<ObjectField> fields;
    const Type shape = typeOf(v);
    if (shape.kind == TypeKind::Object &&
        objectShapeOf(shape, structName, fields)) {
        const std::string recv = "(" + emit(v) + ")";
        for (const ObjectField& field : fields) {
            const std::string read = recv + "->" + mapIdent(field.name);
            if (field.name == "headers") {
                assign += "o.headers = " + ns + "headerPairs(" + read + "); ";
            } else if (field.name == "origin" || field.name == "maxPayload" ||
                       field.name == "handshakeTimeout" ||
                       field.name == "skipUTF8Validation") {
                assign += "o." + field.name + " = " + read + "; ";
            } else if (field.name == "perMessageDeflate") {
                assign += "o.hasPerMessageDeflate = true; ";
                if (field.type.literalBaseType().kind == TypeKind::Boolean) {
                    assign += "o.perMessageDeflate.enabled = " + read + "; ";
                } else {
                    std::string subName;
                    std::vector<ObjectField> subFields;
                    if (field.type.kind == TypeKind::Object &&
                        objectShapeOf(field.type, subName, subFields)) {
                        const std::string subRecv = "(" + read + ")";
                        for (const ObjectField& sub : subFields) {
                            const std::string subRead =
                                subRecv + "->" + mapIdent(sub.name);
                            if (sub.name == "enabled" ||
                                sub.name == "clientNoContextTakeover" ||
                                sub.name == "serverNoContextTakeover") {
                                assign += "o.perMessageDeflate." + sub.name +
                                          " = " + subRead + "; ";
                            } else if (sub.name == "level" ||
                                       sub.name == "serverMaxWindowBits" ||
                                       sub.name == "concurrencyLimit") {
                                assign += "o.perMessageDeflate." + sub.name +
                                          " = static_cast<int>(" + subRead + "); ";
                            } else if (sub.name == "threshold") {
                                assign += "o.perMessageDeflate.threshold = "
                                          "static_cast<std::size_t>(" +
                                          subRead + "); ";
                            }
                        }
                    }
                }
            }
        }
        return "[&] { " + ns + "WebSocketClientOptions o; " + assign +
               "return o; }()";
    }
    report(v, "type mismatch: WebSocket options must be an object literal "
              "or an options object");
    return ns + "WebSocketClientOptions{}";
}

}  // namespace

bool Generator::isNetworkObject(const Expr* e) const {
    if (e == nullptr) return false;
    const std::string& name = effectiveType(*e).name;
    if (name == kFetchResponse || name == kHttpRequest || name == kHttpResponse ||
        name == kHttpServer || name == kWebSocket || name == kWebSocketServer ||
        name == kHeaders || name == kRequest || name == kResponse ||
        name == kFormData || name == kAbortSignal || name == kAbortController ||
        name == kFetchBodyStream || name == kRouter ||
        name == kRoute || name == kRouteChain || name == kwebserverApp ||
        name == kTcpSocket || name == kTcpServer || name == kUdpSocket ||
        name == kUdpRemoteInfo || name == kTlsSocket || name == kTlsServer) {
        return true;
    }
    // Static spellings on the bare class identifiers (`AbortSignal.timeout`,
    // `AbortSignal.any`, `Response.json/error/redirect`): no value binding
    // shadows the imported class name, so the call belongs to the network
    // member lowering (codegen_methods.cpp statics arm).
    if (e->kind == NodeKind::Identifier) {
        const std::string& id = static_cast<const Identifier&>(*e).name;
        if ((id == "AbortSignal" || id == "Response") && !hasValueBinding(id)) {
            return true;
        }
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
/// them off the object. Emission assigns by field name (order-proof against
/// the runtime struct's field order). "" when a known field has a type the
/// runtime cannot carry.
std::string fetchInitFromFields(const std::string& recv,
                                const std::vector<ObjectField>& fields) {
    std::string assign;
    const auto put = [&assign](const std::string& text) {
        assign += text + "; ";
    };
    for (const ObjectField& field : fields) {
        const std::string member = mapIdent(field.name);
        const std::string read = recv + "->" + member;
        if (field.name == "method") {
            if (field.cpp != "std::string") return std::string();
            put("o.method = " + read);
        } else if (field.name == "body") {
            if (field.type.name == "Buffer") {
                put("o.body = (" + read + ").bytes()");
                put(std::string("o.bodyKind = ") + kRuntimeNs +
                    "FetchInit::BodyKind::Bytes");
            } else if (field.cpp != "std::string") {
                return std::string();
            } else {
                put("o.body = " + read);
            }
            put("o.hasBody = true");
        } else if (field.name == "timeout") {
            if (field.cpp != "double") return std::string();
            put("o.timeoutMs = " + read);
        } else if (field.name == "headers") {
            if (field.type.name == kHeaders) {
                put("o.headers = (" + read + ").toMap()");
            } else if (field.cpp.find("Map") != std::string::npos) {
                put("o.headers = " + read);
            } else {
                return std::string();
            }
        } else if (field.name == "signal") {
            if (field.type.name != kAbortSignal) return std::string();
            put("o.signal = " + read);
        } else if (field.name == "redirect" || field.name == "duplex" ||
                   field.name == "mode" || field.name == "credentials" ||
                   field.name == "cache" || field.name == "referrer" ||
                   field.name == "integrity") {
            if (field.cpp != "std::string") return std::string();
            put("o." + field.name + " = " + read);
        } else if (field.name == "keepalive") {
            if (field.cpp.find("bool") == std::string::npos) return std::string();
            put("o.keepalive = " + read);
        }
        // Unknown keys (and `tls`, whose shape needs the literal arm) are
        // ignored here, exactly as before this overhaul.
    }
    return "[&] { " + std::string(kRuntimeNs) + "FetchInit o; " + assign +
           "return o; }()";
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
    // FETCH overhaul: assignments by field name into a default FetchInit, so
    // the emission does not depend on the runtime struct's field order (the
    // new options are appended after `form`). Body forms dispatch on the
    // value's sema type: string (text), Buffer (bytes), URLSearchParams
    // (serialized), Blob/File (shared Blob), a stream handle (attach), and
    // FormData (the existing withFormData encoding).
    std::string assign;
    const auto put = [&assign](const std::string& text) {
        assign += text + "; ";
    };
    std::string formBody;
    for (const auto& p : literal.properties) {
        if (!p || !p->value) continue;
        const std::string key = objectKey(*p);
        const Expr& value = *p->value;
        if (key == "method" || key == "timeout") {
            put(std::string("o.") + (key == "timeout" ? "timeoutMs" : key) +
                " = " + expr(value));
        } else if (key == "redirect" || key == "duplex" || key == "mode" ||
                   key == "credentials" || key == "cache" ||
                   key == "referrer" || key == "integrity") {
            put("o." + key + " = " + expr(value));
        } else if (key == "keepalive") {
            put("o.keepalive = " + expr(value));
        } else if (key == "signal") {
            // The runtime holds the signal BY VALUE (shared state inside).
            put("o.signal = " + expr(value));
        } else if (key == "body") {
            const Type bt = effectiveType(value);
            if (bt.name == kFormData) {
                formBody = expr(value);
                put("o.hasBody = true");
            } else if (bt.name == "Buffer" && bt.kind == TypeKind::Class) {
                needsBuffer_ = true;
                put("o.body = (" + expr(value) + ").bytes()");
                put(std::string("o.bodyKind = ") + kRuntimeNs +
                    "FetchInit::BodyKind::Bytes");
                put("o.hasBody = true");
            } else if (bt.name == "URLSearchParams" ||
                       bt.name == "$url:URLSearchParams") {
                needsUrl_ = true;
                put("o.body = (" + expr(value) + ")->toString()");
                put(std::string("o.bodyKind = ") + kRuntimeNs +
                    "FetchInit::BodyKind::UrlSearch");
                put("o.hasBody = true");
            } else if ((bt.name == "Blob" || bt.name == "File") &&
                       bt.kind == TypeKind::Class) {
                needsBuffer_ = true;
                // File converts to its Blob base by slicing copy.
                put(std::string("o.blobBody = std::make_shared<") +
                    "::cp3::runtime::buffer::Blob>(" + expr(value) + ")");
                put(std::string("o.bodyKind = ") + kRuntimeNs +
                    "FetchInit::BodyKind::BlobBody");
                put("o.hasBody = true");
            } else if (bt.name == "$fs:ReadStream" || bt.name == kFetchBodyStream ||
                       bt.name == "BlobStream") {
                // Stream body: attach the handle (captured BY VALUE) to the
                // runtime's chunk callbacks. fs/BlobStream chunks are
                // Buffers (stringify via buffer::toString); a FetchBodyStream
                // already delivers string chunks.
                const std::string handle = expr(value);
                const bool textChunks = bt.name == kFetchBodyStream;
                if (bt.name == "$fs:ReadStream") needsFs_ = true;
                if (bt.name == "BlobStream") needsBuffer_ = true;
                const std::string chunkText =
                    textChunks ? "cp3_chunk"
                               : "::cp3::runtime::buffer::toString(cp3_chunk)";
                const std::string chunkParam =
                    textChunks ? "const std::string& cp3_chunk"
                               : "const ::cp3::runtime::buffer::Buffer& cp3_chunk";
                put(std::string("o.streamAttach = [cp3_handle = (" + handle +
                                ")](" +
                                "std::function<void(const std::string&)> cp3_onData, "
                                "std::function<void()> cp3_onEnd, "
                                "std::function<void(const std::string&)> cp3_onError) mutable { "
                                "cp3_handle.on(\"data\", [cp3_onData](" +
                                chunkParam + ") { cp3_onData(" +
                                chunkText +
                                "); }); "
                                "cp3_handle.on(\"end\", [cp3_onEnd]() { cp3_onEnd(); }); "
                                "cp3_handle.on(\"error\", [cp3_onError](const std::string& cp3_err) { cp3_onError(cp3_err); }); "
                                "}"));
                put(std::string("o.bodyKind = ") + kRuntimeNs +
                    "FetchInit::BodyKind::Stream");
                put("o.hasBody = true");
            } else {
                put("o.body = " + expr(value));
                put("o.hasBody = true");
            }
        } else if (key == "tls") {
            if (value.kind == NodeKind::ObjectLiteral) {
                for (const auto& tp :
                     static_cast<const ObjectLiteral&>(value).properties) {
                    if (!tp || !tp->value) continue;
                    const std::string tk = objectKey(*tp);
                    if (tk == "rejectUnauthorized" || tk == "ca" ||
                        tk == "servername") {
                        put("o.tls." + tk + " = " + expr(*tp->value));
                    }
                }
            } else {
                std::string structName;
                std::vector<ObjectField> fields;
                const Type shape = effectiveType(value);
                if (shape.kind == TypeKind::Object &&
                    objectShapeOf(shape, structName, fields)) {
                    const std::string recv = "(" + expr(value) + ")";
                    for (const ObjectField& f : fields) {
                        if (f.name == "rejectUnauthorized" || f.name == "ca" ||
                            f.name == "servername") {
                            put("o.tls." + f.name + " = " + recv + "->" +
                                mapIdent(f.name));
                        }
                    }
                } else {
                    reportTypeError(value,
                                    "type mismatch: fetch options 'tls' must be "
                                    "an object literal or an options object");
                }
            }
        } else if (key == "headers") {
            // RequestInit.headers is `Map<string, string>` (docs 04 §network,
            // D77): the Map expression reaches FetchInit.headers and
            // buildRequest (runtime_fetch.cpp) writes one `Name: value` line
            // per entry. A plain object literal in that position is off the
            // documented surface, so it is a type error at the use site (the
            // lead's D77 ruling: the Map wins, the doc's object-literal
            // example was the doc side of the disagreement).
            if (value.kind == NodeKind::ObjectLiteral) {
                reportTypeError(value,
                                "type mismatch: fetch options 'headers' is a "
                                "Map<string, string>, not an object literal");
                continue;
            }
            // Ledger L: a Headers object lowers through its toMap().
            if (effectiveType(value).name == kHeaders) {
                put("o.headers = (" + expr(value) + ").toMap()");
            } else {
                put("o.headers = " + expr(value));
            }
            needsCollections_ = true;
        }
    }
    std::string text = "[&] { " + std::string(kRuntimeNs) + "FetchInit o; " +
                       assign + "return o; }()";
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
    if (name == "lookupAll") {
        needsNetwork_ = true;
        needsEventLoop_ = true;
        if (c.arguments.empty() || !c.arguments.front()) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "dns.lookupAll(hostname) takes exactly one argument");
            return "0.0";
        }
        return std::string(kRuntimeNs) + "dnsResolveAll(" +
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
        name == "Response" || name == "AbortSignal" || name == "AbortController") {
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
    // Body-parse agent: json/urlencoded/text/raw/multipart(options?).
    if (name == "json" || name == "urlencoded" || name == "text" || name == "raw" ||
        name == "multipart") {
        needsNetwork_ = true;
        // The body-parse TU references the std/json parse machinery; naming
        // the header here selects that row/TU (it is marker-gated on the
        // include spelling, which a parser-only program otherwise lacks).
        needsJson_ = true;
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
                } else if ((key == "strict" || key == "extended") &&
                           name != "multipart") {
                    inner += "o." + key + " = " + expr(*p->value) + "; ";
                } else if (key == "type") {
                    inner += "o.type = " + expr(*p->value) + "; ";
                }
            }
        }
        const std::string optType = name == "json" ? "JsonBodyOptions"
            : name == "urlencoded" ? "UrlEncodedBodyOptions"
            : name == "text" ? "TextBodyOptions"
            : name == "multipart" ? "MultipartOptions" : "RawBodyOptions";
        const std::string factory = name == "json" ? "makeJsonMiddleware"
            : name == "urlencoded" ? "makeUrlEncodedMiddleware"
            : name == "text" ? "makeTextMiddleware"
            : name == "multipart" ? "makeMultipartMiddleware" : "makeRawMiddleware";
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
    // Ledger L (appended): `new Headers/Request/Response/FormData/AbortSignal/AbortController`.
    if (name == "Headers" || name == "Request" || name == "Response" ||
        name == "FormData" || name == "AbortSignal" || name == "AbortController") {
        needsNetwork_ = true;
        return networkClassText(name, n.arguments,
            [this](const Expr& e) { return expr(e); },
            [this](const Expr& e) { return effectiveType(e).name; });
    }
    // WS advanced extras: option-object lowerings shared by the client
    // (3rd argument) and the server constructor below.
    const auto wsPmdText = [this](const Expr& val) -> std::string {
        return wsPerMessageDeflateText(
            val, [this](const Expr& e) { return expr(e); },
            [this](const Expr& e) { return effectiveType(e); },
            [this](const Expr& e, const std::string& msg) {
                reportTypeError(e, msg);
            });
    };
    const auto wsClientOptsText = [this](const Expr& val) -> std::string {
        return wsClientOptionsText(
            val, [this](const Expr& e) { return expr(e); },
            [this](const Expr& e) { return effectiveType(e); },
            [this](const Expr& e, const std::string& msg) {
                reportTypeError(e, msg);
            });
    };
    // An options-callback arrow with declared parameter types: the
    // temporary scope types the parameter names for the body (the
    // networkArg pattern in codegen_methods.cpp), and emitArrow captures
    // by value - the runtime stores these callbacks for the process life.
    const auto wsOptionArrow =
        [this](const Expr& val, const std::vector<std::string>& context,
               const std::vector<Type>& contextTypes) -> std::string {
        if (val.kind != NodeKind::ArrowFunction) return expr(val);
        const auto& arrow = static_cast<const ArrowFunction&>(val);
        pushScope();
        for (std::size_t i = 0; i < arrow.params.size() && i < contextTypes.size();
             ++i) {
            const Parameter* param = arrow.params[i].get();
            if (!param || !param->name || param->name->kind != NodeKind::Identifier)
                continue;
            if (!contextTypes[i].isUnknown()) {
                declare(static_cast<const Identifier&>(*param->name).name,
                        contextTypes[i]);
            }
        }
        std::string text = emitArrow(arrow, context, true);
        popScope();
        return text;
    };
    if (name == "WebSocket") {
        needsNetwork_ = true;
        needsEventLoop_ = true;
        if (n.arguments.empty() || n.arguments.size() > 3 ||
            !n.arguments.front()) {
            // `new WebSocket(url, protocols?, options?)` (docs 04
            // §network): the URL is required. Sema reports the arity error
            // (src/std/network/sema.cpp).
            reportCodegenError(n, diagcode::kArityMismatch,
                               "new WebSocket(url, protocols?) takes one or "
                               "two arguments (three with options)");
            return "0.0";
        }
        // The protocols argument passes verbatim: the runtime overloads take
        // a joined `std::string` or an `Array<std::string>`, which is exactly
        // what a cp3 string / string[] expression lowers to. The options
        // argument lowers to the WebSocketClientOptions aggregate.
        std::string text = std::string(kRuntimeNs) + "WebSocket(" +
                           expr(*n.arguments.front());
        if (n.arguments.size() >= 2 && n.arguments[1]) {
            text += ", " + expr(*n.arguments[1]);
        }
        if (n.arguments.size() >= 3 && n.arguments[2]) {
            text += ", " + wsClientOptsText(*n.arguments[2]);
        }
        return text + ")";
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
    std::string hostText;
    std::string protocolsText;
    std::string maxPayloadText;
    std::string pmdText;
    std::string verifyText;
    std::string handleText;
    std::string backlogText;
    std::string clientTrackingText;
    for (const auto& p : literal.properties) {
        if (!p || !p->value) continue;
        const std::string key = objectKey(*p);
        if (key == "port") {
            port = expr(*p->value);
        } else if (key == "path") {
            path = expr(*p->value);
        } else if (key == "host") {
            hostText = expr(*p->value);
        } else if (key == "maxPayload") {
            maxPayloadText = expr(*p->value);
        } else if (key == "perMessageDeflate") {
            pmdText = wsPmdText(*p->value);
        } else if (key == "backlog") {
            backlogText = expr(*p->value);
        } else if (key == "clientTracking") {
            clientTrackingText = expr(*p->value);
        } else if (key == "verifyClient") {
            // Adapter: the runtime wants
            // `bool(const WebSocketVerifyInfo&)`; the cp3 arrow receives
            // that same struct (its fields read verbatim through the
            // $network:VerifyInfo table).
            const Expr& v = *p->value;
            const std::string fn = wsOptionArrow(
                v, {"const ::cp3::runtime::network::WebSocketVerifyInfo&"},
                {Type::named(TypeKind::Object, kVerifyInfo)});
            std::string call = "cp3_fn(cp3_info)";
            if (v.kind == NodeKind::ArrowFunction &&
                static_cast<const ArrowFunction&>(v).params.empty()) {
                call = "cp3_fn()";
            }
            verifyText =
                "std::function<bool(const ::cp3::runtime::network::"
                "WebSocketVerifyInfo&)>{" +
                std::string("[cp3_fn = (") + fn +
                ")](const ::cp3::runtime::network::WebSocketVerifyInfo& "
                "cp3_info) mutable { return " +
                call + "; }}";
            if (v.kind != NodeKind::ArrowFunction) verifyText = expr(v);
        } else if (key == "handleProtocols") {
            // Adapter: the runtime wants
            // `string(const std::vector<std::string>&, const HttpRequest&)`;
            // the cp3 arrow receives (protocols: string[], req), with the
            // protocol list materialized through makeArray.
            const Expr& v = *p->value;
            std::string protosCpp =
                classify(Type::array(Type::string())).cpp;
            if (protosCpp.empty()) {
                protosCpp = "::cp3::runtime::Array<std::string>";
            }
            const std::string fn = wsOptionArrow(
                v, {protosCpp, "::cp3::runtime::network::HttpRequest"},
                {Type::array(Type::string()),
                 Type::named(TypeKind::Object, kHttpRequest)});
            std::string call =
                "cp3_fn(::cp3::runtime::makeArray<std::string>(cp3_protos), "
                "cp3_req)";
            if (v.kind == NodeKind::ArrowFunction) {
                const std::size_t arity =
                    static_cast<const ArrowFunction&>(v).params.size();
                if (arity == 0) call = "cp3_fn()";
                else if (arity == 1) {
                    call = "cp3_fn(::cp3::runtime::makeArray<std::string>("
                           "cp3_protos))";
                }
            }
            handleText =
                "std::function<std::string(const std::vector<std::string>&, "
                "const ::cp3::runtime::network::HttpRequest&)>{[cp3_fn = (" +
                fn +
                ")](const std::vector<std::string>& cp3_protos, const "
                "::cp3::runtime::network::HttpRequest& cp3_req) mutable { "
                "return " +
                call + "; }}";
            if (v.kind != NodeKind::ArrowFunction) handleText = expr(v);
        } else if (key == "protocols") {
            // The runtime constructor takes `std::vector<std::string>`, but a
            // cp3 string[] lowers to `Array<std::string>` (a shared_ptr to
            // the element vector), which does not convert implicitly. Bind
            // the value to a named local first (an array literal lowers to a
            // temporary handle) and copy the elements out as a vector; a
            // null handle (an `undefined` protocols value) yields {}.
            protocolsText =
                "([&]{ const auto cp3_protos = (" + expr(*p->value) +
                "); return cp3_protos ? std::vector<std::string>(*cp3_protos)"
                " : std::vector<std::string>{}; }())";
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
    // Positional emission into the runtime constructor
    // `(port, path, tls, host, protocols, maxPayload, perMessageDeflate,
    // verifyClient, handleProtocols, backlog, clientTracking)`: a later
    // option keeps every earlier slot explicit (the runtime defaults spell
    // the same values), and with no new option present the text is exactly
    // the pre-completion shape.
    const bool hasPath = !path.empty();
    const bool hasTls = !tlsText.empty();
    const bool hasHost = !hostText.empty();
    const bool hasProtocols = !protocolsText.empty();
    const bool hasMaxPayload = !maxPayloadText.empty();
    const bool hasPmd = !pmdText.empty();
    const bool hasVerify = !verifyText.empty();
    const bool hasHandle = !handleText.empty();
    const bool hasBacklog = !backlogText.empty();
    const bool hasClientTracking = !clientTrackingText.empty();
    const bool hasAdvanced = hasPmd || hasVerify || hasHandle || hasBacklog ||
                             hasClientTracking;
    std::string text = std::string(kRuntimeNs) + "WebSocketServer(" + port;
    if (hasPath || hasTls || hasHost || hasProtocols || hasMaxPayload ||
        hasAdvanced) {
        text += ", " + (hasPath ? path : std::string("std::string(\"*\")"));
    }
    if (hasTls || hasHost || hasProtocols || hasMaxPayload || hasAdvanced) {
        text += ", " + (hasTls ? tlsText
                                : std::string(kRuntimeNs) +
                                      "tls::TlsOptions{}");
    }
    if (hasHost || hasProtocols || hasMaxPayload || hasAdvanced) {
        text += ", " + (hasHost ? hostText : std::string("std::string()"));
    }
    if (hasProtocols || hasMaxPayload || hasAdvanced) {
        text += ", " + (hasProtocols
                            ? protocolsText
                            : std::string("std::vector<std::string>{}"));
    }
    if (hasMaxPayload || hasAdvanced) {
        text += ", " + (hasMaxPayload ? maxPayloadText : std::string("0.0"));
    }
    if (hasPmd || hasVerify || hasHandle || hasBacklog || hasClientTracking) {
        text += ", " + (hasPmd ? pmdText
                               : std::string(kRuntimeNs) +
                                     "PerMessageDeflateOptions{}");
    }
    if (hasVerify || hasHandle || hasBacklog || hasClientTracking) {
        text += ", " + (hasVerify ? verifyText : std::string("nullptr"));
    }
    if (hasHandle || hasBacklog || hasClientTracking) {
        text += ", " + (hasHandle ? handleText : std::string("nullptr"));
    }
    if (hasBacklog || hasClientTracking) {
        text += ", " + (hasBacklog ? backlogText : std::string("0.0"));
    }
    if (hasClientTracking) text += ", " + clientTrackingText;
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
    // FETCH overhaul: `AbortSignal.any(signals)` (the bare-identifier static
    // spelling is dispatched in codegen_methods.cpp; this arm covers the
    // namespace-corner reach of the same helper).
    if (m.property == "any" && m.object &&
        m.object->kind == NodeKind::Identifier &&
        static_cast<const Identifier&>(*m.object).name == "AbortSignal") {
        needsNetwork_ = true;
        std::string sig = c.arguments.empty() || !c.arguments.front() ? std::string() : expr(*c.arguments.front());
        return std::string(kRuntimeNs) + "AbortSignal::any(" + sig + ")";
    }
    if (m.property == "fetch") return emitNetworkFetch(c, c.arguments);
    if (m.property == "lookup") return emitNetworkIdentifier(c, "lookup");
    if (m.property == "lookupAll") return emitNetworkIdentifier(c, "lookupAll");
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
        m.property == "text" || m.property == "raw" ||
        m.property == "multipart" || m.property == "Router" ||
        m.property == "webserver") {
        if (m.object && m.object->kind == NodeKind::Identifier &&
            static_cast<const Identifier&>(*m.object).name == "webserver") {
            return emitNetworkIdentifier(c, m.property);
        }
    }
    if (m.property == "WebSocket" || m.property == "WebSocketServer") {
        // The class-shaped namespace member: `network.WebSocket(url, protocols?)`.
        needsNetwork_ = true;
        needsEventLoop_ = true;
        if (c.arguments.empty() || !c.arguments.front()) return std::string();
        std::string text = std::string(kRuntimeNs) + m.property + "(" +
                           expr(*c.arguments.front());
        // The client protocols argument passes verbatim, like `new WebSocket`;
        // the options argument lowers like the `new` form's third argument.
        if (m.property == "WebSocket" && c.arguments.size() >= 2 &&
            c.arguments[1]) {
            text += ", " + expr(*c.arguments[1]);
        }
        if (m.property == "WebSocket" && c.arguments.size() >= 3 &&
            c.arguments[2]) {
            text += ", " + wsClientOptionsText(
                               *c.arguments[2],
                               [this](const Expr& e) { return expr(e); },
                               [this](const Expr& e) { return effectiveType(e); },
                               [this](const Expr& e, const std::string& msg) {
                                   reportTypeError(e, msg);
                               });
        }
        return text + ")";
    }
    return std::string();
}

}  // namespace cp3
