// =============================================================================
// src/std/network/runtime_server.cpp - `std/network` HTTP server.
//
// OWNERSHIP: the std/network family (src/std/network/**). Same selection rule as
// runtime.cpp (the std/network native package row, D68).
//
// The server is one uWS App per `createServer()` with a single wildcard route
// (`any("/*")`) and the routing itself lives here: routes and middleware run in
// registration order (webserver semantics), a handler stops the chain by
// answering, `next()` continues it, and a chain that ends without an answer
// replies 404. Request bodies are fully buffered before the chain runs. A
// handler may return a promise (an `async` handler): the dispatcher keeps the
// request alive and waits for it before it continues the chain or answers the
// 404. One handler that throws (a `Thrown` or any native exception) turns into
// a 500 for that request only - the server keeps serving. `listen`/`close`
// hold/release the runtime loop's external count, so a listening server keeps
// the program alive and a closed one lets it exit.
// =============================================================================
#include "cp3/std/network.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "App.h"
#include "HttpResponse.h"
#include "Loop.h"

#include "cp3/std/json.hpp"

#include "../runtime/runtime_loop.hpp"
#include "runtime_server_internal.hpp"

namespace cp3::runtime::network {
namespace {

using NativeRequest = detail::NativeRequest;
using NativeResponse = detail::NativeResponse;

std::string lowerAscii(const std::string& text) {
    std::string out = text;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

std::string ipv4Quad(unsigned a, unsigned b, unsigned c, unsigned d) {
    return std::to_string(a) + "." + std::to_string(b) + "." +
           std::to_string(c) + "." + std::to_string(d);
}

bool parseHexGroup(std::string_view part, unsigned& value) {
    if (part.empty() || part.size() > 4) return false;
    value = 0;
    for (char c : part) {
        unsigned digit = 0;
        if (c >= '0' && c <= '9') {
            digit = static_cast<unsigned>(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            digit = static_cast<unsigned>(c - 'a' + 10);
        } else if (c >= 'A' && c <= 'F') {
            digit = static_cast<unsigned>(c - 'A' + 10);
        } else {
            return false;
        }
        value = value * 16 + digit;
    }
    return true;
}

// uWS reports a peer address as the raw 4- or 16-byte socket form, and some
// builds hand back its textual IPv6 form instead. `req.ip` is documented text,
// so spell IPv4 (including IPv4-mapped IPv6, which is what a loopback IPv4
// client arrives as) in dotted-quad form and other IPv6 addresses as eight
// hexadecimal groups.
std::string remoteAddressText(std::string_view raw) {
    const auto* bytes = reinterpret_cast<const unsigned char*>(raw.data());
    if (raw.size() == 4) {
        return ipv4Quad(bytes[0], bytes[1], bytes[2], bytes[3]);
    }
    if (raw.size() == 16) {
        bool mapped = true;
        for (std::size_t i = 0; i < 10; ++i) {
            if (bytes[i] != 0) {
                mapped = false;
                break;
            }
        }
        if (mapped && bytes[10] == 0xff && bytes[11] == 0xff) {
            return ipv4Quad(bytes[12], bytes[13], bytes[14], bytes[15]);
        }
        char text[48];
        std::snprintf(text, sizeof text, "%x:%x:%x:%x:%x:%x:%x:%x",
                      static_cast<unsigned>((bytes[0] << 8) | bytes[1]),
                      static_cast<unsigned>((bytes[2] << 8) | bytes[3]),
                      static_cast<unsigned>((bytes[4] << 8) | bytes[5]),
                      static_cast<unsigned>((bytes[6] << 8) | bytes[7]),
                      static_cast<unsigned>((bytes[8] << 8) | bytes[9]),
                      static_cast<unsigned>((bytes[10] << 8) | bytes[11]),
                      static_cast<unsigned>((bytes[12] << 8) | bytes[13]),
                      static_cast<unsigned>((bytes[14] << 8) | bytes[15]));
        return text;
    }
    // The textual form: eight expanded hex groups. An IPv4-mapped address
    // (`0000:0000:0000:0000:0000:ffff:7f00:0001`) becomes dotted quad.
    unsigned groups[8] = {};
    std::size_t pos = 0;
    bool valid = true;
    for (std::size_t i = 0; i < 8; ++i) {
        const std::size_t colon = raw.find(':', pos);
        const std::string_view part =
            raw.substr(pos, colon == std::string_view::npos
                                ? std::string_view::npos
                                : colon - pos);
        if (!parseHexGroup(part, groups[i])) {
            valid = false;
            break;
        }
        if (i == 7) {
            valid = colon == std::string_view::npos;
            break;
        }
        if (colon == std::string_view::npos) {
            valid = false;
            break;
        }
        pos = colon + 1;
    }
    if (valid && groups[0] == 0 && groups[1] == 0 && groups[2] == 0 &&
        groups[3] == 0 && groups[4] == 0 && groups[5] == 0xffff) {
        return ipv4Quad(groups[6] >> 8, groups[6] & 0xff, groups[7] >> 8,
                        groups[7] & 0xff);
    }
    return std::string(raw);
}

std::string reasonPhrase(double code) {
    switch (static_cast<int>(code)) {
        case 200: return "OK";
        case 201: return "Created";
        case 202: return "Accepted";
        case 204: return "No Content";
        case 301: return "Moved Permanently";
        case 302: return "Found";
        case 304: return "Not Modified";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 422: return "Unprocessable Entity";
        case 429: return "Too Many Requests";
        case 500: return "Internal Server Error";
        case 502: return "Bad Gateway";
        case 503: return "Service Unavailable";
        default: return "Status";
    }
}

/// Percent-decoding for one query component (`%xx`, and `+` as space), the
/// URLSearchParams reading the documented `query: Map<string, string>` wants.
/// An invalid escape stays literal.
std::string percentDecode(const std::string& text) {
    const auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '+') {
            out.push_back(' ');
            continue;
        }
        if (c == '%' && i + 2 < text.size()) {
            const int hi = hex(text[i + 1]);
            const int lo = hex(text[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        out.push_back(c);
    }
    return out;
}

/// `key=value&k2=two` -> the documented `query` Map (a later duplicate key
/// wins, exactly like `Map.set`).
StringMap parseQuery(const std::string& text) {
    StringMap map = collections::makeMap<std::string, std::string>();
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t amp = text.find('&', start);
        const std::size_t end = amp == std::string::npos ? text.size() : amp;
        const std::string part = text.substr(start, end - start);
        if (!part.empty()) {
            const std::size_t eq = part.find('=');
            const std::string name =
                percentDecode(eq == std::string::npos ? part : part.substr(0, eq));
            const std::string value =
                eq == std::string::npos ? std::string() : percentDecode(part.substr(eq + 1));
            map->set(name, value);
        }
        if (amp == std::string::npos) break;
        start = amp + 1;
    }
    return map;
}

/// The request header block as the documented `headers` Map; names lower cased
/// like the JS Headers object.
StringMap requestHeaders(NativeRequest* req) {
    StringMap map = collections::makeMap<std::string, std::string>();
    for (const auto& [key, value] : *req) {
        auto name = lowerAscii(std::string(key));
        if (name == "accept-encoding") {
            if (auto previous = map->get(name)) {
                previous->append(", ").append(value);
                map->set(name, *previous);
                continue;
            }
        }
        map->set(name, std::string(value));
    }
    return map;
}

/// `req.cookies`: the `Cookie` header parsed into a map. Cookie pairs are
/// `name=value; ...`; values are NOT percent-decoded (webserver's parser
/// keeps them raw unless a decoder is configured).
StringMap parseCookies(const std::string& header) {
    StringMap map = collections::makeMap<std::string, std::string>();
    std::size_t start = 0;
    while (start < header.size()) {
        const std::size_t semi = header.find(';', start);
        const std::size_t end = semi == std::string::npos ? header.size() : semi;
        const std::string part = header.substr(start, end - start);
        const std::size_t eq = part.find('=');
        if (eq != std::string::npos) {
            std::string name = part.substr(0, eq);
            const std::string value = part.substr(eq + 1);
            // Trim the space after the `;` separator.
            const std::size_t first = name.find_first_not_of(' ');
            if (first != std::string::npos) {
                name = name.substr(first, name.find_last_not_of(' ') - first + 1);
            }
            map->set(name, value);
        }
        if (semi == std::string::npos) break;
        start = semi + 1;
    }
    return map;
}

}  // namespace

namespace detail {

/// State behind one `createServer()`. The uWS App is deliberately leaked (its
/// lifetime is the process, like every uWS context in this runtime); the routes
/// are kept alive by the wildcard handler capturing this impl. The definition
/// lives in runtime_server_internal.hpp so the scaled TU shares it.

}  // namespace detail

// =============================================================================
// HttpResponse
// =============================================================================
namespace {

using ResponseImpl = detail::ResponseImpl;
using detail::withNativeResponse;
using detail::NativeRes;

bool hasHeader(const ResponseImpl& impl, const char* name) {
    for (const auto& [key, value] : impl.headers) {
        if (lowerAscii(key) == name) return true;
    }
    return false;
}

/// Writes the status line and the buffered headers exactly once.
void startHead(ResponseImpl& impl) {
    if (impl.native == nullptr || impl.headStarted) return;
    impl.headStarted = true;
    withNativeResponse(impl.native, impl.ssl, [&](auto* res) {
        res->writeStatus(std::to_string(static_cast<long long>(impl.status)) + " " +
                         reasonPhrase(impl.status));
        for (const auto& [name, value] : impl.headers) {
            if (lowerAscii(name) == "content-length") continue;  // `end()` owns it
            res->writeHeader(name, value);
        }
    });
}

/// A static-site content type by file extension (`res.sendFile`); unknown
/// extensions are served as bytes.
std::string fileContentType(const std::string& path) {
    const std::size_t dot = path.find_last_of('.');
    if (dot == std::string::npos) return "application/octet-stream";
    const std::string ext = lowerAscii(path.substr(dot));
    if (ext == ".html" || ext == ".htm") return "text/html; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".js" || ext == ".mjs") return "text/javascript; charset=utf-8";
    if (ext == ".json") return "application/json; charset=utf-8";
    if (ext == ".txt") return "text/plain; charset=utf-8";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".png") return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".gif") return "image/gif";
    if (ext == ".ico") return "image/x-icon";
    if (ext == ".xml") return "application/xml; charset=utf-8";
    if (ext == ".wasm") return "application/wasm";
    return "application/octet-stream";
}

void prepareBody(HttpResponse& response, ResponseImpl& impl,
                 std::optional<std::size_t> size) {
    if (impl.bodyFilter && !impl.headStarted) {
        auto filter = std::move(impl.bodyFilter);
        if (filter->prepare(response, impl, size) && !impl.finished) {
            impl.bodyFilter = std::move(filter);
        }
    }
}

bool forbidsBody(double status) {
    return status < 200 || status == 204 || status == 205 || status == 304;
}

/// Writes a whole response or the tail of an existing chunked response.
void sendBuffered(HttpResponse& response, ResponseImpl& impl, std::string_view contentType,
                  std::string_view body = {}) {
    if (impl.finished) return;
    if (impl.native == nullptr) {
        impl.finished = true;
        return;
    }
    if (!contentType.empty() && !hasHeader(impl, "content-type")) {
        impl.headers.emplace_back("Content-Type", contentType);
    }
    const bool chunked = impl.headStarted;
    prepareBody(response, impl, body.size());
    if (impl.finished) return;
    if (impl.bodyFilter) body = impl.bodyFilter->encode(body, detail::ResponseWrite::Finish);
    impl.finished = true;
    startHead(impl);
    withNativeResponse(impl.native, impl.ssl, [&](auto* res) {
        if (!chunked && forbidsBody(impl.status)) {
            res->endWithoutBody(impl.status == 205 ? std::optional<std::size_t>(0) : std::nullopt);
            return;
        }
        if (impl.headRequest) {
            res->endWithoutBody(body.size());
            return;
        }
        if (chunked) {
            if (!body.empty()) res->write(body);
            res->end();
            return;
        }
        res->end(body);
    });
    impl.bodyFilter.reset();
}

}  // namespace

HttpResponse::HttpResponse() : impl_(std::make_shared<detail::ResponseImpl>()) {}

void HttpResponse::bindNative(void* native, bool ssl, bool headRequest) {
    if (impl_) {
        impl_->native = native;
        impl_->ssl = ssl;
        impl_->headRequest = headRequest;
        if (native == nullptr) impl_->bodyFilter.reset();
    }
}

bool HttpResponse::sent() const { return impl_ != nullptr && impl_->finished; }

HttpResponse& HttpResponse::status(double code) {
    if (impl_) impl_->status = code;
    return *this;
}

HttpResponse& HttpResponse::header(const std::string& name, const std::string& value) {
    if (impl_) impl_->headers.emplace_back(name, value);
    return *this;
}

void HttpResponse::text(const std::string& data, double code) {
    if (!impl_ || impl_->finished) return;
    if (code > 0) impl_->status = code;
    sendBuffered(*this, *impl_, "text/plain; charset=utf-8", data);
}

void HttpResponse::json(double data, double code) {
    if (!impl_ || impl_->finished) return;
    if (code > 0) impl_->status = code;
    sendBuffered(*this, *impl_, "application/json; charset=utf-8",
                 cp3::runtime::json::stringify(data));
}

void HttpResponse::json(const std::string& data, double code) {
    if (!impl_ || impl_->finished) return;
    if (code > 0) impl_->status = code;
    sendBuffered(*this, *impl_, "application/json; charset=utf-8",
                 cp3::runtime::json::stringify(data));
}

void HttpResponse::json(bool data, double code) {
    if (!impl_ || impl_->finished) return;
    if (code > 0) impl_->status = code;
    sendBuffered(*this, *impl_, "application/json; charset=utf-8",
                 cp3::runtime::json::stringify(data));
}

void HttpResponse::json(const ::cp3::runtime::json::Value& data, double code) {
    if (!impl_ || impl_->finished) return;
    if (code > 0) impl_->status = code;
    sendBuffered(*this, *impl_, "application/json; charset=utf-8",
                 cp3::runtime::json::stringify(data));
}

void HttpResponse::send(double code) {
    if (!impl_ || impl_->finished) return;
    if (code > 0) impl_->status = code;
    sendBuffered(*this, *impl_, "");
}

void HttpResponse::writeChunk(std::string_view chunk) {
    if (!impl_ || impl_->finished || impl_->native == nullptr || chunk.empty()) return;
    if (!impl_->headStarted && (impl_->headRequest || forbidsBody(impl_->status))) return;
    prepareBody(*this, *impl_, std::nullopt);
    if (impl_->finished) return;
    startHead(*impl_);
    if (impl_->bodyFilter) chunk = impl_->bodyFilter->encode(chunk, detail::ResponseWrite::Data);
    if (chunk.empty()) return;
    withNativeResponse(impl_->native, impl_->ssl, [chunk](auto* res) {
        res->write(chunk);  // no content-length written: uWS switches to chunked
    });
}

void HttpResponse::write(const std::string& chunk) {
    writeChunk(chunk);
}

void HttpResponse::write(const buffer::Buffer& chunk) {
    writeChunk(chunk.view());
}

void HttpResponse::flush() {
    if (!impl_ || impl_->finished || !impl_->headStarted || !impl_->native ||
        !impl_->bodyFilter) return;
    const auto chunk = impl_->bodyFilter->encode({}, detail::ResponseWrite::Flush);
    if (!chunk.empty()) {
        withNativeResponse(impl_->native, impl_->ssl, [chunk](auto* res) {
            res->write(chunk);
        });
    }
}

void HttpResponse::end() {
    if (!impl_ || impl_->finished) return;
    sendBuffered(*this, *impl_, "");
}

void HttpResponse::redirect(const std::string& url, double code) {
    if (!impl_ || impl_->finished) return;
    if (code <= 0) code = 302.0;
    impl_->status = code;
    impl_->headers.emplace_back("Location", url);
    sendBuffered(*this, *impl_, "text/plain; charset=utf-8");
}

HttpResponse& HttpResponse::cookie(const std::string& setCookieValue) {
    if (impl_) impl_->headers.emplace_back("Set-Cookie", setCookieValue);
    return *this;
}

void HttpResponse::sendFile(const std::string& path) {
    if (!impl_ || impl_->finished) return;
    std::ifstream in(path, std::ios::binary);
    std::string bytes;
    if (in) {
        bytes.assign(std::istreambuf_iterator<char>(in),
                     std::istreambuf_iterator<char>());
    } else {
        impl_->status = 404.0;
        sendBuffered(*this, *impl_, "text/plain; charset=utf-8", "Not Found");
        return;
    }
    sendBuffered(*this, *impl_, fileContentType(path), bytes);
}

// =============================================================================
// The uWS glue: one wildcard route feeds every request into the dispatcher
// (runtime_server_dispatch.cpp)
// =============================================================================
namespace {

using ServerImpl = detail::ServerImpl;
using detail::PendingRequest;
using detail::dispatch;

void onRequestData(const std::shared_ptr<PendingRequest>& pending, std::string_view chunk,
                   bool isLast) {
    if (pending->aborted) return;
    pending->body.append(chunk.data(), chunk.size());
    if (!isLast) return;
    pending->context.request.setBody(std::move(pending->body));
    dispatch(pending);
}

/// The request entry. Templated on the app flavor so the uWS response is the
/// concrete `uWS::HttpResponse<false|true>` (no virtuals on the hot path).
template <bool Ssl>
void onRequest(const std::shared_ptr<ServerImpl>& server, NativeRes<Ssl>* res,
               NativeRequest* req) {
    auto pending = std::make_shared<PendingRequest>();
    pending->server = server;
    pending->context.server = server.get();
    pending->context.request.method = std::string(req->getCaseSensitiveMethod());
    // `req.path` excludes the query string (docs 04 §network): uWS hands the
    // path and the raw query text separately (`getUrl` / `getQuery`).
    pending->context.request.path = std::string(req->getUrl());
    pending->context.request.setQuery(parseQuery(std::string(req->getQuery())));
    pending->context.request.setHeaders(requestHeaders(req));
    pending->context.request.setCookies(
        parseCookies(std::string(req->getHeader("cookie"))));
    pending->context.request.setRemoteAddress(
        remoteAddressText(res->getRemoteAddressAsText()));
    // `req.protocol`: the connection scheme ("http"/"https"; the SSL flavor
    // serves "https"). With trustProxy, the left-most `x-forwarded-proto` hop
    // decides instead.
    {
        std::string scheme = server && server->ssl ? "https" : "http";
        if (server && server->trustProxy) {
            const std::string fwd(req->getHeader("x-forwarded-proto"));
            if (!fwd.empty()) scheme = fwd.substr(0, fwd.find(','));
        }
        pending->context.request.setProtocol(scheme);
    }
    pending->context.response.bindNative(
        res, server && server->ssl, pending->context.request.method == "HEAD");
    res->onAborted([pending] {
        // The native response is gone: drop the pointer so a handler that
        // resumes later cannot write through it, and stop the chain.
        pending->aborted = true;
        pending->context.done = true;
        pending->context.response.bindNative(nullptr);
    });
    res->onData([pending](std::string_view chunk, bool isLast) {
        onRequestData(pending, chunk, isLast);
    });
}

}  // namespace

namespace detail {

template <bool Ssl>
void installWildcardRoute(const std::shared_ptr<ServerImpl>& impl, uWS::TemplatedApp<Ssl>* app) {
    if (!impl || app == nullptr) return;
    app->any("/*", [impl](NativeRes<Ssl>* res, NativeRequest* req) {
        onRequest(impl, res, req);
    });
}

template void installWildcardRoute<false>(const std::shared_ptr<ServerImpl>&,
                                          uWS::TemplatedApp<false>*);
template void installWildcardRoute<true>(const std::shared_ptr<ServerImpl>&,
                                         uWS::TemplatedApp<true>*);

}  // namespace detail

// =============================================================================
// HttpServer
// =============================================================================
HttpServer::HttpServer() : impl_(std::make_shared<detail::ServerImpl>()) {
    ensureLoop();
    // The uWS App flavor (App vs SSLApp) is chosen at listen() time, once
    // createServer({tls}) has had a chance to set TLS material.
}

void HttpServer::addRouteImpl(const char* method, const std::string& path,
                              detail::RouteFn handler) const {
    if (!impl_ || !handler) return;
    detail::ServerImpl::Route route;
    route.method = method;
    route.pattern = path;
    route.handler = std::move(handler);
    impl_->routes.push_back(std::move(route));
}

void HttpServer::addMiddlewareImpl(detail::RouteFn handler) const {
    if (!impl_ || !handler) return;
    detail::ServerImpl::Route route;
    route.method = "*";
    route.pattern = "*";
    route.handler = std::move(handler);
    impl_->routes.push_back(std::move(route));
}

/// Ledger L (appended): `app.onError(...)` storage.
void HttpServer::addParamImpl(const std::string& name, detail::ParamFn handler) const {
    if (!impl_ || !handler) return;
    impl_->paramHandlers.emplace_back(name, std::move(handler));
}

void HttpServer::setRoutingSetting(const std::string& key, bool value) const {
    if (!impl_) return;
    impl_->routingSettings[key] = value;
}

bool HttpServer::getRoutingSetting(const std::string& key) const {
    if (!impl_) return false;
    auto it = impl_->routingSettings.find(key);
    return it != impl_->routingSettings.end() ? it->second : false;
}

void HttpServer::setErrorHandlerImpl(detail::ErrorFn handler) const {
    if (!impl_) return;
    impl_->errorHandler = std::move(handler);
}

void HttpServer::setTrustProxy(bool on) const {
    if (!impl_) return;
    impl_->trustProxy = on;
}

void HttpServer::setTlsOptions(const tls::TlsOptions& options) const {
    if (!impl_) return;
    impl_->ssl = true;
    impl_->sslKeyFile = options.key;
    impl_->sslCertFile = options.cert;
    impl_->sslCaFile = options.ca;
    impl_->sslPassphrase = options.keyPassphrase;
}

void HttpServer::listen(double port, std::function<void()> callback) const {
    if (!impl_ || impl_->listening) return;
    if (impl_->scaled) {
        detail::scaledListen(impl_, port, callback);
        return;
    }
    if (impl_->ssl) {
        if (impl_->sslApp == nullptr) {
            ensureLoop();
            impl_->sslApp = new uWS::SSLApp(detail::sslAppOptions(*impl_));
            if (impl_->sslApp->constructorFailed()) {
                impl_->sslApp = nullptr;
                throw Thrown::make(
                    "std/network: could not create the TLS context (check tls.cert / tls.key)");
            }
        }
    } else if (impl_->app == nullptr) {
        ensureLoop();
        impl_->app = new uWS::App();  // leaked on purpose (process lifetime)
    }
    impl_->listening = true;
    retainNetwork();
    std::shared_ptr<detail::ServerImpl> impl = impl_;
    uWS::TemplatedApp<true>* sslApp = impl_->sslApp;
    uWS::TemplatedApp<false>* plainApp = impl_->app;
    if (impl->ssl) detail::installWildcardRoute<true>(impl, sslApp);
    else detail::installWildcardRoute<false>(impl, plainApp);
    const int bound = static_cast<int>(port);
    try {
        if (impl->ssl) {
            sslApp->listen(bound, [callback](us_listen_socket_t* socket) {
                if (socket == nullptr) {
                    throw Thrown::make("std/network: could not listen (port already in use?)");
                }
                if (callback) callback();
            });
        } else {
            plainApp->listen(bound, [callback](us_listen_socket_t* socket) {
                if (socket == nullptr) {
                    throw Thrown::make("std/network: could not listen (port already in use?)");
                }
                if (callback) callback();
            });
        }
    } catch (...) {
        // Binding failed: undo the pending-work retain before rethrowing.
        impl->listening = false;
        releaseNetwork();
        throw;
    }
}

void HttpServer::close() const {
    if (!impl_ || impl_->closed) return;
    if (impl_->scaled) {
        detail::scaledClose(impl_);
        return;
    }
    impl_->closed = true;
    if (impl_->ssl && impl_->sslApp != nullptr) {
        impl_->sslApp->close();  // closes the listen sockets and every connection
    } else if (impl_->app != nullptr) {
        impl_->app->close();
    } else {
        return;
    }
    if (impl_->listening) {
        impl_->listening = false;
        releaseNetwork();
    }
}

}  // namespace cp3::runtime::network
