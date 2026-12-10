// =============================================================================
// src/std/network/sema.cpp - `std/network` surface typing.
//
// OWNERSHIP: the std/network family (src/std/network/**). Two shapes reach this file:
//   * the namespace corner (`network.fetch(...)`, the std_check.cpp row) and
//   * the documented named imports (`import { fetch, createServer, WebSocket,
//     WebSocketServer, createTcpServer, connectTcp, ... } from "std/network"`),
//     which are ambient bindings, so their call and construct sites are typed
//     here (call_check.cpp and expr_check.cpp hook
//     `tryInferNetworkCall` / `inferNetworkConstruct`).
//
// Marker objects carry a `$network:` name and one closed field table. The
// Field rows below are the supported member set (docs 04 §network); the
// member checker and editor completion consume those same rows, so a typo is
// diagnosed and completion stays in sync. The Map-shaped rows name the landed
// `Map<string, string>`
// (std/collections) and `arrayBuffer` promises the landed `Buffer`.
// Marker names are shared with codegen (src/std/network/codegen.cpp), which
// uses them to decide which receivers it lowers.
// =============================================================================
#include "detail/analyzer.h"

#include <charconv>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/std_integer.hpp"

namespace cp3 {

namespace {

/// A numeric `threads` literal, including a negated one (`-1` parses as a
/// unary expression, not a NumberLiteral).
bool literalThreadCount(const Expr& e, double& out) {
    if (e.kind == NodeKind::NumberLiteral) {
        out = static_cast<const NumberLiteral&>(e).value;
        return true;
    }
    if (e.kind == NodeKind::UnaryExpr) {
        const auto& unary = static_cast<const UnaryExpr&>(e);
        if (unary.op == UnaryOp::Negate && unary.operand &&
            unary.operand->kind == NodeKind::NumberLiteral) {
            out = -static_cast<const NumberLiteral&>(*unary.operand).value;
            return true;
        }
    }
    return false;
}

const char* const kFetchResponse = "$network:FetchResponse";
const char* const kHttpRequest = "$network:HttpRequest";
const char* const kHttpResponse = "$network:HttpResponse";
const char* const kHttpServer = "$network:HttpServer";
const char* const kHttpNext = "$network:Next";
const char* const kWebSocket = "$network:WebSocket";
const char* const kWebSocketServer = "$network:WebSocketServer";
const char* const kVerifyInfo = "$network:VerifyInfo";
const char* const kTlsOptions = "$network:TlsOptions";
// Ledger L (appended): Headers/Request/Response/FormData/AbortSignal markers.
const char* const kHeaders = "$network:Headers";
const char* const kRequest = "$network:Request";
const char* const kResponse = "$network:Response";
const char* const kFormData = "$network:FormData";
const char* const kAbortSignal = "$network:AbortSignal";
// FETCH overhaul: AbortController + the unified body-stream handle.
const char* const kAbortController = "$network:AbortController";
const char* const kFetchBodyStream = "$network:FetchBodyStream";
// webserver agents (pasted): router / routing / errors.
const char* const kRouter = "$network:Router";
const char* const kRoute = "$network:Route";
const char* const kRouteChain = "$network:RouteChain";
const char* const kwebserverApp = "$network:webserverApp";
const char* const kHttpError = "$network:HttpError";
// Raw-socket families (src/std/network/{tcp,udp,tls}): markers shared with
// codegen.cpp, which emits the lowering and the #include rows.
const char* const kTcpSocket = "$network:TcpSocket";
const char* const kTcpServer = "$network:TcpServer";
const char* const kUdpSocket = "$network:UdpSocket";
const char* const kUdpRemoteInfo = "$network:UdpRemoteInfo";
const char* const kTlsSocket = "$network:TlsSocket";
const char* const kTlsServer = "$network:TlsServer";

/// `Map<string, string>` (std/collections): the documented shape of the
/// request/fetch headers, route params and query string.
Type stringMap() {
    Type map(TypeKind::Class, "Map");
    map.parts.push_back(Type::string());
    map.parts.push_back(Type::string());
    return map;
}

/// The nominal std/data `Buffer` (src/std/data/sema.cpp).
Type bufferType() { return byteBufferType(); }

/// The nominal std/data `Blob`/`File` (the buffer family's classify helpers,
/// scopes.h): `res.blob()` promises a Blob; FormData values may be Files.
Type blobType() { return byteBlobType(); }
Type fileType() { return byteFileType(); }

/// The `[K, V]` entry tuple of an `entries()` array: the canonical
/// `$mapEntry` label (std/collections sema), so codegen spells the element
/// as the runtime `std::pair<K, V>`.
Type mapEntryType(const Type& key, const Type& value) {
    Type t(TypeKind::Object, "$mapEntry");
    t.parts.push_back(key);
    t.parts.push_back(value);
    return t;
}

/// `(p0, p1, ...) => void` with permissive parameters, used for callback
/// surfaces that do not yet have a declared parameter model (such as generic
/// WebSocket event listeners). HTTP handlers use their explicit marker types.
std::vector<Type> permissiveParams(std::size_t arity) {
    return std::vector<Type>(arity, ambient());
}

Type callbackOf(std::size_t arity) {
    return Type::function(permissiveParams(arity), Type::voidType());
}

Type networkValue(const char* name) { return Type(TypeKind::Object, name); }

Type httpRouteHandler() {
    return Type::function({networkValue(kHttpRequest), networkValue(kHttpResponse)},
                          Type::voidType());
}

Type httpMiddleware() {
    Type next = Type::function({}, promiseOf(Type::voidType()));
    // Keep this callable-shaped for CP3's call checker, while codegen uses the
    // network callback context to lower the parameter as runtime::network::Next.
    next.name = kHttpNext;
    return Type::function({networkValue(kHttpRequest), networkValue(kHttpResponse),
                           next},
                          Type::voidType());
}

Type eventListener() { return callbackOf(2); }

// Ledger L (appended): `app.onError((err, req, res) => ...)` handler type.
// `err` is ambient (the runtime passes a Thrown); req/res are typed so member
// calls inside the body resolve.
Type httpErrorHandler() {
    return Type::function({ambient(), networkValue(kHttpRequest), networkValue(kHttpResponse)},
                          Type::voidType());
}

// -----------------------------------------------------------------------------
// The documented field rows per receiver (docs 04 §network). These rows are
// the source of truth for typing, completion and diagnostics; `networkObjectMember`
// hands each accepted read its row type. SEAM comments mark the still-blocked
// swap point (the fs ReadStream body).
// -----------------------------------------------------------------------------
/// The unified fetch `Response` surface: `fetch` fulfils with this marker
/// (the runtime class keeps the C++ name `FetchResponse`), and `new Response`
/// constructs the same shape. `networkFieldsFor(kFetchResponse)` aliases this
/// table for annotation compatibility.
std::vector<Field> responseFields(TypeSystem ts) {
    return {
        Field{"ok", Type::boolean(), false},
        Field{"status", stdIntegerType(StdIntegerKind::Status, ts), false},
        Field{"statusText", Type::string(), false},
        // The Fetch `Headers` object (case-insensitive); the runtime fills it
        // from the response header block in parseHead (runtime_fetch.cpp).
        Field{"headers", networkValue(kHeaders), false},
        Field{"url", Type::string(), false},
        Field{"redirected", Type::boolean(), false},
        Field{"type", Type::string(), false},
        // The streaming body handle (`bodyStream()` at the runtime).
        Field{"body", networkValue(kFetchBodyStream), false},
        Field{"text", Type::function({}, promiseOf(Type::string())), false},
        // SEAM(json): non-scalar T is routed through the json reification at
        // codegen (networkTypeArgsText / the record arm); the
        // `tryInferNetworkMemberCall` hook substitutes the explicit T here.
        Field{"json", Type::function({}, promiseOf(ambient())), false},
        // The landed std/data `Buffer`.
        Field{"arrayBuffer", Type::function({}, promiseOf(bufferType())), false},
        Field{"blob", Type::function({}, promiseOf(blobType())), false},
        Field{"bytes", Type::function({}, promiseOf(bufferType())), false},
        Field{"formData", Type::function({}, promiseOf(networkValue(kFormData))), false},
        Field{"clone", Type::function({}, networkValue(kResponse)), false},
    };
}

/// Legacy alias: the fetch-returned response carries the unified table.
std::vector<Field> fetchResponseFields(TypeSystem ts) {
    return responseFields(ts);
}

std::vector<Field> httpRequestFields() {
    return {
        Field{"method", Type::string(), false},
        Field{"path", Type::string(), false},
        // The three Map<string, string> fields; the server fills them in
        // onRequest (runtime_server.cpp) from the native query string, the
        // header block and the matched `:name` route params.
        Field{"params", stringMap(), false},
        Field{"query", stringMap(), false},
        Field{"headers", stringMap(), false},
        // Parsed from the `Cookie` header.
        Field{"cookies", stringMap(), false},
        // Cookie agent: verified signed cookies.
        Field{"signedCookies", stringMap(), false},
        // Router agent: mount-path reads.
        Field{"baseUrl", Type::string(), false},
        Field{"originalUrl", Type::string(), false},
        // The remote address as text.
        Field{"ip", Type::string(), false},
        // Settings family: trust-proxy protocol ("http" unless a trusted
        // X-Forwarded-Proto was applied by the config trustProxy glue).
        Field{"protocol", Type::string(), false},
        // The streaming request body (dispatch at headers time; buffered
        // readers await its completion — see HttpRequest in network.hpp).
        Field{"body", networkValue(kFetchBodyStream), false},
        Field{"text", Type::function({}, promiseOf(Type::string())), false},
        Field{"json", Type::function({}, promiseOf(ambient())), false},
        // Multipart/urlencoded readers (parsed on demand or by multipart()).
        Field{"formData",
              Type::function({}, promiseOf(networkValue(kFormData))), false},
        // The cp3 surface is `File` (an empty-name File when the part is
        // absent): the generator's optional<class> member access does not
        // dereference yet (the same classify gap as the FormData value
        // union print), so codegen unwraps the runtime optional and the
        // sentinel distinguishes missing parts (`file.name === ""`).
        Field{"file",
              Type::function({Type::string()}, fileType()),
              false},
    };
}

std::vector<Field> httpResponseFields(TypeSystem ts) {
    const Type status = stdIntegerType(StdIntegerKind::Status, ts);
    return {
        // `status` / `header` chain; the terminal writers return nothing.
        Field{"status",
              Type::function({status}, networkValue(kHttpResponse)), false},
        Field{"header",
              Type::function({Type::string(), Type::string()},
                             networkValue(kHttpResponse)), false},
        Field{"text",
              withOptionalTail(Type::function({Type::string(), status},
                                              Type::voidType())), false},
        // `res.json(payload)`: a scalar spells directly, an object/array
        // literal lowers to the json dynamic value tree (codegen_methods.cpp),
        // and a reified interface goes through the record tables.
        // `res.json()` / `res.json(payload)` / `res.json(payload, status)`:
        // the generic writer form takes no value argument at all, so the
        // payload is optional together with the status.
        Field{"json",
              withOptionalTail2(Type::function({Type::unknown(), status},
                                               Type::voidType())), false},
        // `res.send(payload?)`: payload-typed (string -> html, Buffer ->
        // bytes, object/array -> JSON, number -> pinned status+empty body).
        Field{"send",
              withOptionalTail(Type::function({Type::unknown()}, Type::voidType())),
              false},
        // `res.sendStatus(code)`: status + reason-phrase body.
        Field{"sendStatus",
              Type::function({status}, Type::voidType()), false},
        // `res.jsonp(payload, status?)`: like json, callback-wrapped when
        // the query carries `callback`.
        Field{"jsonp",
              withOptionalTail(Type::function({Type::unknown(), status},
                                               Type::voidType())),
              false},
        // `res.statusMessage`: writable reason phrase.
        Field{"statusMessage", Type::string(), false},
        Field{"redirect",
              withOptionalTail(
                  Type::function({Type::string(), status}, Type::voidType())),
              false},
        Field{"sendFile", Type::function({Type::string()}, Type::voidType()),
              false},
        Field{"cookie",
              withOptionalTail2(Type::function(
                  {Type::string(), Type::string(), Type::unknown()},
                  networkValue(kHttpResponse))),
              false},
        Field{"write",
              Type::function({Type::unionOf({Type::string(), bufferType()})},
                             Type::voidType()), false},
        Field{"end", Type::function({}, Type::voidType()), false},
        Field{"flush", Type::function({}, Type::voidType()), false},
        // Cookie agent.
        Field{"clearCookie",
              withOptionalTail(Type::function(
                  {Type::string(), Type::unknown()},
                  networkValue(kHttpResponse))),
              false},
        // Response agent (§3a): chainable header helpers + terminals.
        Field{"set",
              withOptionalTail(Type::function(
                  {Type::unknown(), Type::unknown()},
                  networkValue(kHttpResponse))),
              false},
        Field{"append",
              Type::function({Type::string(), Type::string()},
                             networkValue(kHttpResponse)),
              false},
        Field{"get",
              Type::function({Type::string()}, Type::string()),
              false},
        Field{"type",
              Type::function({Type::string()}, networkValue(kHttpResponse)),
              false},
        Field{"format",
              Type::function({Type::unknown()}, Type::voidType()),
              false},
        Field{"render",
              withOptionalTail(Type::function(
                  {Type::string(), Type::unknown()}, Type::voidType())),
              false},
        Field{"download",
              withOptionalTail(Type::function(
                  {Type::string(), Type::string()}, Type::voidType())),
              false},
        Field{"attach",
              Type::function({Type::string()}, networkValue(kHttpResponse)),
              false},
        Field{"links",
              Type::function({Type::unknown()}, networkValue(kHttpResponse)),
              false},
        Field{"location",
              Type::function({Type::string()}, networkValue(kHttpResponse)),
              false},
        Field{"vary",
              Type::function({Type::unknown()}, networkValue(kHttpResponse)),
              false},
        Field{"headersSent", Type::boolean(), false},
    };
}

std::vector<Field> httpServerFields(TypeSystem ts) {
    std::vector<Field> fields;
    const Type route = httpRouteHandler();
    // The documented four verbs plus the webserver-style extras the runtime grew
    // so this table stays truthful; codegen maps the cp3 `delete` onto the
    // runtime `del` member (`delete` is a C++ keyword).
    const Type pathOrPaths =
        Type::unionOf({Type::string(), Type::array(Type::string())});
    for (const char* verb : {"get", "post", "put", "delete", "patch", "head", "options",
                             "any"}) {
        fields.push_back(Field{verb, Type::function({pathOrPaths, route}, Type::voidType()),
                               false});
    }
    fields.push_back(Field{"use", Type::function({httpMiddleware()}, Type::voidType()),
                           false});
    // Express-completion: sub-app mounting (`app.use(sub)` / `app.use(prefix, sub)`).
    fields.push_back(Field{"use",
                           Type::function({networkValue(kHttpServer)},
                                          Type::voidType()), false});
    fields.push_back(Field{"use",
                           Type::function({Type::string(),
                                           networkValue(kHttpServer)},
                                          Type::voidType()), false});
    // Router agent [S7]: app-mount spellings.
    fields.push_back(Field{"use",
                           Type::function({networkValue(kRouter)},
                                          Type::voidType()), false});
    fields.push_back(Field{"use",
                           Type::function({Type::string(),
                                           networkValue(kRouter)},
                                          Type::voidType()), false});
    // Middleware agent: app.use("/api", mw) mount form.
    fields.push_back(Field{"use",
                           Type::function({Type::string(), httpMiddleware()},
                                          Type::voidType()), false});
    // Cookie agent: app.set(name, value) chainable ("secret" lowered).
    fields.push_back(Field{"set",
                           Type::function({Type::string(), Type::unknown()},
                                          networkValue(kHttpServer)),
                           false});
    // Regex-routing agent: app settings.
    fields.push_back(Field{"enable",
                           Type::function({Type::string()}, networkValue(kHttpServer)),
                           false});
    fields.push_back(Field{"disable",
                           Type::function({Type::string()}, networkValue(kHttpServer)),
                           false});
    fields.push_back(Field{"enabled", Type::function({Type::string()}, Type::boolean()), false});
    fields.push_back(Field{"disabled", Type::function({Type::string()}, Type::boolean()), false});
    // Routing agent: all / route / param.
    fields.push_back(Field{"all", Type::function({Type::string(), route}, Type::voidType()), false});
    fields.push_back(Field{"route", Type::function({Type::string()}, networkValue(kRouteChain)), false});
    fields.push_back(Field{"param",
                           Type::function({Type::string(),
                                           Type::function({networkValue(kHttpRequest),
                                                           networkValue(kHttpResponse),
                                                           Type(TypeKind::Object, kHttpNext),
                                                           Type::string()},
                                                          Type::voidType())},
                                          Type::voidType()), false});
    // Ledger L (appended): `app.onError((err, req, res) => ...)`.
    fields.push_back(Field{"onError", Type::function({httpErrorHandler()}, Type::voidType()),
                           false});
    fields.push_back(
        Field{"listen",
              withOptionalTail(Type::function(
                  {stdIntegerType(StdIntegerKind::Port, ts), callbackOf(0)},
                  Type::voidType())),
              false});
    // Express-completion listen forms: (port, host, callback?) and
    // (port, host, backlog, callback?). Typed by the member-call hook too.
    fields.push_back(
        Field{"listen",
              withOptionalTail(Type::function(
                  {stdIntegerType(StdIntegerKind::Port, ts), Type::string(),
                   callbackOf(0)},
                  Type::voidType())),
              false});
    fields.push_back(
        Field{"listen",
              withOptionalTail(Type::function(
                  {stdIntegerType(StdIntegerKind::Port, ts), Type::string(),
                   Type::number(), callbackOf(0)},
                  Type::voidType())),
              false});
    // Discovery: bound port, listening/error events, mount path.
    fields.push_back(Field{"addressPort",
                           Type::function({}, stdIntegerType(StdIntegerKind::Port, ts)),
                           false});
    fields.push_back(Field{"on",
                           Type::function({Type::string(), callbackOf(0)},
                                          Type::voidType()), false});
    fields.push_back(Field{"on",
                           Type::function({Type::string(),
                                           Type::function({Type::string()},
                                                          Type::voidType())},
                                          Type::voidType()), false});
    fields.push_back(Field{"path", Type::function({}, Type::string()), false});
    fields.push_back(Field{"mountpath", Type::string(), false});
    // Graceful close: `close(callback?)` drains in-flight requests; a
    // second close() while draining force-closes.
    fields.push_back(Field{"close",
                           withOptionalTail(Type::function({callbackOf(0)},
                                                           Type::voidType())),
                           false});
    fields.push_back(Field{"closeIdleConnections",
                           Type::function({}, Type::voidType()), false});
    return fields;
}

// Router agent [S2] (pasted from sema_router.cpp).
std::vector<Field> routerFields(TypeSystem ts) {
    std::vector<Field> fields;
    const Type route = httpRouteHandler();
    const Type pathOrPaths =
        Type::unionOf({Type::string(), Type::array(Type::string())});
    for (const char* verb : {"get", "post", "put", "delete", "patch", "head",
                             "options", "all"}) {
        fields.push_back(Field{verb, Type::function({pathOrPaths, route}, Type::voidType()),
                               false});
    }
    const Type router = networkValue(kRouter);
    fields.push_back(Field{"use",
                           Type::function({httpMiddleware()}, Type::voidType()), false});
    fields.push_back(Field{"use",
                           Type::function({Type::string(), httpMiddleware()},
                                          Type::voidType()), false});
    fields.push_back(Field{"use",
                           Type::function({Type::string(), router},
                                          Type::voidType()), false});
    fields.push_back(Field{"use",
                           Type::function({router}, Type::voidType()), false});
    fields.push_back(Field{"param",
                           Type::function(
                               {Type::string(),
                                Type::function({networkValue(kHttpRequest),
                                                networkValue(kHttpResponse),
                                                Type(TypeKind::Object, kHttpNext),
                                                Type::string()},
                                               Type::voidType())},
                               Type::voidType()), false});
    fields.push_back(Field{"route",
                           Type::function({Type::string()}, networkValue(kRoute)),
                           false});
    fields.push_back(Field{"handle",
                           Type::function(
                               {networkValue(kHttpRequest),
                                networkValue(kHttpResponse),
                                Type(TypeKind::Object, kHttpNext)},
                               promiseOf(Type::voidType())), false});
    fields.push_back(Field{"handler",
                           Type::function({}, httpMiddleware()), false});
    fields.push_back(Field{"mountMiddleware",
                           Type::function({Type::string()}, httpMiddleware()),
                           false});
    (void)ts;
    return fields;
}

std::vector<Field> routeFields() {
    std::vector<Field> fields;
    const Type route = httpRouteHandler();
    for (const char* verb : {"get", "post", "put", "delete", "patch", "head",
                             "options", "all"}) {
        fields.push_back(
            Field{verb, Type::function({route}, networkValue(kRoute)), false});
    }
    return fields;
}

// Routing agent (pasted from sema_routing.cpp): RouteChain verbs return the chain.
std::vector<Field> routeChainFields() {
    std::vector<Field> fields;
    Type handlerArray = Type(TypeKind::Array, "Array");
    handlerArray.parts.push_back(httpRouteHandler());
    const Type handlerList = Type::unionOf({httpRouteHandler(), handlerArray});
    const Type chain = networkValue(kRouteChain);
    for (const char* verb : {"get", "post", "put", "delete", "patch", "head",
                             "options", "all"}) {
        fields.push_back(Field{verb, Type::function({handlerList}, chain), false});
    }
    return fields;
}

// Errors agent (pasted from sema_errors.cpp): HttpError fields.
std::vector<Field> httpErrorFields(TypeSystem ts) {
    const Type status = stdIntegerType(StdIntegerKind::Status, ts);
    return {
        Field{"status", status, false},
        Field{"statusCode", status, false},
        Field{"expose", Type::boolean(), false},
        Field{"message", Type::string(), false},
        Field{"code", Type::string(), false},
        Field{"stack", Type::string(), false},
    };
}

std::vector<Field> webSocketFields() {
    return {
        Field{"on", Type::function({Type::string(), eventListener()}, Type::voidType()),
              false},
        // `send(data: string | Buffer)` (docs 04 §network): the landed
        // std/data type joins the string arm, exactly like the crypto
        // hash inputs (src/std/crypto/sema.cpp).
        Field{"send",
              Type::function({Type::unionOf({Type::string(), bufferType()})},
                             Type::voidType()),
              false},
        Field{"close", withOptionalTail2(callbackOf(2)), false},
        // WebSocket completion: connection-state reads lower to the runtime
        // accessor calls (readyState()/url()/protocol()/bufferedAmount()),
        // the CONNECTING/OPEN/CLOSING/CLOSED constants are the runtime
        // `static constexpr` values reached through the instance, and
        // ping/pong take an optional string|Buffer payload.
        Field{"readyState", Type::number(), false},
        Field{"url", Type::string(), false},
        Field{"protocol", Type::string(), false},
        Field{"extensions", Type::string(), false},
        Field{"bufferedAmount", Type::number(), false},
        Field{"CONNECTING", Type::number(), false},
        Field{"OPEN", Type::number(), false},
        Field{"CLOSING", Type::number(), false},
        Field{"CLOSED", Type::number(), false},
        Field{"ping",
              withOptionalTail(Type::function(
                  {Type::unionOf({Type::string(), bufferType()})},
                  Type::voidType())),
              false},
        Field{"pong",
              withOptionalTail(Type::function(
                  {Type::unionOf({Type::string(), bufferType()})},
                  Type::voidType())),
              false},
        Field{"terminate", Type::function({}, Type::voidType()), false},
    };
}

/// `$network:TlsOptions` fields (`tls({...})` produces this type).
std::vector<Field> tlsOptionsFields() {
    return {
        Field{"cert", Type::string(), false},
        Field{"key", Type::string(), false},
        Field{"ca", Type::string(), false},
        Field{"passphrase", Type::string(), false},
        Field{"minProtocol", Type::string(), false},
        Field{"servername", Type::string(), false},
        Field{"rejectUnauthorized", Type::boolean(), false},
        Field{"checkServerIdentity", Type::boolean(), false},
    };
}

/// `$network:VerifyInfo`: the argument a `verifyClient` callback receives
/// (`info.origin` / `info.secure` / `info.req`, docs 13 §network).
std::vector<Field> verifyInfoFields() {
    return {
        Field{"origin", Type::string(), false},
        Field{"secure", Type::boolean(), false},
        Field{"req", networkValue(kHttpRequest), false},
    };
}

std::vector<Field> webSocketServerFields() {
    return {
        Field{"on", Type::function({Type::string(), eventListener()}, Type::voidType()),
              false},
        Field{"close", Type::function({}, Type::voidType()), false},
        // WebSocket completion: `clients()` hands back the live connections
        // as WebSocket values; `port()` is the bound port. (Indexing the
        // array works because the array-element gate spells
        // `$network:WebSocket` as the runtime `WebSocket` value type -
        // see arrayElementInfo in detail/generator/family.h.)
        Field{"clients",
              Type::function({}, Type::array(networkValue(kWebSocket))),
              false},
        Field{"port", Type::function({}, Type::number()), false},
    };
}

// Raw-socket field rows (TCP / UDP / TLS). The port members are semantic
// widths under the native type systems (std_integer.hpp); typescript keeps
// `number`, exactly like the HTTP status/port rows.
std::vector<Field> tcpSocketFields(TypeSystem ts) {
    return {
        Field{"on", Type::function({Type::string(), eventListener()}, Type::voidType()),
              false},
        Field{"write",
              Type::function({Type::unionOf({Type::string(), bufferType()})},
                             Type::boolean()),
              false},
        Field{"end",
              withOptionalTail(Type::function(
                  {Type::unionOf({Type::string(), bufferType()})},
                  Type::voidType())),
              false},
        Field{"close", Type::function({}, Type::voidType()), false},
        Field{"pause", Type::function({}, Type::voidType()), false},
        Field{"resume", Type::function({}, Type::voidType()), false},
        Field{"isPaused", Type::function({}, Type::boolean()), false},
        Field{"isClosed", Type::function({}, Type::boolean()), false},
        Field{"isConnected", Type::function({}, Type::boolean()), false},
        Field{"bufferedBytes",
              Type::function(
                  {}, stdIntegerType(StdIntegerKind::FileSize, ts)),
              false},
        Field{"remoteAddress", Type::function({}, Type::string()), false},
        Field{"localAddress", Type::function({}, Type::string()), false},
        Field{"remotePort",
              Type::function({}, stdIntegerType(StdIntegerKind::Port, ts)), false},
        Field{"localPort",
              Type::function({}, stdIntegerType(StdIntegerKind::Port, ts)), false},
    };
}
std::vector<Field> tcpServerFields(TypeSystem ts) {
    return {
        Field{"on", Type::function({Type::string(), eventListener()}, Type::voidType()),
              false},
        Field{"listen",
              withOptionalTail2(Type::function(
                  {stdIntegerType(StdIntegerKind::Port, ts),
                   Type::unionOf({Type::string(), callbackOf(0)}),
                   callbackOf(0)},
                  Type::voidType())),
              false},
        Field{"close", Type::function({}, Type::voidType()), false},
        Field{"listening", Type::function({}, Type::boolean()), false},
        Field{"addressPort",
              Type::function({}, stdIntegerType(StdIntegerKind::Port, ts)), false},
        Field{"connectionCount",
              Type::function(
                  {}, stdIntegerType(StdIntegerKind::Count, ts)),
              false},
    };
}
std::vector<Field> udpSocketFields(TypeSystem ts) {
    return {
        Field{"on", Type::function({Type::string(), eventListener()}, Type::voidType()),
              false},
        Field{"send",
              Type::function({Type::unionOf({bufferType(), Type::string()}),
                              stdIntegerType(StdIntegerKind::Port, ts),
                              Type::string()},
                             Type::voidType()),
              false},
        Field{"bind",
              withOptionalTail2(Type::function(
                  {stdIntegerType(StdIntegerKind::Port, ts),
                   Type::unionOf({Type::string(), callbackOf(0)}),
                   callbackOf(0)},
                  Type::voidType())),
              false},
        Field{"close", Type::function({}, Type::voidType()), false},
        Field{"bound", Type::function({}, Type::boolean()), false},
        Field{"address", Type::function({}, networkValue(kUdpRemoteInfo)), false},
    };
}
std::vector<Field> udpRemoteInfoFields(TypeSystem ts) {
    return {
        Field{"address", Type::string(), false},
        Field{"port", stdIntegerType(StdIntegerKind::Port, ts), false},
        Field{"family", Type::string(), false},
    };
}
std::vector<Field> tlsSocketFields(TypeSystem ts) {
    return {
        Field{"on", Type::function({Type::string(), eventListener()}, Type::voidType()),
              false},
        Field{"write",
              Type::function({Type::unionOf({Type::string(), bufferType()})},
                             Type::boolean()),
              false},
        Field{"end",
              withOptionalTail(Type::function(
                  {Type::unionOf({Type::string(), bufferType()})},
                  Type::voidType())),
              false},
        Field{"destroy",
              withOptionalTail(Type::function({ambient()}, Type::voidType())), false},
        Field{"close", Type::function({}, Type::voidType()), false},
        Field{"pause", Type::function({}, Type::voidType()), false},
        Field{"resume", Type::function({}, Type::voidType()), false},
        Field{"setTimeout",
              withOptionalTail(Type::function({Type::number(), callbackOf(0)},
                                              Type::voidType())),
              false},
        Field{"setNoDelay", Type::function({Type::boolean()}, Type::voidType()), false},
        Field{"setKeepAlive",
              withOptionalTail(Type::function({Type::boolean(), Type::number()},
                                              Type::voidType())),
              false},
        // TLS-only surface.
        Field{"connecting", Type::function({}, Type::boolean()), false},
        Field{"destroyed", Type::function({}, Type::boolean()), false},
        Field{"readable", Type::function({}, Type::boolean()), false},
        Field{"readableEnded", Type::function({}, Type::boolean()), false},
        Field{"writable", Type::function({}, Type::boolean()), false},
        Field{"writableEnded", Type::function({}, Type::boolean()), false},
        Field{"connect",
              withOptionalTail(Type::function(
                  {stdIntegerType(StdIntegerKind::Port, ts), Type::string()},
                  Type::voidType())),
              false},
        Field{"remoteAddress", Type::function({}, Type::string()), false},
        Field{"localAddress", Type::function({}, Type::string()), false},
        Field{"remotePort",
              Type::function({}, stdIntegerType(StdIntegerKind::Port, ts)), false},
        Field{"localPort",
              Type::function({}, stdIntegerType(StdIntegerKind::Port, ts)), false},
        Field{"bytesRead",
              Type::function(
                  {}, stdIntegerType(StdIntegerKind::FileSize, ts)),
              false},
        Field{"bytesWritten",
              Type::function(
                  {}, stdIntegerType(StdIntegerKind::FileSize, ts)),
              false},
        Field{"authorized", Type::function({}, Type::boolean()), false},
        Field{"encrypted", Type::function({}, Type::boolean()), false},
        Field{"alpnProtocol", Type::function({}, Type::string()), false},
        Field{"servername", Type::function({}, Type::string()), false},
        Field{"getProtocol", Type::function({}, Type::string()), false},
        Field{"getCipher", Type::function({}, ambient()), false},
        Field{"getPeerCertificate",
              withOptionalTail(Type::function({Type::boolean()}, ambient())), false},
        Field{"setMaxSendFragment",
              Type::function(
                  {stdIntegerType(StdIntegerKind::Length, ts)},
                  Type::voidType()),
              false},
        Field{"getMaxSendFragment",
              Type::function(
                  {}, stdIntegerType(StdIntegerKind::Length, ts)),
              false},
    };
}
std::vector<Field> tlsServerFields(TypeSystem ts) {
    return {
        Field{"on", Type::function({Type::string(), eventListener()}, Type::voidType()),
              false},
        Field{"listen",
              withOptionalTail2(Type::function(
                  {stdIntegerType(StdIntegerKind::Port, ts),
                   Type::unionOf({Type::string(), callbackOf(0)}),
                   callbackOf(0)},
                  Type::voidType())),
              false},
        Field{"close",
              withOptionalTail(Type::function({callbackOf(0)}, Type::voidType())), false},
        Field{"addressPort",
              Type::function({}, stdIntegerType(StdIntegerKind::Port, ts)), false},
    };
}

/// `$network:RangeSpec` fields (`req.range(size)` elements).
std::vector<Field> rangeSpecFields() {
    return {
        Field{"start", Type::number(), false},
        Field{"end", Type::number(), false},
    };
}

// Ledger L (appended) field rows.
std::vector<Field> headersFields() {
    const Type fn2 = Type::function({Type::string(), Type::string()}, Type::voidType());
    const Type headerCb = Type::function(
        {Type::string(), Type::string(), networkValue(kHeaders)}, Type::voidType());
    return {
        Field{"get", Type::function({Type::string()}, Type::string()), false},
        Field{"has", Type::function({Type::string()}, Type::boolean()), false},
        Field{"set", fn2, false},
        Field{"append", fn2, false},
        Field{"delete", Type::function({Type::string()}, Type::voidType()), false},
        Field{"toMap", Type::function({}, stringMap()), false},
        Field{"entries",
              Type::function({}, Type::array(mapEntryType(Type::string(), Type::string()))),
              false},
        Field{"keys", Type::function({}, Type::array(Type::string())), false},
        Field{"values", Type::function({}, Type::array(Type::string())), false},
        Field{"getSetCookie", Type::function({}, Type::array(Type::string())), false},
        Field{"forEach", Type::function({headerCb}, Type::voidType()), false},
    };
}
std::vector<Field> formDataFields() {
    // A form value: text, raw bytes, a Blob, or a File (with name/metadata).
    const Type value = Type::unionOf(
        {Type::string(), bufferType(), blobType(), fileType()});
    // `append`/`set` take the value union plus an optional filename tail
    // (the filename arm applies to the Blob/File/Buffer overloads).
    const Type appendSig = withOptionalTail(
        Type::function({Type::string(), value, Type::string()}, Type::voidType()));
    const Type getValue = Type::unionOf(
        {Type::string(), blobType(), fileType(), Type::undefined()});
    const Type entryCb = Type::function({Type::string(), value}, Type::voidType());
    return {
        Field{"append", appendSig, false},
        Field{"get", Type::function({Type::string()}, getValue), false},
        Field{"getAll", Type::function({Type::string()}, Type::array(value)), false},
        Field{"has", Type::function({Type::string()}, Type::boolean()), false},
        Field{"set", appendSig, false},
        Field{"delete", Type::function({Type::string()}, Type::voidType()), false},
        Field{"entries",
              Type::function({}, Type::array(mapEntryType(Type::string(), value))),
              false},
        Field{"keys", Type::function({}, Type::array(Type::string())), false},
        Field{"values", Type::function({}, Type::array(value)), false},
        Field{"forEach", Type::function({entryCb}, Type::voidType()), false},
    };
}
std::vector<Field> abortSignalFields() {
    return {
        Field{"aborted", Type::boolean(), false},
        Field{"reason", Type::string(), false},
        // `signal.onabort = fn`: typed here so the assignment checks; the
        // codegen hook (`setOnAbort`) lives in assignment.cpp (see report).
        Field{"onabort", callbackOf(0), false},
        Field{"throwIfAborted", Type::function({}, Type::voidType()), false},
        Field{"addEventListener",
              Type::function({Type::string(), callbackOf(0)}, Type::voidType()),
              false},
        Field{"timeout", Type::function({Type::number()}, networkValue(kAbortSignal)), false},
        Field{"any",
              Type::function({Type::array(networkValue(kAbortSignal))},
                             networkValue(kAbortSignal)),
              false},
    };
}
std::vector<Field> abortControllerFields() {
    return {
        Field{"signal", networkValue(kAbortSignal), false},
        Field{"abort",
              withOptionalTail(Type::function({Type::string()}, Type::voidType())),
              false},
    };
}
std::vector<Field> fetchBodyStreamFields() {
    return {
        Field{"on", Type::function({Type::string(), eventListener()}, Type::voidType()),
              false},
        Field{"cancel", Type::function({}, Type::voidType()), false},
    };
}
std::vector<Field> requestFields() {
    return {
        Field{"url", Type::string(), false},
        Field{"method", Type::string(), false},
        Field{"headers", networkValue(kHeaders), false},
        Field{"signal", networkValue(kAbortSignal), false},
        Field{"mode", Type::string(), false},
        Field{"credentials", Type::string(), false},
        Field{"cache", Type::string(), false},
        Field{"redirect", Type::string(), false},
        Field{"referrer", Type::string(), false},
        Field{"integrity", Type::string(), false},
        Field{"keepalive", Type::boolean(), false},
        Field{"bodyUsed", Type::boolean(), false},
        Field{"body", networkValue(kFetchBodyStream), false},
        Field{"text", Type::function({}, promiseOf(Type::string())), false},
        Field{"json", Type::function({}, promiseOf(ambient())), false},
        Field{"arrayBuffer", Type::function({}, promiseOf(bufferType())), false},
        Field{"blob", Type::function({}, promiseOf(blobType())), false},
        Field{"bytes", Type::function({}, promiseOf(bufferType())), false},
        Field{"formData", Type::function({}, promiseOf(networkValue(kFormData))), false},
        Field{"clone", Type::function({}, networkValue(kRequest)), false},
    };
}

/// The documented field rows of one marker table, or {} when `name` is not a
/// network marker. Shared by `networkObjectType` (the marker itself) and
/// `networkObjectMember` (one documented read).
std::vector<Field> networkFieldsFor(const std::string& name, TypeSystem ts) {
    if (name == kFetchResponse) return fetchResponseFields(ts);
    if (name == kHttpRequest) return httpRequestFields();
    if (name == kHttpResponse) return httpResponseFields(ts);
    if (name == kHttpServer) return httpServerFields(ts);
    if (name == kWebSocket) return webSocketFields();
    if (name == kWebSocketServer) return webSocketServerFields();
    if (name == kVerifyInfo) return verifyInfoFields();
    if (name == kTcpSocket) return tcpSocketFields(ts);
    if (name == kTcpServer) return tcpServerFields(ts);
    if (name == kUdpSocket) return udpSocketFields(ts);
    if (name == kUdpRemoteInfo) return udpRemoteInfoFields(ts);
    if (name == kTlsSocket) return tlsSocketFields(ts);
    if (name == kTlsServer) return tlsServerFields(ts);
    if (name == kHeaders) return headersFields();
    if (name == kFormData) return formDataFields();
    if (name == kAbortSignal) return abortSignalFields();
    if (name == kAbortController) return abortControllerFields();
    if (name == kFetchBodyStream) return fetchBodyStreamFields();
    if (name == kRequest) return requestFields();
    if (name == kResponse) return responseFields(ts);
    if (name == kRouter) return routerFields(ts);
    if (name == kRoute) return routeFields();
    if (name == kRouteChain) return routeChainFields();
    if (name == kwebserverApp) return routerFields(ts);
    if (name == "$network:RangeSpec") return rangeSpecFields();
    if (name == kHttpError) return httpErrorFields(ts);
    if (name == kTlsOptions) return tlsOptionsFields();
    return {};
}

}  // namespace

Type Analyzer::networkObjectType(const std::string& name) {
    std::vector<Field> fields = networkFieldsFor(name, options_.typeSystem);
    if (fields.empty()) return Type::unknown();
    // Keep the nominal network marker; member_check uses the same field table
    // to resolve known members and report CP3305 for unknown ones.
    return Type(TypeKind::Object, name);
}

std::optional<Type> Analyzer::networkObjectMember(const Type& recv,
                                                  const std::string& prop) {
    if (recv.kind != TypeKind::Object) return std::nullopt;
    const std::vector<Field> fields =
        networkFieldsFor(recv.name, options_.typeSystem);
    for (const Field& field : fields) {
        if (field.name == prop) return field.type;
    }
    return std::nullopt;
}

std::vector<std::string> networkObjectMemberNames(
    const std::string& objectTypeName) {
    std::vector<std::string> names;
    for (const Field& field :
         networkFieldsFor(objectTypeName, TypeSystem::TypeScript)) {
        names.push_back(field.name);
    }
    return names;
}

StdMemberDoc networkObjectMemberDoc(const std::string& objectTypeName,
                                   const std::string& member,
                                   TypeSystem ts) {
    const std::string status = stdIntegerSpelling(StdIntegerKind::Status, ts);
    const std::string port = stdIntegerSpelling(StdIntegerKind::Port, ts);
    const std::string type = objectTypeName.rfind("$network:", 0) == 0
                                 ? objectTypeName.substr(9)
                                 : objectTypeName;
    if (type == "HttpServer") {
        if (member == "get" || member == "post" || member == "put" ||
            member == "delete" || member == "patch" || member == "head" ||
            member == "options" || member == "any") {
            return {member + "(path: string, handler: (req: HttpRequest, res: HttpResponse) => void): void",
                    "Registers a handler for matching requests that use this HTTP method. The handler receives a typed request and response. Route handlers may also be `async` and return `Promise<void>`.\n\n"
                    "**Example**\n\n```cp3\napp." + member + "(\"/items\", (req, res) => {\n  res.json({ items: [] });\n});\n```"};
        }
        if (member == "use") return {"use(handler: (req: HttpRequest, res: HttpResponse, next: () => Promise<void>) => void): void",
            "Registers middleware in order. Call `next()` (or `await next()` in an async handler) to continue to the next matching route or middleware. A response can be sent without calling `next()` to finish the request.\n\n"
            "**Example**\n\n```cp3\napp.use(async (req, res, next) => {\n  console.log(req.method, req.path);\n  await next();\n});\n```"};
        if (member == "onError") return {"onError(handler: (err: unknown, req: HttpRequest, res: HttpResponse) => void): void",
            "Registers the error handler invoked when a route/middleware handler throws or rejects and no response was sent yet. Without it the dispatcher answers 500.\n\n**Example**\n\n```cp3\napp.onError((err, req, res) => {\n  res.status(500).json({ error: \"failed\" });\n});\n```"};
        if (member == "listen") return {"listen(port: " + port + ", host?: string, backlog?: number, callback?: () => void): void",
            "Starts accepting HTTP requests on `port` (optionally bound to `host`; 0 picks an ephemeral port — read it back with `addressPort()`). The optional callback runs once the listener is ready. The `backlog` argument is accepted for Express parity (the vendored uWS listen API has no backlog knob).\n\n**Example**\n\n```cp3\napp.listen(3000, \"127.0.0.1\", () => console.log(\"ready\"));\n```"};
        if (member == "addressPort") return {"addressPort(): " + port, "The port this server is actually bound to (meaningful after a successful `listen`, especially with port 0); 0 before listen or on failure."};
        if (member == "on") return {"on(event: \"listening\" | \"error\", handler: (arg?: string) => void): void", "Registers a listen lifecycle handler: `listening` fires (no argument) once bound, `error` fires with the failure text when binding fails (without an error handler a failed bind still throws)."};
        if (member == "path") return {"path(): string", "This app's mount path: \"/\" at the top level, the mount prefix for a mounted sub-app."};
        if (member == "mountpath") return {"mountpath: string", "The mount prefix this app was mounted at (\"/\" at the top level); set by `app.use(prefix, subApp)`."};
        if (member == "close") return {"close(callback?: () => void): void", "Graceful close: stops accepting new connections (the listen socket closes first), drains in-flight requests, then closes the rest. The optional callback runs once drained. A second `close()` while draining force-closes immediately."};
        if (member == "closeIdleConnections") return {"closeIdleConnections(): void", "Closes tracked keep-alive sockets that have no in-flight request (best effort)."};
    }
    if (type == "HttpRequest") {
        if (member == "method") return {"method: string", "The request method, such as `GET` or `POST`."};
        if (member == "path") return {"path: string", "The URL path without its query string."};
        if (member == "params") return {"params: Map<string, string>", "Route parameters captured from a route pattern such as `/users/:id`."};
        if (member == "query") return {"query: Map<string, string>", "URL query parameters parsed from the request."};
        if (member == "headers") return {"headers: Map<string, string>", "Request headers. Header names are looked up case-insensitively by the runtime."};
        if (member == "cookies") return {"cookies: Map<string, string>", "Cookies from the request's `Cookie` header (values are raw, not decoded)."};
        if (member == "ip") return {"ip: string", "The remote address that connected, as text."};
        if (member == "body") return {"body: FetchBodyStream", "The streaming request body: subscribe with `body.on(\"data\"|\"end\"|\"error\", ...)` as chunks arrive (dispatch happens at headers time). Exclusive with the buffered readers: after the stream engages, `text()`/`json<T>()` reject."};
        if (member == "text") return {"text(): Promise<string>", "Resolves with the full request body as text once it completes. Claims the body (fetch rules): one buffered reader wins, and reading after `req.body` streamed rejects."};
        if (member == "formData") return {"formData(): Promise<FormData>", "Parses a multipart or urlencoded body into a FormData (cached after the first parse, or pre-parsed by `multipart()`); rejects on any other content type."};
        if (member == "file") return {"file(name: string): File", "The named multipart file part as a std/data File (lastModified 0), from the cached parse or a completed body. When the part is absent (or the body has not completed), an empty File: `name` is \"\" and `size` is 0."};
        if (member == "json") return {"json<T>(): Promise<T>", "Parses the request body as JSON and types the result as `T` once the body completes. The annotation describes the expected shape; validate untrusted input before relying on it."};
    }
    if (type == "HttpResponse") {
        if (member == "status") return {"status(code: " + status + "): HttpResponse", "Sets the status for the response and returns the response so calls can be chained."};
        if (member == "header") return {"header(name: string, value: string): HttpResponse", "Sets a response header and returns the response so calls can be chained."};
        if (member == "text") return {"text(data: string, status?: " + status + "): void", "Sends a text response. This is a terminal write: once a response has been sent, later terminal writes are ignored."};
        if (member == "json") return {"json(data: unknown, status?: " + status + "): void", "Serializes a value as JSON and sends it as the response. A second argument may set the status."};
        if (member == "send") return {"send(payload?: unknown): void", "Sends a payload: a string as `text/html`, a Buffer as `application/octet-stream`, an object/array (or other value) as JSON, and a number as the pinned cp3 status-with-empty-body form. With no argument, sends whatever was buffered with `write` (empty if nothing). Terminal."};
        if (member == "sendStatus") return {"sendStatus(code: " + status + "): void", "Sends `code` with its reason phrase as a `text/plain` body. Terminal."};
        if (member == "jsonp") return {"jsonp(data: unknown, status?: " + status + "): void", "Like `json`, but when the request query carries `callback`, answers `callback(<json>);` as `text/javascript`; without it, plain JSON. Terminal."};
        if (member == "statusMessage") return {"statusMessage: string", "The reason phrase written on the status line instead of the default for the status code (\"\" restores the default). Writable before the response is sent."};
        if (member == "redirect") return {"redirect(url: string, status?: " + status + "): void", "Answers with a redirect (302 by default) and the `Location` header. Terminal."};
        if (member == "sendFile") return {"sendFile(path: string): void", "Serves the file's bytes with a content type from its extension, or 404 when missing. Terminal."};
        if (member == "cookie") return {"cookie(name: string, value: string, options?: object): HttpResponse", "Appends a `Set-Cookie` header; options may carry `maxAge` (seconds), `path`, `httpOnly` and `secure`. Returns the response for chaining."};
        if (member == "write") return {"write(chunk: string | Buffer): void", "Appends a string or raw Buffer bytes to a chunked response. Finish the response with `end()`."};
        if (member == "end") return {"end(): void", "Finishes a chunked response started with `write()`."};
        if (member == "flush") return {"flush(): void", "Sends pending compression output for a streaming response."};
    }
    if (type == "FetchResponse") {
        if (member == "ok") return {"ok: boolean", "Whether the response status is in the successful 200–299 range."};
        if (member == "status") return {"status: " + status, "The HTTP status code returned by the server."};
        if (member == "statusText") return {"statusText: string", "The response's reason phrase, when provided."};
        if (member == "headers") return {"headers: Headers", "The response headers (case-insensitive; `get`/`entries`/`getSetCookie` read them)."};
        if (member == "url") return {"url: string", "The final URL after any redirects."};
        if (member == "redirected") return {"redirected: boolean", "Whether any redirect was followed to reach this response."};
        if (member == "type") return {"type: string", "The response type (for example `\"basic\"`, `\"cors\"` or `\"error\"`)."};
        if (member == "body") return {"body: FetchBodyStream", "The streaming body handle: subscribe with `body.on(\"data\"|\"end\"|\"error\", ...)` or `cancel()` it."};
        if (member == "text") return {"text(): Promise<string>", "Reads the response body as text."};
        if (member == "json") return {"json<T>(): Promise<T>", "Parses the response body as JSON and types the result as `T`."};
        if (member == "arrayBuffer") return {"arrayBuffer(): Promise<Buffer>", "Reads the response body as raw bytes in a Buffer."};
        if (member == "blob") return {"blob(): Promise<Blob>", "Reads the response body as a Blob (`size`/`type`/`text()`)."};
        if (member == "bytes") return {"bytes(): Promise<Buffer>", "Reads the response body as raw bytes in a Buffer."};
        if (member == "formData") return {"formData(): Promise<FormData>", "Parses a multipart/form-data body into a FormData value."};
        if (member == "clone") return {"clone(): Response", "Returns an independent copy with its own unread body; the original stays readable."};
    }
    if (type == "WebSocket" && member == "send") return {"send(data: string | Buffer): void", "Sends UTF-8 text or raw Buffer bytes to the connected WebSocket peer."};
    if (type == "WebSocket") {
        if (member == "readyState") return {"readyState: number", "The connection state: `CONNECTING` (0), `OPEN` (1), `CLOSING` (2) or `CLOSED` (3)."};
        if (member == "url") return {"url: string", "The URL this socket is connected (or connecting) to."};
        if (member == "protocol") return {"protocol: string", "The negotiated subprotocol, or \"\" when none was negotiated."};
        if (member == "extensions") return {"extensions: string", "The negotiated `Sec-WebSocket-Extensions` value (for example `\"permessage-deflate\"`), or \"\" when none was negotiated."};
        if (member == "bufferedAmount") return {"bufferedAmount: number", "Bytes queued by `send`, `ping` or `pong` that have not been flushed yet (the back-pressure meter)."};
        if (member == "CONNECTING") return {"CONNECTING: number", "Ready-state constant (0): the connection is being established."};
        if (member == "OPEN") return {"OPEN: number", "Ready-state constant (1): the connection is open."};
        if (member == "CLOSING") return {"CLOSING: number", "Ready-state constant (2): the connection is closing."};
        if (member == "CLOSED") return {"CLOSED: number", "Ready-state constant (3): the connection is closed."};
        if (member == "ping") return {"ping(data?: string | Buffer): void", "Sends a WebSocket ping control frame; the peer answers with a pong automatically."};
        if (member == "pong") return {"pong(data?: string | Buffer): void", "Sends a WebSocket pong control frame."};
        if (member == "terminate") return {"terminate(): void", "Closes the connection immediately, discarding queued data."};
        if (member == "on") return {"on(event: string, listener: (...args) => void): void", "Registers the handler for `\"open\"`, `\"message\"`, `\"ping\"`, `\"pong\"`, `\"close\"` ((code, reason) => void), `\"error\"` or `\"unexpected-response\"` ((statusCode, statusText) => void, before error/close on a non-101 handshake)."};
    }
    if (type == "WebSocketServer" && member == "close") return {"close(): void", "Closes the WebSocket listener and its connections."};
    if (type == "WebSocketServer") {
        if (member == "clients") return {"clients(): WebSocket[]", "The currently connected WebSocket clients."};
        if (member == "port") return {"port(): number", "The port the server is listening on."};
        if (member == "on") return {"on(event: string, listener: (...args) => void): void", "Registers the handler for `\"connection\"` ((ws, req?) => void), `\"listening\"` (() => void) or `\"error\"` ((message: string) => void)."};
    }
    if (type == "VerifyInfo") {
        if (member == "origin") return {"origin: string", "The upgrade request's `Origin` header value, or \"\" when absent."};
        if (member == "secure") return {"secure: boolean", "Whether the upgrade arrived over TLS (`wss://`)."};
        if (member == "req") return {"req: HttpRequest", "The captured upgrade request."};
    }
    // Ledger L (appended) docs.
    if (type == "Headers") {
        if (member == "get") return {"get(name: string): string", "Returns the header value, or \"\" when missing."};
        if (member == "has") return {"has(name: string): boolean", "Whether the header is present (case-insensitive)."};
        if (member == "set") return {"set(name: string, value: string): void", "Sets a header, replacing any existing value."};
        if (member == "append") return {"append(name: string, value: string): void", "Appends a header value."};
        if (member == "delete") return {"delete(name: string): void", "Removes a header."};
        if (member == "toMap") return {"toMap(): Map<string, string>", "The headers as a `Map<string, string>`."};
        if (member == "entries") return {"entries(): [string, string][]", "The header `[name, value]` pairs in order (duplicate names kept)."};
        if (member == "keys") return {"keys(): string[]", "The header names in order."};
        if (member == "values") return {"values(): string[]", "The header values in order."};
        if (member == "getSetCookie") return {"getSetCookie(): string[]", "Every `Set-Cookie` value, uncombined (one entry per cookie)."};
        if (member == "forEach") return {"forEach(callback: (value: string, name: string, headers: Headers) => void): void", "Calls `callback` for every header entry, value first."};
    }
    if (type == "FormData") {
        if (member == "append") return {"append(name: string, value: string | Buffer | Blob | File, filename?: string): void", "Appends a form field; usable as a fetch `body`. The optional `filename` names a file part."};
        if (member == "get") return {"get(name: string): string | Blob | File | undefined", "Returns the first field value (text, Blob or File), or `undefined` when missing."};
        if (member == "getAll") return {"getAll(name: string): (string | Buffer | Blob | File)[]", "Every value stored under `name`, in order."};
        if (member == "has") return {"has(name: string): boolean", "Whether the field is present."};
        if (member == "set") return {"set(name: string, value: string | Buffer | Blob | File, filename?: string): void", "Sets a form field, replacing existing values under `name`."};
        if (member == "delete") return {"delete(name: string): void", "Removes a form field."};
        if (member == "entries") return {"entries(): [string, string | Buffer | Blob | File][]", "The `[name, value]` pairs in order."};
        if (member == "keys") return {"keys(): string[]", "The field names in order."};
        if (member == "values") return {"values(): (string | Buffer | Blob | File)[]", "The field values in order."};
        if (member == "forEach") return {"forEach(callback: (name: string, value: string | Buffer | Blob | File) => void): void", "Calls `callback` for every entry, name first."};
    }
    if (type == "AbortSignal") {
        if (member == "aborted") return {"aborted: boolean", "Whether the signal has aborted."};
        if (member == "reason") return {"reason: string", "The abort reason passed to `abort(reason)`, or \"\" when not aborted."};
        if (member == "onabort") return {"onabort: () => void", "Assign a handler run once when the signal aborts (or use `addEventListener(\n\"abort\", fn)`)."};
        if (member == "throwIfAborted") return {"throwIfAborted(): void", "Throws when the signal has aborted; a no-op otherwise."};
        if (member == "addEventListener") return {"addEventListener(type: string, listener: () => void): void", "Registers `listener` for the `\"abort\"` event on this signal."};
        if (member == "timeout") return {"timeout(ms: number): AbortSignal", "Creates a signal that aborts after `ms`; `fetch(url, { signal })` applies it as the request timeout/abort."};
        if (member == "any") return {"any(signals: AbortSignal[]): AbortSignal", "Creates a signal that aborts when any source signal aborts (already-aborted sources abort it immediately)."};
    }
    if (type == "AbortController") {
        if (member == "signal") return {"signal: AbortSignal", "The signal handed to `fetch(url, { signal })` and friends."};
        if (member == "abort") return {"abort(reason?: string): void", "Aborts the signal: `signal.aborted` flips, listeners run, and in-flight fetches reject."};
    }
    if (type == "FetchBodyStream") {
        if (member == "on") return {"on(event: string, listener: (...args: any[]) => void): void", "Subscribes to `\"data\"` (string chunk; a `Buffer`-annotated parameter gets bytes), `\"end\"`, or `\"error\"` (message string)."};
        if (member == "cancel") return {"cancel(): void", "Stops delivery from this body stream."};
    }
    if (type == "TcpSocket") {
        if (member == "on") return {"on(event: string, listener: (...args) => void): void", "Registers the handler for one event: `data` (string or Buffer chunks), `end`, `close`, `connect`, `drain`, `error`."};
        if (member == "write") return {"write(data: string | Buffer): boolean", "Queues bytes to send; returns false when the internal write buffer is full. Safe to call before `connect`; the bytes flush once connected."};
        if (member == "end") return {"end(data?: string | Buffer): void", "Queues `data` if given, flushes, then half-closes (FIN). The socket stays readable until the peer's EOF."};
        if (member == "close") return {"close(): void", "Destroys the socket immediately; queued-but-unsent bytes are discarded. `close` fires after."};
        if (member == "pause" || member == "resume") return {member + "(): void", "Stops / restarts `data` events."};
        if (member == "isPaused") return {"isPaused(): boolean", "Whether the socket is paused."};
        if (member == "isClosed") return {"isClosed(): boolean", "Whether the socket is closed."};
        if (member == "isConnected") return {"isConnected(): boolean", "Whether the connection is up."};
        if (member == "bufferedBytes") return {"bufferedBytes(): number", "Queued-but-not-yet-written bytes right now (the back-pressure meter)."};
        if (member == "remoteAddress" || member == "localAddress") return {member + "(): string", "The `ip:port` text form (IPv6 bracketed as `[addr]:port`; \"\" when not connected yet)."};
        if (member == "remotePort" || member == "localPort") return {member + "(): Port", "The remote/local port (0 when not connected)."};
    }
    if (type == "TcpServer") {
        if (member == "on") return {"on(event: string, listener: (socket?: TcpSocket, err?: unknown) => void): void", "Registers the handler for `connection` (accepted sockets), `listening`, `close` or `error`."};
        if (member == "listen") return {"listen(port: Port, callback?: () => void): void", "Binds the port (0.0.0.0; `listen(port, host, callback)` binds an IPv4 or IPv6 literal). A bind failure throws synchronously."};
        if (member == "close") return {"close(): void", "Stops accepting new connections and closes live connections."};
        if (member == "listening") return {"listening(): boolean", "Whether the server is bound."};
        if (member == "addressPort") return {"addressPort(): Port", "The bound port (the ephemeral port when `listen(0)`), 0 when not listening."};
        if (member == "connectionCount") return {"connectionCount(): number", "Live accepted connections right now."};
    }
    if (type == "UdpSocket") {
        if (member == "on") return {"on(event: string, listener: (...args) => void): void", "Registers the handler for `message` (Buffer, UdpRemoteInfo), `error`, `close` or `listening`."};
        if (member == "send") return {"send(data: Buffer | string, port: Port, address: string): void", "Sends one datagram to a numeric address. Fire-and-forget; send failures arrive via the `error` event."};
        if (member == "bind") return {"bind(port: Port, address?: string, callback?: () => void): void", "Binds the wildcard address of the family (or a literal address) and starts receiving. Port 0 requests an ephemeral port."};
        if (member == "close") return {"close(): void", "Stops receiving and closes the socket."};
        if (member == "bound") return {"bound(): boolean", "Whether the socket is bound and open."};
        if (member == "address") return {"address(): UdpRemoteInfo", "The bound address (throws when not bound)."};
    }
    if (type == "UdpRemoteInfo") {
        if (member == "address") return {"address: string", "The sender's IP address as text."};
        if (member == "port") return {"port: Port", "The sender's port."};
        if (member == "family") return {"family: string", "\"IPv4\" or \"IPv6\"."};
    }
    if (type == "TlsSocket") {
        if (member == "on") return {"on(event: string, listener: (...args) => void): void", "Registers the handler for `data`, `end`, `close`, `connect`, `secureConnect`, `timeout`, `error`."};
        if (member == "write") return {"write(data: string | Buffer): boolean", "Sends plaintext after the handshake; returns false before `secureConnect` or when destroyed."};
        if (member == "end") return {"end(data?: string | Buffer): void", "Half-closes after flushing."};
        if (member == "destroy") return {"destroy(error?: unknown): void", "Destroys the socket immediately."};
        if (member == "close") return {"close(): void", "Closes the socket."};
        if (member == "setTimeout") return {"setTimeout(ms: number, callback?: () => void): void", "Arms the idle timeout; `callback` fires on timeout."};
        if (member == "setNoDelay") return {"setNoDelay(enabled: boolean): void", "Sets TCP_NODELAY."};
        if (member == "setKeepAlive") return {"setKeepAlive(enabled: boolean, delayMs?: number): void", "Sets TCP keepalive."};
        if (member == "connect") return {"connect(port: Port, host?: string): void", "Starts the connection manually (usually not needed; the connect is async from construction)."};
        if (member == "authorized") return {"authorized(): boolean", "Whether the peer was verified AND the hostname check passed."};
        if (member == "encrypted") return {"encrypted(): boolean", "Whether the handshake completed."};
        if (member == "alpnProtocol") return {"alpnProtocol(): string", "The negotiated ALPN id (\"\" when none)."};
        if (member == "servername") return {"servername(): string", "The SNI actually sent / selected."};
        if (member == "getProtocol") return {"getProtocol(): string", "\"TLSv1.2\" | \"TLSv1.3\" | \"\"."};
        if (member == "getCipher") return {"getCipher(): object", "The negotiated cipher (`name`, `version`, `standardName`)."};
        if (member == "getPeerCertificate") return {"getPeerCertificate(raw?: boolean): object", "The peer's certificate: DN, serial, fingerprints and validity dates (or raw PEM)."};
        if (member == "setMaxSendFragment" || member == "getMaxSendFragment") return {member + "(...): " + (member == "setMaxSendFragment" ? "void" : "number"), "Sets / reads the maximum send fragment (256..65536)."};
    }
    if (type == "TlsServer") {
        if (member == "on") return {"on(event: string, listener: (socket?: TlsSocket, err?: unknown) => void): void", "Registers the handler for `secureConnection` (accepted sockets), `error` or `close`."};
        if (member == "listen") return {"listen(port: Port, host?: string, callback?: () => void): void", "Binds the port (0.0.0.0 for the two-argument form; the host form binds an IPv4 or IPv6 literal)."};
        if (member == "close") return {"close(callback?: () => void): void", "Stops accepting; the callback runs once the server is closed."};
        if (member == "addressPort") return {"addressPort(): Port", "The bound port (0 when not listening)."};
    }
    if (type == "Request") {
        if (member == "url") return {"url: string", "The request URL."};
        if (member == "method") return {"method: string", "The request method."};
        if (member == "headers") return {"headers: Headers", "The request headers."};
        if (member == "signal") return {"signal: AbortSignal", "The request abort signal."};
        if (member == "mode" || member == "credentials" || member == "cache" ||
            member == "redirect" || member == "referrer" || member == "integrity")
            return {member + ": string", "The request's `" + member + "` option."};
        if (member == "keepalive") return {"keepalive: boolean", "Whether the request may outlive its page (carried by fetch)."};
        if (member == "bodyUsed") return {"bodyUsed: boolean", "Whether a body reader (`text`/`blob`/`bytes`/...) has already consumed this request's body."};
        if (member == "body") return {"body: FetchBodyStream", "The streaming body handle for this request's body."};
        if (member == "text") return {"text(): Promise<string>", "Reads the request body as text."};
        if (member == "json") return {"json<T>(): Promise<T>", "Parses the request body as JSON typed as `T`."};
        if (member == "arrayBuffer") return {"arrayBuffer(): Promise<Buffer>", "Reads the request body as raw bytes."};
        if (member == "blob") return {"blob(): Promise<Blob>", "Reads the request body as a Blob."};
        if (member == "bytes") return {"bytes(): Promise<Buffer>", "Reads the request body as raw bytes."};
        if (member == "formData") return {"formData(): Promise<FormData>", "Parses a multipart body into a FormData value."};
        if (member == "clone") return {"clone(): Request", "Returns an independent copy with its own unread body."};
    }
    if (type == "Response") {
        if (member == "ok") return {"ok: boolean", "Whether the status is 200-299."};
        if (member == "status") return {"status: " + status, "The response status code."};
        if (member == "statusText") return {"statusText: string", "The reason phrase."};
        if (member == "headers") return {"headers: Headers", "The response headers."};
        if (member == "url") return {"url: string", "The response URL."};
        if (member == "redirected") return {"redirected: boolean", "Whether any redirect was followed to reach this response."};
        if (member == "type") return {"type: string", "The response type (for example `\"basic\"`, `\"cors\"` or `\"error\"`)."};
        if (member == "body") return {"body: FetchBodyStream", "The streaming body handle: subscribe with `body.on(...)` or `cancel()` it."};
        if (member == "text") return {"text(): Promise<string>", "Reads the response body as text."};
        if (member == "json") return {"json<T>(): Promise<T>", "Parses the response body as JSON typed as `T`."};
        if (member == "arrayBuffer") return {"arrayBuffer(): Promise<Buffer>", "Reads the response body as raw bytes."};
        if (member == "blob") return {"blob(): Promise<Blob>", "Reads the response body as a Blob."};
        if (member == "bytes") return {"bytes(): Promise<Buffer>", "Reads the response body as raw bytes."};
        if (member == "formData") return {"formData(): Promise<FormData>", "Parses a multipart body into a FormData value."};
        if (member == "clone") return {"clone(): Response", "Returns an independent copy with its own unread body."};
    }
    // webserver agents (pasted docs).
    if (type == "HttpRequest") {
        if (member == "signedCookies") return {"signedCookies: Map<string, string>", "Verified signed cookies (`s:` values that pass HMAC verification against the secret from `app.set(\"secret\", ...)` / `cookieParser(secret)`). Tampered cookies are omitted. Empty when no secret is configured."};
        if (member == "baseUrl") return {"baseUrl: string", "The mount prefix chain (e.g. \"/api/v1\"); \"\" when no router has matched yet."};
        if (member == "originalUrl") return {"originalUrl: string", "The full request path as the server received it (no query string)."};
    }
    if (type == "HttpResponse") {
        if (member == "clearCookie") return {"clearCookie(name: string, options?: CookieOptions): HttpResponse", "Appends an expired `Set-Cookie` for `name` (Expires in the past, Max-Age=0, Path=/ by default). Returns the response for chaining."};
        if (member == "set") return {"set(name: string, value: string): HttpResponse | set(headers: object | Map<string, string>): HttpResponse", "Sets one or more response headers, replacing any existing values. Returns the response for chaining."};
        if (member == "append") return {"append(name: string, value: string): HttpResponse", "Appends a header value (comma-joins when the header already exists). Returns the response for chaining."};
        if (member == "get") return {"get(name: string): string", "Returns the response header value, or \"\" when missing."};
        if (member == "type") return {"type(type: string): HttpResponse", "Sets the Content-Type header (a mime string or a short extension such as \"html\"/\"json\"). Returns the response for chaining."};
        if (member == "format") return {"format(formats: { [mediaType: string]: () => void }): void", "Invokes the handler for the negotiated media type (the first entry, or a `default` entry) and sets its Content-Type when unset. Terminal in the sense the chosen handler answers."};
        if (member == "render") return {"render(view: string, locals?: object): void", "Renders a template view with optional locals and sends it as text/html. Terminal."};
        if (member == "download") return {"download(path: string, filename?: string): void", "Sends the file at `path` as an attachment (Content-Disposition). Terminal."};
        if (member == "attach") return {"attach(filename: string): HttpResponse", "Sets Content-Disposition attachment for `filename` without sending the body. Returns the response for chaining."};
        if (member == "links") return {"links(links: { [rel: string]: string }): HttpResponse", "Appends Link header entries from `rel -> href` pairs. Returns the response for chaining."};
        if (member == "location") return {"location(url: string): HttpResponse", "Sets the Location header. Returns the response for chaining."};
        if (member == "vary") return {"vary(field: string): HttpResponse", "Appends a field to the Vary header (duplicates ignored; \"*\" pins it to \"*\"). Returns the response for chaining."};
        if (member == "headersSent") return {"headersSent: boolean", "Whether the response head has been written (a terminal write happened)."};
    }
    if (type == "HttpServer") {
        if (member == "set") return {"set(name: string, value: unknown): HttpServer", "webserver-style settings setter, chainable. `set(\"secret\", ...)` is lowered (the cookie-signing secret); `set(\"case sensitive routing\", bool)` / `set(\"strict routing\", bool)` set routing settings; other keys are accepted and ignored."};
        if (member == "enable" || member == "disable") return {member + "(key: string): HttpServer", "Alias for set(key, true/false), e.g. app.enable(\"strict routing\")."};
        if (member == "enabled" || member == "disabled") return {member + "(key: string): boolean", "Reads an app setting (the routing defaults are false)."};
        if (member == "all") return {"all(path: string, handler: (req: HttpRequest, res: HttpResponse) => void): void", "Registers a handler for every method."};
        if (member == "route") return {"route(path: string): RouteChain", "Returns the chainable route object: `app.route(\"/x\").get(h).post(h)`."};
        if (member == "param") return {"param(name: string, handler: (req: HttpRequest, res: HttpResponse, next: () => Promise<void>, value: string) => void): void", "Runs `handler` before every route whose pattern contains `:name`, with that segment's value."};
    }
    if (type == "Router" || type == "webserverApp") {
        if (member == "get" || member == "post" || member == "put" ||
            member == "delete" || member == "patch" || member == "head" ||
            member == "options" || member == "all") {
            return {member + "(path: string, handler: (req: HttpRequest, res: HttpResponse) => void): void",
                    "Registers a handler on this router for matching requests. Routers are mounted on the server with `app.use(router.handler())` (or at a prefix with `router.mountMiddleware(path)`) and nested with `router.use(path, subRouter)`. `all` matches every method."};
        }
        if (member == "use") return {"use(middleware | Router [, ...]): void",
            "Registers middleware on this router, or mounts a sub-router: `router.use(\"/v1\", subRouter)`."};
        if (member == "param") return {"param(name: string, handler: (req: HttpRequest, res: HttpResponse, next: () => Promise<void>, value: string) => void): void",
            "Runs `handler` before every route whose pattern contains `:name`, with that segment's value."};
        if (member == "route") return {"route(path: string): Route",
            "Returns the chainable Route object for one path."};
        if (member == "handle") return {"handle(req: HttpRequest, res: HttpResponse, next: () => Promise<void>): Promise<void>",
            "Runs this router's stack against one request; calls `next()` when the stack is exhausted without a response."};
        if (member == "handler") return {"handler(): (req: HttpRequest, res: HttpResponse, next: () => Promise<void>) => void",
            "The `app.use(...)` form: mounts this router at \"/\"."};
        if (member == "mountMiddleware") return {"mountMiddleware(path: string): (req: HttpRequest, res: HttpResponse, next: () => Promise<void>) => void",
            "The `app.use(\"/api\", router)` form: matches the mount prefix, strips it, extends `req.baseUrl`, then runs this router."};
        if (member == "listen") return {"listen(port: " + port + ", callback?: () => void): void", "Starts accepting HTTP requests on `port` (webserverApp only)."};
        if (member == "close") return {"close(): void", "Stops accepting new connections (webserverApp only)."};
    }
    if (type == "Route" || type == "RouteChain") {
        return {member + "(handler: (req: HttpRequest, res: HttpResponse) => void): Route",
                "Registers one verb on the owning router for the route's path and returns the same Route for chaining."};
    }
    if (type == "HttpError") {
        if (member == "status" || member == "statusCode") return {member + ": number", "The HTTP status code."};
        if (member == "expose") return {"expose: boolean", "Whether the message is safe to show to the client."};
        if (member == "message") return {"message: string", "The error message."};
        if (member == "code") return {"code: string", "The machine code, e.g. \"ENOENT\"."};
        if (member == "stack") return {"stack: string", "The captured stack (development only)."};
    }
    return {};
}

std::optional<Type> Analyzer::networkMember(const std::string& prop) {
    if (prop == "fetch") {
        // `network.fetch(url, init?)`: the init is ambient until RequestInit
        // has a shape; the trailing optional keeps the documented one-argument
        // call from reporting an arity mismatch.
        return withOptionalTail(Type::function(
            {Type::string(), ambient()}, promiseOf(networkObjectType(kResponse))));
    }
    if (prop == "createServer") {
        // `createServer(options?)` (D79): one optional objects argument.
        return withOptionalTail(
            Type::function({ambient()}, networkObjectType(kHttpServer)));
    }
    if (prop == "WebSocket") {
        // `network.WebSocket(url, protocols?, options?)`: protocols is a
        // single subprotocol name or a list of them (the `new WebSocket`
        // form); the options argument stays ambient.
        return withOptionalTail2(Type::function(
            {Type::string(),
             Type::unionOf({Type::string(), Type::array(Type::string())}),
             ambient()},
            networkObjectType(kWebSocket)));
    }
    if (prop == "WebSocketServer") {
        return Type::function({ambient()}, networkObjectType(kWebSocketServer));
    }
    if (prop == "tls") {
        return Type::function({ambient()}, networkObjectType(kTlsOptions));
    }
    if (prop == "lookup") {
        // `dns.lookup(hostname)`: resolves with the first address.
        return Type::function({Type::string()}, promiseOf(Type::string()));
    }
    if (prop == "lookupAll") {
        // `dns.lookupAll(hostname)`: resolves with every address.
        return Type::function({Type::string()},
                              promiseOf(Type::array(Type::string())));
    }
    // Ledger L (appended): namespace-corner spellings.
    if (prop == "static" || prop == "cors" || prop == "bodyLimit") {
        return Type::function({ambient()}, httpMiddleware());
    }
    if (prop == "compression") return withOptionalTail(Type::function({ambient()}, httpMiddleware()));
    // webserver agents (pasted).
    if (prop == "cookieParser") {
        return withOptionalTail(Type::function({ambient()}, httpMiddleware()));
    }
    if (prop == "json" || prop == "urlencoded" || prop == "text" || prop == "raw" ||
        prop == "multipart") {
        return Type::function({ambient()}, httpMiddleware());
    }
    if (prop == "Router") {
        return Type::function({ambient()}, networkObjectType(kRouter));
    }
    if (prop == "webserver") {
        return Type::function({ambient()}, networkObjectType(kwebserverApp));
    }
    if (prop == "httpError") {
        return Type::function(
            {stdIntegerType(StdIntegerKind::Status, options_.typeSystem),
             Type::string()},
            networkObjectType(kHttpError));
    }
    // Raw-socket families (src/std/network/{tcp,udp,tls}).
    if (prop == "createTcpServer") {
        return withOptionalTail(Type::function({ambient()}, networkObjectType(kTcpServer)));
    }
    if (prop == "connectTcp") {
        return withOptionalTail2(Type::function(
            {ambient(), ambient(), ambient()}, networkObjectType(kTcpSocket)));
    }
    if (prop == "TcpSocket") {
        return withOptionalTail(Type::function(
            {Type::string(),
             stdIntegerType(StdIntegerKind::Port, options_.typeSystem),
             Type::number()},
            networkObjectType(kTcpSocket)));
    }
    if (prop == "TcpServer") {
        return withOptionalTail(Type::function({ambient()}, networkObjectType(kTcpServer)));
    }
    if (prop == "createUdpSocket" || prop == "UdpSocket") {
        return Type::function({Type::string()}, networkObjectType(kUdpSocket));
    }
    if (prop == "createTlsServer") {
        return withOptionalTail2(Type::function({ambient(), ambient()},
                                                networkObjectType(kTlsServer)));
    }
    if (prop == "connectTls") {
        return withOptionalTail2(Type::function({ambient(), ambient(), ambient()},
                                                networkObjectType(kTlsSocket)));
    }
    if (prop == "TlsSocket" || prop == "TlsServer") {
        return withOptionalTail2(Type::function({ambient(), ambient()},
                                                networkObjectType(prop == "TlsSocket"
                                                                      ? kTlsSocket
                                                                      : kTlsServer)));
    }
    if (prop == "Headers") return Type::function({ambient()}, networkObjectType(kHeaders));
    if (prop == "Request") return Type::function({Type::string(), ambient()}, networkObjectType(kRequest));
    if (prop == "Response") return Type::function({ambient(), ambient()}, networkObjectType(kResponse));
    if (prop == "FormData") return Type::function({}, networkObjectType(kFormData));
    if (prop == "AbortSignal") return networkObjectType(kAbortSignal);
    if (prop == "AbortController") return Type::function({}, networkObjectType(kAbortController));
    return std::nullopt;
}

bool Analyzer::tryInferNetworkCall(CallExpr& call, const Identifier& id, Type& out) {
    if (id.name == "fetch") {
        inferArgs(call);
        // `fetch(url, options?)` (docs 04 §network): the URL is required, the
        // options object is optional. A call without the URL is a program
        // error here, not a codegen skip: the runtime has no URL to fetch.
        if (call.arguments.size() > 2 || call.arguments.empty()) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "fetch(url, options?) takes one or two arguments");
        }
        out = promiseOf(networkObjectType(kResponse));
        return true;
    }
    if (id.name == "createServer") {
        if (checkCreateServerOptions(call)) out_.networkScaleMode = true;
        out = networkObjectType(kHttpServer);
        return true;
    }
    if (id.name == "lookup") {
        // `dns.lookup(hostname)`: resolves with the first address.
        inferArgs(call);
        if (call.arguments.size() != 1 || !call.arguments.front()) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "dns.lookup(hostname) takes exactly one argument");
        }
        out = promiseOf(Type::string());
        return true;
    }
    if (id.name == "lookupAll") {
        // `dns.lookupAll(hostname)`: resolves with every address.
        inferArgs(call);
        if (call.arguments.size() != 1 || !call.arguments.front()) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "dns.lookupAll(hostname) takes exactly one argument");
        }
        out = promiseOf(Type::array(Type::string()));
        return true;
    }
    // `tls({...})`: the server-TLS options factory. One object literal
    // argument with the documented keys; validated by validateTlsOptionsLiteral.
    if (id.name == "tls") {
        inferArgs(call);
        if (call.arguments.size() != 1 || !call.arguments.front()) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "tls(options) takes exactly one argument (an object literal: "
                   "{ cert, key, ca?, passphrase?, minProtocol? })");
        } else if (call.arguments.front()->kind == NodeKind::ObjectLiteral) {
            validateTlsOptionsLiteral(
                static_cast<const ObjectLiteral&>(*call.arguments.front()),
                call.span);
        } else {
            report(diagcode::kTypeMismatch, anchorSpan(call.arguments.front()->span),
                   "tls(options) takes an object literal argument: "
                   "{ cert, key, ca?, passphrase?, minProtocol? }");
        }
        out = networkObjectType(kTlsOptions);
        return true;
    }
    // Raw-socket families (src/std/network/{tcp,udp,tls}). Options objects are
    // ambient for sema (field names are checked at codegen, where the
    // lowering validates them); arity is checked here.
    if (id.name == "createTcpServer") {
        inferArgs(call);
        if (call.arguments.size() > 1) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "createTcpServer(options?) takes at most one argument");
        }
        out = networkObjectType(kTcpServer);
        return true;
    }
    if (id.name == "TcpServer") {
        inferArgs(call);
        if (call.arguments.size() > 1) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "new TcpServer(options?) takes at most one argument");
        }
        out = networkObjectType(kTcpServer);
        return true;
    }
    if (id.name == "TcpSocket") {
        inferArgs(call);
        if (call.arguments.size() < 2 || call.arguments.size() > 3) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "new TcpSocket(host, port, timeout?) takes two or three "
                   "arguments");
        }
        out = networkObjectType(kTcpSocket);
        return true;
    }
    if (id.name == "connectTcp") {
        inferArgs(call);
        if (call.arguments.size() < 1 || call.arguments.size() > 3 ||
            !call.arguments.front()) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "connectTcp(options) or connectTcp(host, port, timeout?)");
        }
        out = networkObjectType(kTcpSocket);
        return true;
    }
    if (id.name == "createUdpSocket" || id.name == "UdpSocket") {
        inferArgs(call);
        if (call.arguments.size() != 1 || !call.arguments.front()) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "createUdpSocket(type) takes exactly one argument "
                   "(\"udp4\" or \"udp6\")");
        }
        out = networkObjectType(kUdpSocket);
        return true;
    }
    if (id.name == "createTlsServer") {
        inferArgs(call);
        if (call.arguments.size() > 2) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "createTlsServer(options?, handler?) takes at most two "
                   "arguments");
        }
        out = networkObjectType(kTlsServer);
        return true;
    }
    if (id.name == "connectTls") {
        inferArgs(call);
        if (call.arguments.size() < 1 || call.arguments.size() > 3 ||
            !call.arguments.front()) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "connectTls(options) or connectTls(host, port?, extra?)");
        }
        out = networkObjectType(kTlsSocket);
        return true;
    }
    if (id.name == "TlsSocket") {
        // `new TlsSocket(tcpSocket, options)` adopts a TcpSocket's transport;
        // the adoption is typed permissively (the values are ambient).
        inferArgs(call);
        out = networkObjectType(kTlsSocket);
        return true;
    }
    // Ledger L (appended): middleware factories + bare class constructions.
    // `fetch(Request)` is already typed by the `fetch` arm above.
    if (id.name == "static" || id.name == "cors" || id.name == "bodyLimit") {
        inferArgs(call);
        out = httpMiddleware();
        return true;
    }
    if (id.name == "compression") {
        checkCompressionOptions(call);
        out = httpMiddleware();
        return true;
    }
    // webserver agents (pasted).
    if (id.name == "cookieParser") {
        inferArgs(call);
        if (call.arguments.size() > 1) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "cookieParser(secret?) takes at most one argument");
        }
        out = httpMiddleware();
        return true;
    }
    if (id.name == "json" || id.name == "urlencoded" || id.name == "text" || id.name == "raw" ||
        id.name == "multipart") {
        inferArgs(call);
        out = httpMiddleware();
        return true;
    }
    if (id.name == "Router" || id.name == "webserver") {
        inferArgs(call);
        out = networkObjectType(id.name == "Router" ? kRouter : kwebserverApp);
        return true;
    }
    if (id.name == "httpError") {
        inferArgs(call);
        if (call.arguments.size() != 2) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "httpError(status, message) takes two arguments");
        }
        out = networkObjectType(kHttpError);
        return true;
    }
    if (id.name == "Headers" || id.name == "FormData") {
        inferArgs(call);
        out = networkObjectType(id.name == "Headers" ? kHeaders : kFormData);
        return true;
    }
    if (id.name == "Request" || id.name == "Response") {
        inferArgs(call);
        out = networkObjectType(id.name == "Request" ? kRequest : kResponse);
        return true;
    }
    if (id.name == "AbortSignal") {
        inferArgs(call);
        out = networkObjectType(kAbortSignal);
        return true;
    }
    if (id.name == "AbortController") {
        inferArgs(call);
        out = networkObjectType(kAbortController);
        return true;
    }
    return false;
}

/// Validates the keys + value shapes of a `tls({...})` options literal:
/// `cert`/`key`/`ca`/`passphrase`/`minProtocol` are strings; anything else is
/// an unknown key (with the supported set named). Values typed `unknown` are
/// passed through; garbage literals are caught here, computed values at the
/// runtime boundary.
void Analyzer::validateTlsOptionsLiteral(const ObjectLiteral& options, const SourceSpan& span) {
    static const char* const kTlsKeys[] = {"cert", "key", "ca", "passphrase",
                                           "minProtocol"};
    for (const auto& propPtr : options.properties) {
        const ObjectProperty* prop = propPtr.get();
        if (prop == nullptr || prop->key == nullptr) {
            report(diagcode::kTypeMismatch, anchorSpan(span),
                   "tls() options only support literal keys "
                   "(cert, key, ca, passphrase, minProtocol)");
            continue;
        }
        const std::string key = keyName(prop->key.get());
        bool known = false;
        for (const char* k : kTlsKeys) {
            if (key == k) { known = true; break; }
        }
        if (!known) {
            report(diagcode::kTypeMismatch, anchorSpan(prop->span),
                   "unknown tls() option '" + key +
                       "' (supported: cert, key, ca, passphrase, minProtocol)");
            continue;
        }
        const Expr* value = prop->value.get();
        if (value == nullptr) continue;
        const Type valueType = typeOfExpr(const_cast<Expr&>(*value));
        if (valueType.kind == TypeKind::Number || valueType.kind == TypeKind::Boolean ||
            valueType.kind == TypeKind::Class || valueType.kind == TypeKind::Function) {
            report(diagcode::kTypeMismatch, anchorSpan(value->span),
                   "tls() '" + key + "' must be a string");
        }
        if (key == "minProtocol" && value->kind == NodeKind::StringLiteral) {
            const std::string spelling =
                static_cast<const StringLiteral&>(*value).value;
            if (spelling != "TLSv1.2" && spelling != "1.2" &&
                spelling != "TLSv1.3" && spelling != "1.3") {
                report(diagcode::kTypeMismatch, anchorSpan(value->span),
                       "tls() minProtocol must be \"TLSv1.2\" or \"TLSv1.3\" (got \"" +
                           spelling + "\")");
            }
        }
    }
}

/// D79: `createServer(options?)` — merged config wiring (config/config-static/
/// config-apps union). One object literal with optional keys:
/// threads/tls/cors/static/bodyLimit/trustProxy/views/onError (the case
/// spelling) plus config/ maxConnections/idleTimeout/maxWriteBuffer/timeout
/// and config-static json/urlencoded/timeouts for forward compat. Literal
/// thread counts are checked here (0, negative, fractional and non-number
/// literals become CP3401); a computed value is validated by the runtime
/// constructor, and the literal 1 keeps the single-loop path.
void Analyzer::checkCompressionOptions(CallExpr& call) {
    if (call.arguments.empty()) return;
    if (call.arguments.size() != 1 || !call.arguments.front()) {
        report(diagcode::kArityMismatch, anchorSpan(call.span),
               "compression(options?) takes at most one argument");
        inferArgs(call);
        return;
    }
    Expr& options = *call.arguments.front();
    const auto bad = [&](const Node& node, const std::string& message) {
        report(diagcode::kTypeMismatch, anchorSpan(node.span), "compression: " + message);
    };
    if (options.kind != NodeKind::ObjectLiteral) {
        inferArgs(call);
        bad(options, "options must be an object literal");
        return;
    }
    auto& literal = static_cast<ObjectLiteral&>(options);
    for (const auto& prop : literal.properties) {
        if (!prop || !prop->value || prop->computed || keyName(prop->key.get()) != "filter") continue;
        if (prop->value->kind == NodeKind::ArrowFunction) {
            contextualArrowTypes_[prop->value->nodeId] = Type::function(
                {networkValue(kHttpRequest), networkValue(kHttpResponse)}, Type::boolean());
        }
    }
    const auto numeric = [&](Expr& value) {
        const Type type = typeOfExpr(value).literalBaseType();
        return isPermissive(type) || type.kind == TypeKind::Number ||
            (type.kind == TypeKind::Native && type.name != "bool");
    };
    for (const auto& prop : literal.properties) {
        if (!prop || !prop->value) continue;
        const auto key = prop->computed ? std::string{} : keyName(prop->key.get());
        Expr& value = *prop->value;
        if (key != "brotli" || value.kind != NodeKind::ObjectLiteral) inferExpr(value);
        const Type type = typeOfExpr(value).literalBaseType();
        if (key == "threshold") {
            if (type.kind != TypeKind::String && !numeric(value)) bad(value, "threshold needs a number or byte-size string");
        } else if (key == "enforceEncoding") {
            if (type.kind != TypeKind::String && !isPermissive(type)) bad(value, "enforceEncoding needs a string");
        } else if (key == "filter") {
            if ((type.kind != TypeKind::Function && !isPermissive(type)) ||
                (type.kind == TypeKind::Function &&
                 (type.parts.back().literalBaseType().kind != TypeKind::Boolean &&
                  type.parts.back().name != "bool")) ||
                (type.kind == TypeKind::Function && type.parts.size() > 3)) {
                bad(value, "filter must synchronously return a boolean");
            }
        } else if (key == "chunkSize" || key == "level" || key == "memLevel" ||
                   key == "strategy" || key == "windowBits") {
            if (!numeric(value)) bad(value, key + " needs a number");
        } else if (key == "brotli") {
            if (value.kind != NodeKind::ObjectLiteral) {
                bad(value, "brotli needs an object literal");
                continue;
            }
            for (const auto& option : static_cast<ObjectLiteral&>(value).properties) {
                if (!option || !option->value) continue;
                if (option->computed || keyName(option->key.get()) != "params" ||
                    option->value->kind != NodeKind::ObjectLiteral) {
                    inferExpr(*option->value);
                    bad(*option, "brotli accepts a params object literal");
                    continue;
                }
                for (const auto& param : static_cast<ObjectLiteral&>(*option->value).properties) {
                    if (!param || !param->value) continue;
                    inferExpr(*param->value);
                    const auto name = keyName(param->key.get());
                    int parameter = 0;
                    const auto parsed = std::from_chars(name.data(), name.data() + name.size(), parameter);
                    if (param->computed || parsed.ec != std::errc{} ||
                        parsed.ptr != name.data() + name.size() || parameter < 0 ||
                        !numeric(*param->value)) bad(*param, "Brotli params need numeric keys and values");
                }
            }
        } else {
            bad(*prop, "unknown option '" + key + "'");
        }
    }
}

bool Analyzer::checkCreateServerOptions(CallExpr& call) {
    // Type the `onError` arrow with its request/response handler context
    // before the options object is inferred (its params need the typed
    // req/res for the member calls in the body, exactly like app.onError).
    if (!call.arguments.empty() && call.arguments.front() &&
        call.arguments.front()->kind == NodeKind::ObjectLiteral) {
        const auto& optLiteral =
            static_cast<const ObjectLiteral&>(*call.arguments.front());
        for (const auto& propPtr : optLiteral.properties) {
            const ObjectProperty* prop = propPtr.get();
            if (prop == nullptr || prop->value == nullptr) continue;
            const Expr& value = *prop->value;
            if (value.kind != NodeKind::ArrowFunction) continue;
            if (prop->key != nullptr &&
                keyName(prop->key.get()) == "onError" && value.nodeId != 0) {
                contextualArrowTypes_[value.nodeId] = httpErrorHandler();
            }
        }
    }
    inferArgs(call);
    if (call.arguments.empty()) return false;
    if (call.arguments.size() > 1 || !call.arguments.front()) {
        report(diagcode::kTypeMismatch, anchorSpan(call.span),
               "createServer() takes at most one argument (an options object: "
               "{ threads?, tls?, cors?, static?, bodyLimit?, trustProxy?, "
               "views?, onError? })");
        return false;
    }
    const Expr& options = *call.arguments.front();
    if (options.kind != NodeKind::ObjectLiteral) {
        report(diagcode::kTypeMismatch, anchorSpan(options.span),
               "createServer() options must be an object literal: "
               "{ threads?: number }");
        return false;
    }
    bool scale = false;
    const auto& literal = static_cast<const ObjectLiteral&>(options);
    // The merged v0.2 config surface (config/ + config-static/ +
    // config-apps, one entry point). Keys are validated by shape here;
    // codegen lowers them into `CreateServerConfig` (tls/cors/static/
    // bodyLimit/trustProxy/views/onError) — the reserved limit keys
    // (maxConnections/idleTimeout/maxWriteBuffer/timeout/json/urlencoded/
    // timeouts) are accepted and currently inert.
    static const char* const kConfigKeys[] = {
        "threads", "tls", "cors", "static", "bodyLimit", "trustProxy", "views",
        "onError", "maxConnections", "idleTimeout", "maxWriteBuffer", "timeout",
        "json", "urlencoded", "timeouts"};
    auto isKnownKey = [&](const std::string& k) {
        for (const char* known : kConfigKeys) {
            if (k == known) return true;
        }
        return false;
    };
    for (const auto& propPtr : literal.properties) {
        const ObjectProperty* prop = propPtr.get();
        if (prop == nullptr) continue;
        if (prop->computed || prop->key == nullptr) {
            report(diagcode::kTypeMismatch, anchorSpan(prop->span),
                   "createServer() options only support literal keys");
            continue;
        }
        const std::string key = keyName(prop->key.get());
        if (!isKnownKey(key)) {
            report(diagcode::kTypeMismatch, anchorSpan(prop->span),
                   "unknown createServer() option '" + key +
                       "' (supported: threads, tls, cors, static, bodyLimit, "
                       "trustProxy, views, onError)");
            continue;
        }
        if (prop->value == nullptr) continue;
        if (key != "threads") {
            // Type-shape checks for the non-threads keys (loose on purpose:
            // computed values are runtime-checked by the factory).
            const Expr& value = *prop->value;
            const Type valueType = typeOfExpr(const_cast<Expr&>(value));
            const auto isBoolish = [](const Type& t) {
                return t.kind == TypeKind::Boolean ||
                       (t.isLiteral() && t.literalBaseType().kind == TypeKind::Boolean);
            };
            auto badShape = [&](const char* what) {
                report(diagcode::kTypeMismatch, anchorSpan(value.span),
                       std::string("createServer() '") + key + "' must be " + what);
            };
            if (key == "tls") {
                const bool isFactoryValue =
                    valueType.kind == TypeKind::Object && valueType.name == kTlsOptions;
                const bool isLiteral = value.kind == NodeKind::ObjectLiteral;
                // Boolean literals type as TypeKind::Literal (not Boolean).
                const bool isBool = isBoolish(valueType);
                if (!isLiteral && !isFactoryValue && !isBool &&
                    valueType.kind != TypeKind::Unknown &&
                    valueType.kind != TypeKind::Error) {
                    badShape("a boolean or a tls({...}) object");
                }
                if (isLiteral) {
                    validateTlsOptionsLiteral(
                        static_cast<const ObjectLiteral&>(value), value.span);
                }
            } else if (key == "trustProxy") {
                if (valueType.kind == TypeKind::String ||
                    valueType.kind == TypeKind::Class || valueType.kind == TypeKind::Object) {
                    badShape("a boolean");
                }
            } else if (key == "static" || key == "views") {
                if (valueType.kind == TypeKind::Number ||
                    valueType.kind == TypeKind::Boolean) {
                    badShape("a string or an object");
                }
            } else if (key == "bodyLimit" || key == "maxConnections" ||
                       key == "idleTimeout" || key == "maxWriteBuffer" ||
                       key == "timeout") {
                if (valueType.kind == TypeKind::Boolean ||
                    valueType.kind == TypeKind::Class) {
                    badShape("a number of bytes");
                }
            } else if (key == "cors" || key == "json" || key == "urlencoded" ||
                       key == "timeouts") {
                if (value.kind != NodeKind::ObjectLiteral &&
                    valueType.kind != TypeKind::Unknown &&
                    valueType.kind != TypeKind::Error &&
                    valueType.kind != TypeKind::Object &&
                    valueType.kind != TypeKind::Class) {
                    badShape("an object");
                }
            } else if (key == "onError") {
                if (valueType.kind != TypeKind::Function &&
                    valueType.kind != TypeKind::Unknown &&
                    valueType.kind != TypeKind::Error &&
                    valueType.kind != TypeKind::Class) {
                    badShape("a handler function");
                }
            }
            continue;
        }
        double literalCount = 0.0;
        if (literalThreadCount(*prop->value, literalCount)) {
            if (!std::isfinite(literalCount) || literalCount < 1.0 ||
                literalCount != std::floor(literalCount)) {
                report(diagcode::kTypeMismatch, anchorSpan(prop->value->span),
                       "createServer() 'threads' must be an integer >= 1");
            } else if (literalCount != 1.0) {
                scale = true;
            }
            continue;
        }
        const Type valueType = typeOfExpr(*prop->value);
        const bool native = options_.typeSystem == TypeSystem::Native;
        const Type expected = native ? Type::native("u8") : Type::number();
        if (valueType == expected || isPermissive(valueType) ||
            (!native && isNumberish(valueType))) {
            scale = true;
        } else {
            report(diagcode::kTypeMismatch, anchorSpan(prop->value->span),
                   native ? "createServer() 'threads' must be u8" :
                            "createServer() 'threads' must be a number");
        }
    }
    return scale;
}

Type Analyzer::inferNetworkConstruct(const std::string& name, ExprList& args,
                                     const SourceSpan& span) {
    // Router agent [S6]: `new Router()` / `new Router(options?)`.
    if (name == "Router") {
        for (auto& arg : args) { if (arg) inferExpr(*arg); }
        return networkObjectType(kRouter);
    }
    if (name == "webserver") {
        for (auto& arg : args) { if (arg) inferExpr(*arg); }
        return networkObjectType(kwebserverApp);
    }
    // Ledger L (appended): `new Headers()/Request()/Response()/FormData()/AbortSignal()/AbortController()`.
    if (name == "Headers" || name == "Request" || name == "Response" ||
        name == "FormData" || name == "AbortSignal" || name == "AbortController") {
        for (auto& arg : args) { if (arg) inferExpr(*arg); }
        if (name == "Request" && args.empty()) {
            report(diagcode::kArityMismatch, anchorSpan(span), "new Request(url, init?) needs a URL");
        }
        if (name == "Headers") return networkObjectType(kHeaders);
        if (name == "Request") return networkObjectType(kRequest);
        if (name == "Response") return networkObjectType(kResponse);
        if (name == "FormData") return networkObjectType(kFormData);
        if (name == "AbortController") return networkObjectType(kAbortController);
        return networkObjectType(kAbortSignal);
    }
    if (name == "TcpSocket") {
        for (auto& arg : args) { if (arg) inferExpr(*arg); }
        if (args.size() < 2 || args.size() > 3) {
            report(diagcode::kArityMismatch, anchorSpan(span),
                   "new TcpSocket(host, port, timeout?) takes two or three "
                   "arguments");
        }
        return networkObjectType(kTcpSocket);
    }
    if (name == "TcpServer") {
        for (auto& arg : args) { if (arg) inferExpr(*arg); }
        if (args.size() > 1) {
            report(diagcode::kArityMismatch, anchorSpan(span),
                   "new TcpServer(options?) takes at most one argument");
        }
        return networkObjectType(kTcpServer);
    }
    if (name == "UdpSocket") {
        for (auto& arg : args) { if (arg) inferExpr(*arg); }
        if (args.size() != 1) {
            report(diagcode::kArityMismatch, anchorSpan(span),
                   "new UdpSocket(type) takes exactly one argument "
                   "(\"udp4\" or \"udp6\")");
        }
        return networkObjectType(kUdpSocket);
    }
    if (name != "WebSocket" && name != "WebSocketServer") return Type::unknown();
    for (auto& arg : args) {
        if (arg) inferExpr(*arg);
    }
    // `new WebSocket(url, protocols?, options?)` and
    // `new WebSocketServer({ port, path?, tls?, host?, protocols?, maxPayload?, perMessageDeflate?, verifyClient?, handleProtocols?, backlog?, clientTracking? })`
    // (docs 04 §network). A call without the URL / options object is a program
    // error here (the runtime has no URL / no port to bind), not a codegen
    // skip. The third WebSocket argument (client options) stays ambient.
    if (name == "WebSocket") {
        if (args.empty() || args.size() > 3) {
            report(diagcode::kArityMismatch, anchorSpan(span),
                   "new WebSocket(url, protocols?) takes one or two arguments "
                   "(three with options)");
        } else if (args.size() == 2 && args[1]) {
            // The protocols argument is a subprotocol name or a list of
            // names; anything else typed is a mismatch here (a permissive /
            // ambient value passes, like the tls() value checks above).
            const Expr& value = *args[1];
            const Type valueType = typeOfExpr(const_cast<Expr&>(value));
            const Type base = valueType.literalBaseType();
            const bool isStringArray =
                base.kind == TypeKind::Array &&
                (base.parts.empty() || isPermissive(base.parts.front()) ||
                 base.parts.front().literalBaseType().kind == TypeKind::String);
            if (!isStringArray && base.kind != TypeKind::String &&
                !valueType.isUnion() && !isPermissive(valueType) &&
                valueType.kind != TypeKind::Unknown &&
                valueType.kind != TypeKind::Error) {
                report(diagcode::kTypeMismatch, anchorSpan(value.span),
                       "new WebSocket(url, protocols) protocols must be a "
                       "string or string[]");
            }
        }
    } else if (args.size() != 1) {
        report(diagcode::kArityMismatch, anchorSpan(span),
               "new WebSocketServer(options) takes one argument");
    } else if (args.front() && args.front()->kind == NodeKind::ObjectLiteral) {
        const auto& lit = static_cast<const ObjectLiteral&>(*args.front());
        for (const auto& propPtr : lit.properties) {
            const ObjectProperty* prop = propPtr.get();
            if (prop == nullptr || prop->key == nullptr) continue;
            const std::string key = keyName(prop->key.get());
            if (key == "port") continue;  // runtime-validated number
            if (key == "path") continue;  // path check happens at listen time
            if ((key == "host" || key == "maxPayload" || key == "protocols" ||
                 key == "backlog" || key == "clientTracking") &&
                prop->value) {
                // Loose shape checks, like the createServer() config keys:
                // a clearly wrong literal kind is a mismatch here, a computed
                // value is runtime-checked by the constructor.
                const Expr& value = *prop->value;
                const Type valueType = typeOfExpr(const_cast<Expr&>(value));
                const Type base = valueType.literalBaseType();
                const bool permissive = isPermissive(valueType) ||
                                        valueType.kind == TypeKind::Unknown ||
                                        valueType.kind == TypeKind::Error;
                auto badShape = [&](const char* what) {
                    report(diagcode::kTypeMismatch, anchorSpan(value.span),
                           "new WebSocketServer() '" + key + "' must be " +
                               what);
                };
                if (key == "host") {
                    if (!permissive && base.kind != TypeKind::String &&
                        base.kind != TypeKind::Union) {
                        badShape("a string");
                    }
                } else if (key == "maxPayload") {
                    if (!permissive && base.kind != TypeKind::Number &&
                        base.kind != TypeKind::Native &&
                        base.kind != TypeKind::Union &&
                        value.kind != NodeKind::NumberLiteral) {
                        badShape("a number of bytes");
                    }
                } else if (key == "backlog") {
                    if (!permissive && base.kind != TypeKind::Number &&
                        base.kind != TypeKind::Native &&
                        base.kind != TypeKind::Union &&
                        value.kind != NodeKind::NumberLiteral) {
                        badShape("a number");
                    }
                } else if (key == "clientTracking") {
                    if (!permissive && base.kind != TypeKind::Boolean &&
                        base.kind != TypeKind::Union &&
                        value.kind != NodeKind::BoolLiteral) {
                        badShape("a boolean");
                    }
                } else {  // protocols
                    const bool isStringArray =
                        base.kind == TypeKind::Array &&
                        (base.parts.empty() || isPermissive(base.parts.front()) ||
                         base.parts.front().literalBaseType().kind ==
                             TypeKind::String);
                    if (!permissive && !isStringArray &&
                        base.kind != TypeKind::Union) {
                        badShape("a string[]");
                    }
                }
                continue;
            }
            if (key == "perMessageDeflate" && prop->value) {
                const Expr& value = *prop->value;
                const Type valueType = typeOfExpr(const_cast<Expr&>(value));
                const Type base = valueType.literalBaseType();
                const bool permissive = isPermissive(valueType) ||
                                        valueType.kind == TypeKind::Unknown ||
                                        valueType.kind == TypeKind::Error;
                if (value.kind == NodeKind::ObjectLiteral) {
                    // Sub-options are validated by shape at codegen; a
                    // literal stays permissive here (unknown sub-keys are
                    // ignored there, like the other option bags).
                } else if (value.kind == NodeKind::BoolLiteral ||
                           base.kind == TypeKind::Boolean || base.kind == TypeKind::Union ||
                           permissive) {
                    // boolean form: OK.
                } else {
                    report(diagcode::kTypeMismatch, anchorSpan(value.span),
                           "new WebSocketServer() 'perMessageDeflate' must be "
                           "a boolean or an options object");
                }
                continue;
            }
            if ((key == "verifyClient" || key == "handleProtocols") && prop->value) {
                const Expr& value = *prop->value;
                // An arrow literal is accepted without re-typing it here:
                // typeOfExpr on the arrow re-enters return-type inference
                // for its body (length+index over an ambient parameter
                // recursed to a stack overflow in cp3c check).
                if (value.kind == NodeKind::ArrowFunction) {
                    continue;
                }
                const Type valueType = typeOfExpr(const_cast<Expr&>(value));
                const bool permissive = isPermissive(valueType) ||
                                        valueType.kind == TypeKind::Unknown ||
                                        valueType.kind == TypeKind::Error;
                if (valueType.kind == TypeKind::Function || permissive) {
                    // a callback: OK (its parameters stay ambient in sema;
                    // codegen types them from the option's signature).
                } else {
                    report(diagcode::kTypeMismatch, anchorSpan(value.span),
                           "new WebSocketServer() '" + key +
                               "' must be a function");
                }
                continue;
            }
            if (key == "tls" && prop->value) {
                const Expr& value = *prop->value;
                const Type valueType = typeOfExpr(const_cast<Expr&>(value));
                const bool isFactoryValue =
                    valueType.kind == TypeKind::Object && valueType.name == kTlsOptions;
                if (value.kind == NodeKind::ObjectLiteral) {
                    validateTlsOptionsLiteral(
                        static_cast<const ObjectLiteral&>(value), value.span);
                } else if (value.kind == NodeKind::BoolLiteral ||
                           valueType.kind == TypeKind::Boolean || isFactoryValue ||
                           valueType.kind == TypeKind::Unknown ||
                           valueType.kind == TypeKind::Error) {
                    // boolean or a tls({...}) value: OK.
                } else {
                    report(diagcode::kTypeMismatch, anchorSpan(value.span),
                           "new WebSocketServer({ tls }) must be a boolean or a "
                           "tls({...}) object");
                }
                continue;
            }
            report(diagcode::kTypeMismatch, anchorSpan(prop->span),
                   "unknown new WebSocketServer() option '" + key +
                       "' (supported: port, path, tls, host, protocols, "
                       "maxPayload, perMessageDeflate, verifyClient, "
                       "handleProtocols, backlog, clientTracking)");
        }
    }
    return name == "WebSocket" ? networkObjectType(kWebSocket)
                               : networkObjectType(kWebSocketServer);
}

bool Analyzer::tryInferNetworkMemberCall(CallExpr& call, MemberExpr& m, Type& out) {
    if (m.property == "compression" && m.object && m.object->kind == NodeKind::Identifier) {
        const auto& id = static_cast<const Identifier&>(*m.object);
        Binding binding;
        if (id.name == "network" && lookup(id.name, binding) && binding.isAmbient) {
            checkCompressionOptions(call);
            out = httpMiddleware();
            return true;
        }
    }
    // `network.createServer(...)` (D79): the namespace spelling of the same
    // construction path, with the same options validation.
    if (m.property == "createServer" && m.object &&
        m.object->kind == NodeKind::Identifier) {
        const auto& id = static_cast<const Identifier&>(*m.object);
        Binding binding;
        if (id.name == "network" && lookup(id.name, binding) && binding.isAmbient) {
            if (checkCreateServerOptions(call)) out_.networkScaleMode = true;
            out = networkObjectType(kHttpServer);
            return true;
        }
    }
    // `dns.lookup(hostname)`: resolves with the first address.
    if (m.property == "lookup" && m.object &&
        m.object->kind == NodeKind::Identifier) {
        const auto& id = static_cast<const Identifier&>(*m.object);
        Binding binding;
        if (id.name == "dns" && lookup(id.name, binding) && binding.isAmbient) {
            inferArgs(call);
            if (call.arguments.size() != 1 || !call.arguments.front()) {
                report(diagcode::kArityMismatch, anchorSpan(call.span),
                       "dns.lookup(hostname) takes exactly one argument");
            }
            out = promiseOf(Type::string());
            return true;
        }
    }
    // `dns.lookupAll(hostname)`: resolves with every address.
    if (m.property == "lookupAll" && m.object &&
        m.object->kind == NodeKind::Identifier) {
        const auto& id = static_cast<const Identifier&>(*m.object);
        Binding binding;
        if (id.name == "dns" && lookup(id.name, binding) && binding.isAmbient) {
            inferArgs(call);
            if (call.arguments.size() != 1 || !call.arguments.front()) {
                report(diagcode::kArityMismatch, anchorSpan(call.span),
                       "dns.lookupAll(hostname) takes exactly one argument");
            }
            out = promiseOf(Type::array(Type::string()));
            return true;
        }
    }
    // Ledger L (appended): `AbortSignal.timeout(ms)`.
    if (m.property == "timeout" && m.object &&
        m.object->kind == NodeKind::Identifier) {
        const auto& id = static_cast<const Identifier&>(*m.object);
        Binding binding;
        if (id.name == "AbortSignal" && lookup(id.name, binding) && binding.isAmbient) {
            inferArgs(call);
            if (call.arguments.size() != 1 || !call.arguments.front()) {
                report(diagcode::kArityMismatch, anchorSpan(call.span),
                       "AbortSignal.timeout(ms) takes exactly one argument");
            }
            out = networkObjectType(kAbortSignal);
            return true;
        }
    }
    // FETCH overhaul: `AbortSignal.any(signals)`.
    if (m.property == "any" && m.object &&
        m.object->kind == NodeKind::Identifier) {
        const auto& id = static_cast<const Identifier&>(*m.object);
        Binding binding;
        if (id.name == "AbortSignal" && lookup(id.name, binding) && binding.isAmbient) {
            inferArgs(call);
            if (call.arguments.size() != 1 || !call.arguments.front()) {
                report(diagcode::kArityMismatch, anchorSpan(call.span),
                       "AbortSignal.any(signals) takes exactly one argument");
            }
            out = networkObjectType(kAbortSignal);
            return true;
        }
    }
    // FETCH overhaul: `Response.json(data, init?)` / `Response.error()` /
    // `Response.redirect(url, status?)` statics.
    if ((m.property == "json" || m.property == "error" ||
         m.property == "redirect") &&
        m.object && m.object->kind == NodeKind::Identifier) {
        const auto& id = static_cast<const Identifier&>(*m.object);
        Binding binding;
        if (id.name == "Response" && lookup(id.name, binding) && binding.isAmbient) {
            inferArgs(call);
            const std::size_t n = call.arguments.size();
            const bool bad =
                (m.property == "json" && (n < 1 || n > 2)) ||
                (m.property == "error" && n != 0) ||
                (m.property == "redirect" && (n < 1 || n > 2));
            if (bad) {
                report(diagcode::kArityMismatch, anchorSpan(call.span),
                       m.property == "json"
                           ? "Response.json(data, init?) takes one or two arguments"
                           : m.property == "error"
                                 ? "Response.error() takes no arguments"
                                 : "Response.redirect(url, status?) takes one or two arguments");
            }
            out = networkObjectType(kResponse);
            return true;
        }
    }
    // Body-parse agent: `webserver.json()` etc namespace spelling.
    if ((m.property == "json" || m.property == "urlencoded" ||
         m.property == "text" || m.property == "raw" ||
         m.property == "multipart") &&
        m.object && m.object->kind == NodeKind::Identifier) {
        const auto& id = static_cast<const Identifier&>(*m.object);
        Binding binding;
        if (id.name == "webserver" && lookup(id.name, binding) && binding.isAmbient) {
            inferArgs(call);
            out = httpMiddleware();
            return true;
        }
    }
    // Regex-routing agent: (path, options, handler) 3-arg verb form + the
    // 1-arg settings reads (app.get("strict routing")).
    {
        const bool isVerb = m.property == "get" || m.property == "post" ||
                            m.property == "put" || m.property == "delete" ||
                            m.property == "patch" || m.property == "head" ||
                            m.property == "options" || m.property == "any" ||
                            m.property == "all";
        const Type recv = m.object ? typeOfExpr(*m.object) : Type::unknown();
        const bool isServer = recv.kind == TypeKind::Object && recv.name == kHttpServer;
        if (isServer && m.property == "use" && call.arguments.size() == 2) {
            const auto& handler = call.arguments[1];
            if (handler && handler->kind == NodeKind::ArrowFunction) {
                contextualArrowTypes_[handler->nodeId] = httpMiddleware();
            }
            inferArgs(call);
            FuncSig sig;
            sig.name = "use";
            sig.params = {Type::string(), Type::unionOf({httpMiddleware(), networkValue(kRouter), networkValue(kHttpServer)})};
            sig.ret = Type::voidType();
            checkArgs(sig, call);
            out = Type::voidType();
            return true;
        }
        // Express-completion: `app.use(subApp)` one-argument mount form.
        if (isServer && m.property == "use" && call.arguments.size() == 1 &&
            call.arguments[0]) {
            const Type argType = typeOfExpr(*call.arguments[0]);
            if (argType.kind == TypeKind::Object &&
                (argType.name == kHttpServer || argType.name == kRouter ||
                 argType.name == kwebserverApp)) {
                inferArgs(call);
                out = Type::voidType();
                return true;
            }
        }
        // Express-completion: `app.listen` host/backlog forms.
        if (isServer && m.property == "listen" &&
            call.arguments.size() >= 1 && call.arguments.size() <= 4) {
            inferArgs(call);
            const Type port = stdIntegerType(StdIntegerKind::Port, options_.typeSystem);
            FuncSig sig;
            sig.name = "listen";
            sig.ret = Type::voidType();
            const std::size_t n = call.arguments.size();
            sig.params = {port};
            sig.optional = {false};
            if (n >= 2) {
                // (port, callback) or (port, host[, backlog[, callback]])
                const Expr* second = call.arguments[1].get();
                const bool secondIsFn = second &&
                    (second->kind == NodeKind::ArrowFunction ||
                     typeOfExpr(const_cast<Expr&>(*second)).kind == TypeKind::Function);
                if (secondIsFn && n == 2) {
                    sig.params.push_back(callbackOf(0));
                    sig.optional.push_back(true);
                } else {
                    sig.params.push_back(Type::string());
                    sig.optional.push_back(false);
                    if (n >= 3) {
                        sig.params.push_back(Type::number());
                        sig.optional.push_back(false);
                    }
                    if (n >= 3) {
                        sig.params.push_back(callbackOf(0));
                        sig.optional.push_back(true);
                    }
                }
            }
            checkArgs(sig, call);
            out = Type::voidType();
            return true;
        }
        // Express-completion: `app.on("listening"|"error", cb)`.
        if (isServer && m.property == "on" && call.arguments.size() == 2) {
            std::string event;
            const Expr* first = call.arguments[0].get();
            if (first && first->kind == NodeKind::StringLiteral)
                event = static_cast<const StringLiteral&>(*first).value;
            const Expr* handler = call.arguments[1].get();
            if (handler && handler->kind == NodeKind::ArrowFunction) {
                contextualArrowTypes_[handler->nodeId] =
                    event == "error"
                        ? Type::function({Type::string()}, Type::voidType())
                        : callbackOf(0);
            }
            inferArgs(call);
            out = Type::voidType();
            return true;
        }
        // Express-completion: array paths / handler arrays on verbs
        // (HttpServer + Router + webserverApp receivers). The field rows
        // already widen the path parameter; the handler-array form is
        // typed permissively here (codegen emits the HandlerList call).
        {
            const bool isAppLike = isServer ||
                (recv.kind == TypeKind::Object &&
                 (recv.name == kRouter || recv.name == kwebserverApp));
            const bool isVerbName = m.property == "get" || m.property == "post" ||
                m.property == "put" || m.property == "delete" ||
                m.property == "patch" || m.property == "head" ||
                m.property == "options" || m.property == "any" ||
                m.property == "all";
            if (isAppLike && isVerbName && call.arguments.size() == 2 &&
                call.arguments[0] && call.arguments[1]) {
                const Expr* first = call.arguments[0].get();
                const Expr* second = call.arguments[1].get();
                const Type firstType = typeOfExpr(const_cast<Expr&>(*first));
                const bool arrayPath = first->kind == NodeKind::ArrayLiteral ||
                                       firstType.kind == TypeKind::Array;
                const bool arrayHandler =
                    second->kind == NodeKind::ArrayLiteral;
                if (arrayPath || arrayHandler) {
                    if (second->kind == NodeKind::ArrowFunction)
                        contextualArrowTypes_[second->nodeId] = httpRouteHandler();
                    inferArgs(call);
                    FuncSig sig;
                    sig.name = m.property;
                    sig.params = {Type::unknown(), Type::unknown()};
                    sig.ret = Type::voidType();
                    checkArgs(sig, call);
                    out = Type::voidType();
                    return true;
                }
            }
            // `app.get(name)` one-argument settings read on the webserver()
            // factory app (HttpServer handled below).
            if ((recv.kind == TypeKind::Object &&
                 recv.name == kwebserverApp) &&
                m.property == "get" && call.arguments.size() == 1) {
                inferArgs(call);
                out = ambient();
                return true;
            }
        }
        if (isVerb && isServer && call.arguments.size() == 3) {
            inferArgs(call);
            FuncSig sig;
            sig.name = m.property;
            sig.params = {Type::unknown(), Type::unknown(), httpRouteHandler()};
            sig.ret = Type::voidType();
            checkArgs(sig, call);
            if (auto* opts = call.arguments[1].get();
                opts && opts->kind == NodeKind::ObjectLiteral) {
                for (auto& prop : static_cast<const ObjectLiteral&>(*opts).properties) {
                    if (!prop || !prop->value) continue;
                    const std::string key = keyName(prop->key.get());
                    if (key != "caseSensitive" && key != "strict") {
                        report(diagcode::kTypeMismatch, anchorSpan(prop->span),
                               "unknown route option '" + key +
                                   "' (only 'caseSensitive' and 'strict' are supported)");
                    }
                }
            }
            out = Type::voidType();
            return true;
        }
        if (isServer && m.property == "get" && call.arguments.size() == 1) {
            // One-argument settings read (unified): ambient like the
            // settings family's `app.get`; the routing keys still lower to
            // the boolean getRoutingSetting read in codegen.
            inferArgs(call);
            out = ambient();
            return true;
        }
    }
    if (m.property != "json" || m.object == nullptr) return false;
    const Type recv = typeOfExpr(*m.object);
    if (recv.kind != TypeKind::Object) return false;
    if (recv.name != kFetchResponse && recv.name != kHttpRequest &&
        recv.name != kRequest && recv.name != kResponse) return false;
    if (call.typeArgs.empty() || !call.typeArgs.front()) return false;
    // `res.json<T>()` / `req.json<T>()` takes no arguments (docs 04 §network);
    // the explicit T substitutes into the promise exactly like
    // `JSON.parse<T>` (call_check.cpp's tryInferJsonCall), so `await
    // res.json<User>()` is the interface shape and `u.id` lowers through the
    // json record tables.
    Type value = Type::unknown();
    for (auto& ta : call.typeArgs) {
        if (!ta) continue;
        value = resolveType(*ta);
    }
    FuncSig sig;
    sig.annotatedReturn = true;
    sig.name = "json";
    sig.ret = promiseOf(value);
    checkArgs(sig, call);
    out = withType(call, sig.ret);
    return true;
}

}  // namespace cp3
