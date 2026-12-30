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
// replies 404. Dispatch happens at HEADERS time: the request body streams
// into the request's shared FetchBodyState while the chain runs (buffered
// readers await its completion; `req.body` is its stream handle). A
// handler may return a promise (an `async` handler): the dispatcher keeps the
// request alive and waits for it before it continues the chain or answers the
// 404. One handler that throws (a `Thrown` or any native exception) turns into
// a 500 for that request only - the server keeps serving. `listen`/`close`
// hold/release the runtime loop's external count, so a listening server keeps
// the program alive and a closed one lets it exit.
// =============================================================================
#include "cp3/std/network.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "App.h"
#include "HttpResponse.h"
#include "Loop.h"
#include "libusockets.h"  // us_listen_socket_close (listen-only graceful stop)

#if !defined(_WIN32)
#include <netinet/in.h>
#include <netinet/tcp.h>
#endif
#include "cp3/parallel/worker.hpp"
#include <openssl/ssl.h>  // SSL_get_fd (ensureNoDelay, TLS flavor)

#include "cp3/std/json.hpp"

#include "../runtime/runtime_loop.hpp"
#include "runtime_server_internal.hpp"

namespace cp3::runtime::network {
#if defined(_WIN32)
namespace detail {
int listenSharedWindows(const std::shared_ptr<ServerImpl>& impl,
                        const std::string& host, int port);
}
#endif
namespace {

using NativeRequest = detail::NativeRequest;
using NativeResponse = detail::NativeResponse;

std::string lowerAsciiView(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

std::string lowerAscii(const std::string& text) {
    return lowerAsciiView(text);
}

/// ASCII case-insensitive equality without allocating (header-name checks on
/// the send path compared a freshly lower-cased copy per header before).
bool asciiEqualIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        char ca = a[i];
        char cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<char>(cb - 'A' + 'a');
        if (ca != cb) return false;
    }
    return true;
}

std::string ipv4Quad(unsigned a, unsigned b, unsigned c, unsigned d) {
    char buf[16];
    char* end = buf;
    for (unsigned octet : {a, b, c, d}) {
        if (end != buf) *end++ = '.';
        end = std::to_chars(end, buf + sizeof buf, octet).ptr;
    }
    return std::string(buf, end);
}

// uWS supplies the peer address as four or sixteen network-order bytes.
// Preserve its expanded IPv6 spelling and normalize mapped IPv4 addresses.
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
        std::snprintf(text, sizeof text,
                      "%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x",
                      bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5],
                      bytes[6], bytes[7], bytes[8], bytes[9], bytes[10], bytes[11],
                      bytes[12], bytes[13], bytes[14], bytes[15]);
        return text;
    }
    return std::string(raw);
}

std::string_view reasonPhraseView(double code) {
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

std::string reasonPhrase(double code) {
    return std::string(reasonPhraseView(code));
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
        // uWS lowercases field names in place while parsing the header block.
        std::string name(key);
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
StringMap parseCookies(std::string_view header) {
    StringMap map = collections::makeMap<std::string, std::string>();
    std::size_t start = 0;
    while (start < header.size()) {
        const std::size_t semi = header.find(';', start);
        const std::size_t end = semi == std::string_view::npos ? header.size() : semi;
        const std::string_view part = header.substr(start, end - start);
        const std::size_t eq = part.find('=');
        if (eq != std::string_view::npos) {
            std::string_view name = part.substr(0, eq);
            const std::string_view value = part.substr(eq + 1);
            // Trim the space after the `;` separator.
            const std::size_t first = name.find_first_not_of(' ');
            if (first != std::string_view::npos) {
                name = name.substr(first, name.find_last_not_of(' ') - first + 1);
            }
            map->set(std::string(name), std::string(value));
        }
        if (semi == std::string_view::npos) break;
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
        if (asciiEqualIgnoreCase(key, name)) return true;
    }
    return false;
}

/// Writes the status line and the buffered headers exactly once.
void startHead(ResponseImpl& impl) {
    if (impl.native == nullptr || impl.headStarted) return;
    impl.headStarted = true;
    withNativeResponse(impl.native, impl.ssl, [&](auto* res) {
        // Status line ("NNN phrase") in a stack buffer: the previous
        // to_string + concatenation allocated twice per response. A custom
        // statusMessage longer than the buffer keeps the allocating path.
        const long long code = static_cast<long long>(impl.status);
        if (code == 200 && impl.statusMessage.empty()) {
            res->writeStatus("200 OK");
        } else {
            const std::string_view phrase =
                impl.statusMessage.empty() ? reasonPhraseView(impl.status)
                                           : std::string_view(impl.statusMessage);
            char buf[128];
            const int n = std::snprintf(buf, sizeof buf, "%lld %.*s", code,
                                        static_cast<int>(phrase.size()), phrase.data());
            if (n > 0 && static_cast<std::size_t>(n) < sizeof buf) {
                res->writeStatus(std::string_view(buf, static_cast<std::size_t>(n)));
            } else {
                res->writeStatus(std::to_string(code) + " " + std::string(phrase));
            }
        }
        for (const auto& [name, value] : impl.headers) {
            if (asciiEqualIgnoreCase(name, "content-length")) continue;  // `end()` owns it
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

/// Fires the response's once-only finished hook (graceful-close in-flight
/// accounting). `aborted` distinguishes a dropped connection (no terminal
/// write) from a completed response.
void notifyResponseFinished(ResponseImpl& impl, bool aborted) {
    if (impl.finishNotified) return;
    impl.finishNotified = true;
    // Consume the owner before notifying. Completion and abort can race
    // through reentrant callbacks, but only the first sees an owner.
    auto owner = std::move(impl.accountingServer);
    if (owner) detail::noteRequestFinished(owner, impl.accountingSocket, aborted);
}

/// Drops the optional-write retained body (completion or abort). The swap
/// releases the buffer instead of leaving its capacity in the impl.
void releaseRetainedBody(ResponseImpl& impl) {
    impl.optionalWritePending = false;
    impl.retainedOffset = 0;
    std::string().swap(impl.retainedBody);
}

/// The terminal tail of every successful sendBuffered completion, in the
/// old end() ordering: mark finished, drop any retained body, reset the
/// body filter, then fire the once-only finished hook. On the
/// backpressured non-chunked path this runs from the onWritable retry that
/// reaches the end, not from the initial tryEnd.
void finishBufferedWrite(ResponseImpl& impl) {
    impl.finished = true;
    releaseRetainedBody(impl);
    impl.bodyFilter.reset();
    notifyResponseFinished(impl, false);
}

/// Writes a whole response or the tail of an existing chunked response.
void sendBuffered(HttpResponse& response, ResponseImpl& impl, std::string_view contentType,
                  std::string_view body = {}) {
    if (!response.statusMessage.empty()) impl.statusMessage = response.statusMessage;
    if (impl.finished) return;
    if (impl.native == nullptr) {
        impl.finished = true;
        releaseRetainedBody(impl);
        notifyResponseFinished(impl, true);
        return;
    }
    if (!contentType.empty() && !hasHeader(impl, "content-type")) {
        impl.headers.emplace_back("Content-Type", contentType);
    }
    const bool chunked = impl.headStarted;
    prepareBody(response, impl, body.size());
    if (impl.finished) {
        notifyResponseFinished(impl, false);
        return;
    }
    if (impl.bodyFilter) body = impl.bodyFilter->encode(body, detail::ResponseWrite::Finish);
    impl.finished = true;
    // Cork head+body so a response sent outside the HTTP parser (an async
    // handler resumed after an await) coalesces into one flush instead of
    // one send() per header fragment. Inside the parser the socket is
    // already corked and uWS runs the handler directly. Still synchronous:
    // `body` is only borrowed for this call - small bodies are memcpy'd
    // into the cork buffer, large ones go through uncork's direct send.
    //
    // The non-chunked path uses tryEnd (optional write) instead of end():
    // a partial write reports the accepted byte count and copies nothing,
    // where end() copies the remainder into the socket BackPressure buffer
    // and AsyncSocket::erase() re-copies it on every drain. Only when the
    // first tryEnd backpressures do we retain an owned copy of the body
    // (the caller's view can die with the handler) and retry the remainder
    // from onWritable; the finish notifications then fire from that retry
    // (finishBufferedWrite), exactly once. HEAD / forbids-body / chunked
    // paths are unchanged.
    const bool optionalWrite =
        !chunked && !impl.headRequest && !forbidsBody(impl.status);
    bool deferred = false;
    withNativeResponse(impl.native, impl.ssl, [&](auto* res) {
        res->cork([&] {
            startHead(impl);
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
            if (!optionalWrite) {
                res->end(body);
                return;
            }
            const auto firstTry = res->tryEnd(body, body.size());
            if (firstTry.second) return;  // responded: offset == totalSize
            // Backpressured (partial counts only, no copy in uWS): retain
            // the body and retry its remainder on each writable event. The
            // retry runs uncorked, like the canonical uWS sendfile pattern,
            // and returns tryEnd's ok so the writable handler skips its own
            // BackPressure drain (our retry already attempted it).
            deferred = true;
            if (!body.empty()) {
                impl.retainedBody.assign(body.data(), body.size());
            } else {
                impl.retainedBody.clear();
            }
            impl.retainedOffset =
                static_cast<std::size_t>(res->getWriteOffset());
            impl.optionalWritePending = true;
            const std::weak_ptr<ResponseImpl> weakSelf = impl.weakSelf;
            const std::size_t totalSize = body.size();
            res->onWritable([weakSelf, totalSize](
                                std::uintmax_t writableOffset) -> bool {
                auto implShared = weakSelf.lock();
                if (!implShared) return true;
                ResponseImpl& pendingImpl = *implShared;
                // Aborted/finished: never touch the native handle. The
                // socket's onAborted ran bindNative(nullptr) (native null,
                // retained body dropped) before this can fire again.
                if (pendingImpl.native == nullptr ||
                    pendingImpl.nativeAborted ||
                    !pendingImpl.optionalWritePending ||
                    pendingImpl.finishNotified) {
                    return true;
                }
                if (writableOffset >= totalSize) {
                    finishBufferedWrite(pendingImpl);
                    return true;
                }
                pendingImpl.retainedOffset =
                    static_cast<std::size_t>(writableOffset);
                bool retryOk = false;
                bool retryResponded = false;
                withNativeResponse(pendingImpl.native, pendingImpl.ssl,
                                   [&](auto* retryRes) {
                    const auto retry = retryRes->tryEnd(
                        std::string_view(pendingImpl.retainedBody)
                            .substr(static_cast<std::size_t>(writableOffset)),
                        totalSize);
                    retryOk = retry.first;
                    retryResponded = retry.second;
                });
                if (retryResponded) finishBufferedWrite(pendingImpl);
                return retryOk;
            });
        });
    });
    if (deferred && impl.optionalWritePending) return;
    finishBufferedWrite(impl);
}

}  // namespace

HttpResponse::HttpResponse() : impl_(std::make_shared<detail::ResponseImpl>()) {
    if (impl_) impl_->weakSelf = impl_;
}

void HttpResponse::bindNative(void* native, bool ssl, bool headRequest) {
    if (impl_) {
        impl_->native = native;
        impl_->ssl = ssl;
        impl_->headRequest = headRequest;
        if (native == nullptr) {
            // Abort/drop: cancel any pending optional-write retry and drop
            // its retained body before the finished hook fires (the native
            // response is gone; onWritable checks this flag first).
            impl_->nativeAborted = true;
            releaseRetainedBody(*impl_);
            impl_->bodyFilter.reset();
            // The connection dropped before a terminal write (onAborted):
            // release the in-flight slot exactly once.
            notifyResponseFinished(*impl_, true);
        }
    }
}

void HttpResponse::bindAccounting(const std::shared_ptr<detail::ServerImpl>& server, void* socket) {
    if (!impl_) return;
    impl_->accountingServer = server;
    impl_->accountingSocket = socket;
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

void HttpResponse::sendText(const std::string& data, double code) {
    if (!impl_ || impl_->finished) return;
    if (code > 0) impl_->status = code;
    sendBuffered(*this, *impl_, "text/html; charset=utf-8", data);
}

void HttpResponse::sendBytes(const buffer::Buffer& data, double code) {
    if (!impl_ || impl_->finished) return;
    if (code > 0) impl_->status = code;
    sendBuffered(*this, *impl_, "application/octet-stream", data.view());
}

void HttpResponse::sendJsonText(const std::string& jsonText, double code) {
    if (!impl_ || impl_->finished) return;
    if (code > 0) impl_->status = code;
    sendBuffered(*this, *impl_, "application/json; charset=utf-8", jsonText);
}

void HttpResponse::sendStatus(double code) {
    if (!impl_ || impl_->finished) return;
    impl_->status = code;
    sendBuffered(*this, *impl_, "text/plain; charset=utf-8",
                 reasonPhrase(code));
}

void HttpResponse::jsonpText(const std::string& jsonText, double code) {
    if (!impl_ || impl_->finished) return;
    if (code > 0) impl_->status = code;
    std::string callback;
    if (impl_->request != nullptr && impl_->request->query) {
        if (auto hit = impl_->request->query->get("callback")) callback = *hit;
    }
    if (callback.empty()) {
        sendBuffered(*this, *impl_, "application/json; charset=utf-8", jsonText);
    } else {
        sendBuffered(*this, *impl_, "text/javascript; charset=utf-8",
                     callback + "(" + jsonText + ");");
    }
}

void HttpResponse::bindRequest(HttpRequest* request) {
    if (impl_) impl_->request = request;
}

void HttpResponse::writeChunk(std::string_view chunk) {
    if (!statusMessage.empty() && impl_) impl_->statusMessage = statusMessage;
    if (!impl_ || impl_->finished || impl_->native == nullptr || chunk.empty()) return;
    if (!impl_->headStarted && (impl_->headRequest || forbidsBody(impl_->status))) return;
    prepareBody(*this, *impl_, std::nullopt);
    if (impl_->finished) return;
    // Corked like sendBuffered: head (first chunk only) + chunk framing
    // coalesce into one flush outside the parser; synchronous, so the
    // `chunk` view (or the filter's encode buffer) is only borrowed here.
    withNativeResponse(impl_->native, impl_->ssl, [&](auto* res) {
        res->cork([&] {
            startHead(*impl_);
            if (impl_->bodyFilter) chunk = impl_->bodyFilter->encode(chunk, detail::ResponseWrite::Data);
            if (chunk.empty()) return;
            res->write(chunk);  // no content-length written: uWS switches to chunked
        });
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
        withNativeResponse(impl_->native, impl_->ssl, [&](auto* res) {
            res->cork([&] { res->write(chunk); });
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
// Graceful close machinery (listen-only stop + in-flight drain).
// =============================================================================
namespace {

using ServerImpl = detail::ServerImpl;

void invokeCloseCallbacks(std::vector<std::function<void()>>& callbacks) {
    for (auto& callback : callbacks) {
        if (!callback) continue;
        try {
            callback();
        } catch (...) {
            // A throwing close callback must not take the loop down.
        }
    }
    callbacks.clear();
}

/// Final release for a single-loop server: close every remaining socket,
/// release the loop retain and fire the queued callbacks exactly once.
void completeCloseNow(const std::shared_ptr<ServerImpl>& impl) {
    if (!impl) return;
    std::vector<std::function<void()>> callbacks;
    {
        std::lock_guard<std::mutex> lock(impl->closeMutex);
        if (impl->closeCompleted) return;
        impl->closeCompleted = true;
        callbacks = impl->closeCallbacks;
        impl->closeCallbacks.clear();
        impl->pendingBySocket.clear();
    }
    impl->closed = true;
    if (impl->ssl && impl->sslApp != nullptr) {
        impl->sslApp->close();
    } else if (impl->app != nullptr) {
        impl->app->close();
    }
    bool wasListening = false;
    {
        std::lock_guard<std::mutex> lock(impl->closeMutex);
        wasListening = impl->listening;
        impl->listening = false;
    }
    if (wasListening) releaseNetwork();
    invokeCloseCallbacks(callbacks);
}

/// Schedules drain completion once after the client can read its response.
void scheduleCloseCompletion(const std::shared_ptr<ServerImpl>& impl) {
    {
        std::lock_guard<std::mutex> lock(impl->closeMutex);
        if (impl->closeCompleted || impl->closeScheduled) return;
        impl->closeScheduled = true;
    }
    ensureLoop();
    currentLoop().addTimer(5, [impl] { completeCloseNow(impl); });
}

void maybeScheduleWhenDrained(const std::shared_ptr<ServerImpl>& impl) {
    bool due = false;
    {
        std::lock_guard<std::mutex> lock(impl->closeMutex);
        due = impl->drainingClose && impl->inflight == 0 &&
              !impl->closeCompleted && !impl->closeScheduled;
    }
    if (due) scheduleCloseCompletion(impl);
}

/// Stops accepting NEW connections only (the held listen socket closes;
/// live connections keep draining).
void stopListenerOnly(const std::shared_ptr<ServerImpl>& impl) {
    if (!impl) return;
#if defined(_WIN32)
    if (auto stop = std::exchange(impl->stopSharedListener, {})) {
        stop();
        return;
    }
#endif
    void* token = nullptr;
    bool ssl = false;
    {
        std::lock_guard<std::mutex> lock(impl->closeMutex);
        if (impl->listenSocketClosed || impl->listenSocket == nullptr) return;
        impl->listenSocketClosed = true;
        token = impl->listenSocket;
        ssl = impl->ssl;
    }
    us_listen_socket_close(ssl ? 1 : 0,
                           static_cast<us_listen_socket_t*>(token));
}

}  // namespace

namespace detail {

bool noteRequestStarted(const std::shared_ptr<ServerImpl>& server, void* socketKey) {
    if (!server) return true;
    std::lock_guard<std::mutex> lock(server->closeMutex);
    ++server->inflight;
    if (!socketKey) return false;
    auto [it, inserted] = server->pendingBySocket.try_emplace(socketKey, 0);
    ++it->second;
    return inserted;
}

void noteRequestFinished(const std::shared_ptr<ServerImpl>& server, void* socketKey,
                         bool aborted) {
    if (!server) return;
    bool due = false;
    {
        std::lock_guard<std::mutex> lock(server->closeMutex);
        if (server->inflight > 0) --server->inflight;
        if (socketKey != nullptr) {
            auto it = server->pendingBySocket.find(socketKey);
            if (it != server->pendingBySocket.end()) {
                if (aborted) server->pendingBySocket.erase(it);
                else if (it->second > 0) --it->second;
            }
        }
        due = server->drainingClose && server->inflight == 0 &&
              !server->closeCompleted && !server->closeScheduled;
    }
    if (due) scheduleCloseCompletion(server);
}

}  // namespace detail

// =============================================================================
// The uWS glue: one wildcard route feeds every request into the dispatcher
// (runtime_server_dispatch.cpp)
// =============================================================================
namespace {

using ServerImpl = detail::ServerImpl;
using detail::PendingRequest;
using detail::dispatch;

/// One body chunk: appended to the shared body state (replaying to any
/// stream subscriber), the accumulation limit enforced chunk-by-chunk
/// (413 + a body-state error the readers/stream observe), completion on
/// the last chunk. Dispatch already happened at headers time, so this runs
/// concurrently with the handler chain; unread bodies simply keep draining
/// into the state until the last chunk.
void onRequestData(std::shared_ptr<PendingRequest> pending,
                   const std::shared_ptr<detail::FetchBodyState>& state,
                   std::string_view chunk, bool isLast) {
    if (pending->aborted) return;
    if (!state->complete && state->error.empty() && !chunk.empty()) {
        const double limit = pending->context.request.bodyLimit();
        if (limit >= 0 &&
            static_cast<double>(state->buffer.size() + chunk.size()) > limit) {
            state->finishError("request entity too large");
            pending->context.done = true;
            if (!pending->context.response.sent()) {
                pending->context.response.status(413).text("request entity too large");
            }
        } else {
            state->appendSegment(std::string(chunk));
        }
    }
    if (isLast && state->error.empty()) state->finishComplete();
}

/// uWS accepted sockets keep the OS default (Nagle on), unlike cp3's own
/// socket paths, which run with TCP_NODELAY ("default on in this
/// runtime"). With Nagle on, a small header write followed by body chunks
/// stalls behind the peer's delayed ACKs whenever the peer reads slowly —
/// the large-response collapse (1 MiB bodies at a few hundred req/s under
/// concurrent load instead of streaming freely). Set NODELAY from the
/// native handle on the first request for a tracked socket.
template <bool Ssl>
void ensureNoDelay(NativeRes<Ssl>* res) {
    void* handle = us_socket_get_native_handle(
        Ssl ? 1 : 0, reinterpret_cast<us_socket_t*>(res));
    if (handle == nullptr) return;
#if defined(_WIN32)
    const SOCKET fd =
        Ssl ? static_cast<SOCKET>(SSL_get_fd(static_cast<SSL*>(handle)))
            : static_cast<SOCKET>(reinterpret_cast<std::intptr_t>(handle));
    if (fd == INVALID_SOCKET) return;
    BOOL on = TRUE;
    (void)::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY,
                       reinterpret_cast<const char*>(&on), sizeof(on));
#else
    const int fd = Ssl ? SSL_get_fd(static_cast<SSL*>(handle))
                       : static_cast<int>(reinterpret_cast<std::intptr_t>(handle));
    if (fd < 0) return;
    int on = 1;
    (void)::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
#endif
}

// Preserve registration order. Any earlier applicable middleware or dynamic
// pattern needs normal dispatch, including its parameter and error hooks.
template <bool Ssl>
bool dispatchReply(const std::shared_ptr<ServerImpl>& server, NativeRes<Ssl>* res,
                   NativeRequest* req, std::size_t& firstUntried) {
    if (server->configuredApp || server->errorHandler || server->routes.empty() ||
        !server->routes.front().replyOnly) return false;
    const auto method = req->getCaseSensitiveMethod();
    const auto path = req->getUrl();
    // Pass the first untested index to ordinary dispatch. A miss in a long
    // prefix of literal routes must not cause another scan of that prefix.
    for (; firstUntried < server->routes.size(); ++firstUntried) {
        const auto& route = server->routes[firstUntried];
        if (!route.replyOnly) return false;
        if (route.method != "*" && route.method != method) continue;
        if (route.pattern != path) continue;
        if (req->getHeader("content-length").data() || req->getHeader("transfer-encoding").data())
            return false;
        // A user callback may append routes. Take the same snapshot as
        // runChain before invoking it, and keep response state for tryEnd.
        auto handler = route.handler;
        HttpResponse response;
        response.bindNative(res, Ssl, method == "HEAD");
        if (detail::noteRequestStarted(server, res)) ensureNoDelay<Ssl>(res);
        response.bindAccounting(server, res);
        res->onAborted([response]() mutable { response.bindNative(nullptr); });
        try {
            HttpRequest unused;
            Next next;
            handler(unused, response, next);
        } catch (...) {
            if (!response.sent()) response.status(500).text("internal server error");
        }
        return true;
    }
    return false;
}

template <bool Ssl>
void onRequest(const std::shared_ptr<ServerImpl>& server, NativeRes<Ssl>* res,
               NativeRequest* req) {
    std::size_t firstUntried = 0;
    if (dispatchReply(server, res, req, firstUntried)) return;
    auto pending = std::make_shared<PendingRequest>();
    pending->context.index = firstUntried;
    pending->server = server;
    pending->context.server = server.get();
    pending->context.request.method = std::string(req->getCaseSensitiveMethod());
    // `req.path` excludes the query string (docs 04 §network): uWS hands the
    // path and the raw query text separately (`getUrl` / `getQuery`).
    pending->context.request.path = std::string(req->getUrl());
    pending->context.request.queryString = std::string(req->getQuery());
    auto& request = pending->context.request;
    request.originalUrl = request.path;
    if (!request.queryString.empty()) {
        request.originalUrl += '?';
        request.originalUrl += request.queryString;
    }
    pending->context.request.setAppImpl(server.get(),
                                        std::shared_ptr<void>(pending->server));
    // Reuse the queryString copy above instead of copying getQuery() again.
    pending->context.request.setQuery(parseQuery(pending->context.request.queryString));
    pending->context.request.setHeaders(requestHeaders(req));
    pending->context.request.setCookies(parseCookies(req->getHeader("cookie")));
    pending->context.request.setRemoteAddress(
        remoteAddressText(res->getRemoteAddress()));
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
    // STREAMING BODY: install the shared body state, then dispatch NOW (at
    // headers time). Chunks arrive via onData below while the chain runs;
    // buffered readers await the state, stream subscribers replay from it.
    auto& bodyState = pending->bodyState;
    if (req->getHeader("content-length").data() || req->getHeader("transfer-encoding").data()) {
        bodyState = std::make_shared<detail::FetchBodyState>();
        request.setBodyState(bodyState);
    } else {
        // The parser emits only an empty terminal chunk for unframed requests.
        // Start a stream on first access, including during dispatch.
        request.expectEmptyBody();
    }
    pending->context.response.bindNative(
        res, server && server->ssl, pending->context.request.method == "HEAD");
    pending->context.response.bindRequest(&pending->context.request);
    if (detail::noteRequestStarted(server, res)) {
        ensureNoDelay<Ssl>(res);
    }
    pending->context.response.bindAccounting(server, res);
    res->onAborted([pending] {
        // The native response is gone: drop the pointer so a handler that
        // resumes later cannot write through it, stop the chain, and fail
        // the body state so awaiting readers/stream subscribers wake.
        pending->aborted = true;
        pending->context.done = true;
        pending->context.response.bindNative(nullptr);
        if (pending->bodyState) pending->bodyState->finishError("request aborted");
        else pending->context.request.finishEmptyBody(true);
    });
    res->onData([pending](std::string_view chunk, bool isLast) {
        if (pending->bodyState) onRequestData(pending, pending->bodyState, chunk, isLast);
        else if (isLast && !pending->aborted) pending->context.request.finishEmptyBody(false);
    });
    dispatch(pending);
}

}  // namespace

namespace detail {

template <bool Ssl>
void installWildcardRoute(const std::shared_ptr<ServerImpl>& impl, uWS::TemplatedApp<Ssl>* app) {
    if (!impl || app == nullptr) return;
    app->filter([impl](NativeRes<Ssl>* socket, int event) {
        if (event >= 0) return;
        std::lock_guard<std::mutex> lock(impl->closeMutex);
        impl->pendingBySocket.erase(socket);
    });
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
namespace detail {

::cp3::runtime::webserver::webserverApp& settingsAppFor(ServerImpl& impl) {
    if (!impl.settingsApp) {
        impl.settingsApp =
            std::make_shared<::cp3::runtime::webserver::webserverApp>();
        impl.settingsApp->settings.set(
            "trust proxy",
            ::cp3::runtime::webserver::SettingValue(impl.trustProxy));
    }
    return *impl.settingsApp;
}

}  // namespace detail

HttpServer HttpRequest::app() const {
    if (appImpl_ == nullptr) return HttpServer();
    auto* impl = static_cast<detail::ServerImpl*>(appImpl_);
    HttpServer server;
    server.impl_ = std::shared_ptr<detail::ServerImpl>(appKeepAlive_, impl);
    server.mountpath = mountPath.empty() ? "/" : mountPath;
    return server;
}

// =============================================================================
// HttpRequest streaming-body plumbing + the multipart/urlencoded parser
// (shared by req.formData()/req.file() here and the multipart() middleware
// in webserver/body-parse, which calls detail::parseRequestFormData).
// =============================================================================
namespace {

std::string trimParamText(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const std::size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

/// The bare media type of a Content-Type value (parameters stripped,
/// trimmed, lowercased).
std::string requestMediaType(const std::string& contentType) {
    return lowerAscii(trimParamText(contentType.substr(0, contentType.find(';'))));
}

std::string requestContentTypeOf(const HttpRequest& req) {
    if (!req.headers) return {};
    if (auto value = req.headers->get("content-type")) return *value;
    return {};
}

/// One `key=value` parameter of a structured header value (Content-Type /
/// Content-Disposition): quoted values are unescaped (`\"`/`\\` collapse to
/// the literal char), token values run to the next ';'. A real parameter
/// boundary (start, ';', space or tab) must precede the key, so searching
/// for `name=` cannot land inside `filename=`. Nullopt = param absent.
std::optional<std::string> headerParamValue(const std::string& text,
                                            const std::string& key) {
    const std::string needle = key + "=";
    std::size_t pos = 0;
    while ((pos = text.find(needle, pos)) != std::string::npos) {
        const bool boundary = pos == 0 || text[pos - 1] == ';' ||
                              text[pos - 1] == ' ' || text[pos - 1] == '\t';
        const std::size_t valueAt = pos + needle.size();
        if (boundary && valueAt <= text.size()) {
            if (valueAt < text.size() && text[valueAt] == '"') {
                std::string value;
                for (std::size_t i = valueAt + 1; i < text.size(); ++i) {
                    const char c = text[i];
                    if (c == '\\' && i + 1 < text.size()) {
                        value.push_back(text[++i]);
                    } else if (c == '"') {
                        return value;
                    } else {
                        value.push_back(c);
                    }
                }
                return value;  // unterminated quote: take the rest
            }
            const std::size_t end = text.find(';', valueAt);
            return trimParamText(
                end == std::string::npos ? text.substr(valueAt)
                                         : text.substr(valueAt, end - valueAt));
        }
        pos += needle.size();
    }
    return std::nullopt;
}

}  // namespace

namespace detail {

/// Collect-then-parse multipart/urlencoded decoding (the caller holds the
/// whole body; a streaming-to-disk parse is out of scope — memory caveat).
/// Preamble bytes before the first boundary and the epilogue after the
/// closing boundary are ignored. Quoted and token boundaries are both
/// accepted; part bodies end at the CRLF (or bare LF) before the next
/// boundary, and that separator is not part of the body. A part with a
/// `filename` parameter is a file entry (a std/data File at the cp3 reads:
/// name = filename, type = part Content-Type or application/octet-stream);
/// any other named part is a text entry. The collect is capped at 1000
/// parts (deeper input truncates — the byte limit is the caller's gate).
bool parseRequestFormData(const std::string& body, const std::string& contentType,
                          FormData& out) {
    const std::string mime = requestMediaType(contentType);
    if (mime == "application/x-www-form-urlencoded") {
        std::size_t pos = 0;
        while (pos <= body.size()) {
            const std::size_t amp = body.find('&', pos);
            const std::string part =
                amp == std::string::npos ? body.substr(pos)
                                         : body.substr(pos, amp - pos);
            if (!part.empty()) {
                const std::size_t eq = part.find('=');
                if (eq == std::string::npos) {
                    out.append(percentDecode(part), std::string());
                } else {
                    out.append(percentDecode(part.substr(0, eq)),
                               percentDecode(part.substr(eq + 1)));
                }
            }
            if (amp == std::string::npos) break;
            pos = amp + 1;
        }
        return true;
    }
    if (mime.rfind("multipart/", 0) != 0) return false;
    const auto boundary = headerParamValue(contentType, "boundary");
    if (!boundary || boundary->empty()) return false;
    const std::string delim = "--" + *boundary;
    // Finds the next delimiter at a line start (body start or after '\n');
    // `from` is where the search begins.
    auto findDelim = [&body, &delim](std::size_t from) -> std::size_t {
        std::size_t at = from;
        while ((at = body.find(delim, at)) != std::string::npos) {
            if (at == 0 || body[at - 1] == '\n') return at;
            at += delim.size();
        }
        return std::string::npos;
    };
    std::size_t pos = findDelim(0);
    if (pos == std::string::npos) return true;  // boundary never appears: empty form
    int parts = 0;
    while (pos != std::string::npos && parts < 1000) {
        std::size_t cursor = pos + delim.size();
        if (body.compare(cursor, 2, "--") == 0) break;  // closing: epilogue ignored
        // Optional transport padding, then the line break.
        while (cursor < body.size() &&
               (body[cursor] == ' ' || body[cursor] == '\t')) {
            ++cursor;
        }
        if (body.compare(cursor, 2, "\r\n") == 0) cursor += 2;
        else if (cursor < body.size() && body[cursor] == '\n') cursor += 1;
        // Part headers end at the first blank line (CRLF or bare LF).
        std::size_t headEnd = body.find("\r\n\r\n", cursor);
        std::size_t termLen = 4;
        if (headEnd == std::string::npos) {
            headEnd = body.find("\n\n", cursor);
            termLen = 2;
        }
        if (headEnd == std::string::npos) break;
        const std::string headBlock = body.substr(cursor, headEnd - cursor);
        const std::size_t bodyStart = headEnd + termLen;
        // The part body ends just before the line break + next delimiter.
        const std::size_t nextAt = findDelim(bodyStart);
        std::size_t partEnd = nextAt == std::string::npos ? body.size() : nextAt;
        if (partEnd > bodyStart && body[partEnd - 1] == '\n') {
            --partEnd;
            if (partEnd > bodyStart && body[partEnd - 1] == '\r') --partEnd;
        }
        const std::string partBody = body.substr(
            bodyStart, partEnd > bodyStart ? partEnd - bodyStart : 0);
        std::string disposition;
        std::string partContentType;
        bool hasPartContentType = false;
        std::size_t linePos = 0;
        while (linePos <= headBlock.size()) {
            const std::size_t eol = headBlock.find('\n', linePos);
            std::string line = eol == std::string::npos
                                   ? headBlock.substr(linePos)
                                   : headBlock.substr(linePos, eol - linePos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const std::size_t colon = line.find(':');
            if (colon != std::string::npos) {
                const std::string key =
                    lowerAscii(trimParamText(line.substr(0, colon)));
                const std::string value = trimParamText(line.substr(colon + 1));
                if (key == "content-disposition") disposition = value;
                else if (key == "content-type") {
                    partContentType = value;
                    hasPartContentType = true;
                }
            }
            if (eol == std::string::npos) break;
            linePos = eol + 1;
        }
        const auto name = headerParamValue(disposition, "name");
        const auto filename = headerParamValue(disposition, "filename");
        if (name) {
            ++parts;
            if (filename) {
                const std::string type = hasPartContentType
                                             ? partContentType
                                             : "application/octet-stream";
                FormData::Entry entry;
                entry.name = *name;
                entry.isBlob = true;
                entry.blob = buffer::Blob(partBody, type);
                entry.filename = *filename;
                entry.contentType = type;
                out.appendEntry(std::move(entry));
            } else {
                out.append(*name, partBody);
            }
        }
        pos = nextAt;
    }
    return true;
}

}  // namespace detail

void HttpRequest::BodySlot::materialize() const {
    state = std::make_shared<detail::FetchBodyState>();
    if (empty == Empty::Aborted) {
        state->finishError("request aborted");
    } else if (empty != Empty::Pending) {
        // Hand-built and upgrade requests also start with an empty body.
        state->complete = true;
        state->donePromise.fulfill();
    }
}

std::shared_ptr<detail::FetchBodyState> HttpRequest::bodyStateHandle() const {
    if (!bodySlot_.state) bodySlot_.materialize();
    return bodySlot_.state;
}

void HttpRequest::setCachedFormData(FormData form) const {
    formCache_ = std::make_shared<FormData>(std::move(form));
}

bool HttpRequest::hasCachedFormData() const { return formCache_ != nullptr; }

FormData HttpRequest::cachedFormData() const {
    return formCache_ ? *formCache_ : FormData();
}

Promise<FormData> HttpRequest::formData() const {
    // A cached parse (the multipart() middleware, or a first formData()
    // call) is returned as-is and stays re-readable.
    if (formCache_) return Promise<FormData>::resolve(*formCache_);
    const std::string contentType = requestContentTypeOf(*this);
    const std::string mime = requestMediaType(contentType);
    const bool supported =
        mime == "application/x-www-form-urlencoded" ||
        mime.rfind("multipart/", 0) == 0;
    if (!supported) {
        return Promise<FormData>::reject(Thrown::make(
            "TypeError: formData(): unsupported content-type '" + contentType + "'"));
    }
    auto state = bodyStateHandle();
    if (!detail::claimFetchBody(*state)) {
        return Promise<FormData>::reject(
            Thrown::make("TypeError: Body is unusable: body already used"));
    }
    return state->donePromise.then([this, state, contentType]() -> FormData {
        FormData parsed;
        if (!detail::parseRequestFormData(state->buffer, contentType, parsed)) {
            throw Thrown::make("TypeError: formData(): unsupported content-type '" +
                               contentType + "'");
        }
        formCache_ = std::make_shared<FormData>(parsed);
        return parsed;
    });
}

std::optional<buffer::File> HttpRequest::file(const std::string& name) const {
    if (!formCache_ && bodyComplete() && bodyError().empty()) {
        // Synchronous on-demand parse of the completed body.
        FormData parsed;
        if (detail::parseRequestFormData(bodyStateHandle()->buffer,
                                         requestContentTypeOf(*this), parsed)) {
            formCache_ = std::make_shared<FormData>(std::move(parsed));
        }
    }
    if (!formCache_) return std::nullopt;
    for (const auto& entry : formCache_->entries()) {
        if (entry.name == name && entry.isBlob) {
            return buffer::File(entry.blob.rawBytes(),
                                entry.contentType.empty() ? entry.blob.type()
                                                          : entry.contentType,
                                entry.filename, 0.0);  // lastModified 0 (documented)
        }
    }
    return std::nullopt;
}

HttpServer::HttpServer() : impl_(std::make_shared<detail::ServerImpl>()) {
    ensureLoop();
    // The uWS App flavor (App vs SSLApp) is chosen at listen() time, once
    // createServer({tls}) has had a chance to set TLS material.
}

HttpServer::HttpServer(double threads) {
    if (!std::isfinite(threads) || threads < 1.0 || threads != std::floor(threads)) {
        throw Thrown::make("std/network: createServer threads must be an integer >= 1");
    }
    if (threads > 1.0) {
        throw Thrown::make(
            "std/network: createServer() requires threads <= 1. Use a Worker cluster "
            "from std/concurrency (cp3 create server-multithreaded <app>).");
    }
    impl_ = std::make_shared<detail::ServerImpl>();
    ensureLoop();
}

void HttpServer::addRouteImpl(const char* method, const std::string& path,
                              detail::RouteFn handler, bool needsNext, bool replyOnly) const {
    if (!impl_ || !handler) return;
    detail::ServerImpl::Route route;
    route.method = method;
    route.pattern = path;
    route.needsNext = needsNext;
    route.replyOnly = replyOnly && path.find_first_of(":*") == std::string::npos;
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
    if (impl_->settingsApp) {
        impl_->settingsApp->settings.set(
            key, ::cp3::runtime::webserver::SettingValue(value));
    }
}

bool HttpServer::getRoutingSetting(const std::string& key) const {
    if (!impl_) return false;
    auto it = impl_->routingSettings.find(key);
    if (it != impl_->routingSettings.end()) return it->second;
    if (impl_->settingsApp) {
        if (auto v = impl_->settingsApp->settings.get(key)) return v->truthy();
    }
    return false;
}

// --- settings unification -------------------------------------------------
::cp3::runtime::webserver::Locals& HttpServer::settingsLocals() const {
    if (!impl_) {
        static ::cp3::runtime::webserver::Locals fallback;
        return fallback;
    }
    return detail::settingsAppFor(*impl_).locals;
}

const ::cp3::runtime::webserver::Settings& HttpServer::settingsTable() const {
    if (!impl_) {
        static ::cp3::runtime::webserver::Settings fallback;
        return fallback;
    }
    return detail::settingsAppFor(*impl_).settings;
}

HttpServer& HttpServer::setSetting(
    const std::string& name,
    ::cp3::runtime::webserver::SettingValue value) const {
    if (impl_) {
        auto& app = detail::settingsAppFor(*impl_);
        app.settings.set(name, value);
        if (name == "case sensitive routing" || name == "strict routing") {
            impl_->routingSettings[name] = value.truthy();
        }
        if (name == "trust proxy") impl_->trustProxy = value.truthy();
    }
    return *const_cast<HttpServer*>(this);
}

::cp3::runtime::webserver::SettingValue HttpServer::getSetting(
    const std::string& name) const {
    if (!impl_) return ::cp3::runtime::webserver::SettingValue();
    return detail::settingsAppFor(*impl_).getSetting(name);
}

HttpServer& HttpServer::enable(const std::string& name) const {
    if (impl_) {
        detail::settingsAppFor(*impl_).enable(name);
        if (name == "case sensitive routing" || name == "strict routing")
            impl_->routingSettings[name] = true;
    }
    return *const_cast<HttpServer*>(this);
}

HttpServer& HttpServer::disable(const std::string& name) const {
    if (impl_) {
        detail::settingsAppFor(*impl_).disable(name);
        if (name == "case sensitive routing" || name == "strict routing")
            impl_->routingSettings[name] = false;
    }
    return *const_cast<HttpServer*>(this);
}

bool HttpServer::enabled(const std::string& name) const {
    if (!impl_) return false;
    return detail::settingsAppFor(*impl_).enabled(name);
}

HttpServer& HttpServer::setEngine(
    const std::string& ext,
    ::cp3::runtime::webserver::ViewEngineFn handler) const {
    if (impl_) detail::settingsAppFor(*impl_).setEngine(ext, std::move(handler));
    return *const_cast<HttpServer*>(this);
}

std::string HttpServer::renderToString(
    const std::string& view,
    const ::cp3::runtime::webserver::Locals& options) const {
    if (!impl_) return std::string();
    return detail::settingsAppFor(*impl_).renderToString(view, options);
}

void HttpServer::setErrorHandlerImpl(detail::ErrorFn handler) const {
    if (!impl_) return;
    impl_->errorHandler = std::move(handler);
}

void HttpServer::installHttpFallback(void* app, bool ssl, int port) const {
    if (!impl_ || !app || impl_->listening || impl_->closed || impl_->ssl) {
        throw Thrown::make("std/network: mountHttp expects an unbound HTTP application without TLS options");
    }
    // The WebSocket listener owns the socket, TLS context and network retain.
    // Snapshot the routing configuration without copying listener state.
    auto routes = std::make_shared<detail::ServerImpl>();
    routes->routes = impl_->routes;
    routes->paramHandlers = impl_->paramHandlers;
    routes->errorHandler = impl_->errorHandler;
    routes->routingSettings = impl_->routingSettings;
    routes->settingsApp = impl_->settingsApp;
    routes->configuredApp = impl_->configuredApp;
    routes->trustProxy = impl_->trustProxy;
    routes->ssl = ssl;
    routes->boundPort = port;
    if (ssl) detail::installWildcardRoute<true>(routes, static_cast<uWS::SSLApp*>(app));
    else detail::installWildcardRoute<false>(routes, static_cast<uWS::App*>(app));
}

void HttpServer::markConfiguredApp() const {
    if (!impl_) return;
    impl_->configuredApp = true;
}

void HttpServer::setTrustProxy(bool on) const {
    if (!impl_) return;
    impl_->trustProxy = on;
    if (impl_->settingsApp) {
        impl_->settingsApp->settings.set(
            "trust proxy", ::cp3::runtime::webserver::SettingValue(on));
    }
}

void HttpServer::setTlsOptions(const tls::TlsOptions& options) const {
    if (!impl_) return;
    impl_->ssl = true;
    impl_->sslKeyFile = options.key;
    impl_->sslCertFile = options.cert;
    impl_->sslCaFile = options.ca;
    impl_->sslPassphrase = options.keyPassphrase;
}

namespace {

void listenImpl(const std::shared_ptr<detail::ServerImpl>& impl, double port,
                const std::string& host, std::function<void()> callback) {
    if (!impl || impl->listening) return;
    if (impl->ssl) {
        if (impl->sslApp == nullptr) {
            ensureLoop();
            impl->sslApp = new uWS::SSLApp(detail::sslAppOptions(*impl));
            if (impl->sslApp->constructorFailed()) {
                impl->sslApp = nullptr;
                throw Thrown::make(
                    "std/network: could not create the TLS context (check tls.cert / tls.key)");
            }
        }
    } else if (impl->app == nullptr) {
        ensureLoop();
        impl->app = new uWS::App();  // leaked on purpose (process lifetime)
    }
    impl->listening = true;
    retainNetwork();
    uWS::TemplatedApp<true>* sslApp = impl->sslApp;
    uWS::TemplatedApp<false>* plainApp = impl->app;
    if (impl->ssl) detail::installWildcardRoute<true>(impl, sslApp);
    else detail::installWildcardRoute<false>(impl, plainApp);
    const int bound = static_cast<int>(port);
    bool boundSuccessfully = false;
    auto done = [impl, callback, &boundSuccessfully](us_listen_socket_t* socket) {
        if (socket != nullptr) {
            // Held for a listen-only stop during a graceful drain.
            std::lock_guard<std::mutex> lock(impl->closeMutex);
            impl->listenSocket = socket;
            impl->listenSocketClosed = false;
            boundSuccessfully = true;
        }
        if (socket == nullptr) {
            impl->listening = false;
            releaseNetwork();
            const std::string message =
                "std/network: could not listen (port already in use?)";
            if (impl->listenErrorHandler) {
                impl->listenErrorHandler(message);
                return;
            }
            throw Thrown::make(message);
        }
        impl->boundPort = static_cast<int>(us_socket_local_port(
            impl->ssl ? 1 : 0, reinterpret_cast<us_socket_t*>(socket)));
        if (auto* cleanup = ::cp3::runtime::detail::workerCleanup) {
            cleanup->push_back([weak = std::weak_ptr(impl)] {
                if (auto live = weak.lock(); live && !live->closeCompleted) {
                    stopListenerOnly(live);
                    completeCloseNow(live);
                }
            });
        }
        if (callback) callback();
        if (impl->listeningHandler) impl->listeningHandler();
    };
    try {
#if defined(_WIN32)
        if (::cp3::runtime::detail::workerCleanup != nullptr) {
            const int listeningPort = detail::listenSharedWindows(impl, host, bound);
            if (listeningPort == 0) {
                done(nullptr);
                return;
            }
            impl->boundPort = listeningPort;
            boundSuccessfully = true;
            if (callback) callback();
            if (impl->listeningHandler) impl->listeningHandler();
            return;
        }
#endif
        if (impl->ssl) {
            if (!host.empty()) sslApp->listen(host, bound, done);
            else sslApp->listen(bound, done);
        } else {
            if (!host.empty()) plainApp->listen(host, bound, done);
            else plainApp->listen(bound, done);
        }
    } catch (...) {
        // Throwing from a user callback must leave a bound server tracked.
        if (impl->listening && !boundSuccessfully) {
            impl->listening = false;
            releaseNetwork();
        }
        throw;
    }
}

}  // namespace

void HttpServer::listen(double port, std::function<void()> callback) const {
    listenImpl(impl_, port, "", std::move(callback));
}

void HttpServer::listen(double port, const std::string& host,
                        std::function<void()> callback) const {
    listenImpl(impl_, port, host, std::move(callback));
}

void HttpServer::listen(double port, const std::string& host, double /*backlog*/,
                        std::function<void()> callback) const {
    // The backlog is accepted for Express parity; the vendored uWS listen
    // API exposes no backlog knob (see the header note).
    listenImpl(impl_, port, host, std::move(callback));
}

double HttpServer::addressPort() const {
    return impl_ ? static_cast<double>(impl_->boundPort) : 0.0;
}

void HttpServer::on(const std::string& event,
                    std::function<void()> handler) const {
    if (!impl_ || event != "listening") return;
    impl_->listeningHandler = std::move(handler);
}

void HttpServer::on(const std::string& event,
                    std::function<void(const std::string&)> handler) const {
    if (!impl_ || event != "error") return;
    impl_->listenErrorHandler = std::move(handler);
}

void HttpServer::use(const std::string& prefix, const HttpServer& sub) const {
    if (!impl_ || !sub.impl_ || sub.impl_ == impl_) return;
    sub.mountpath = prefix;
    const std::string base = prefix == "/" ? std::string() : prefix;
    const auto routes = sub.impl_->routes;  // mount-time snapshot (copy)
    for (const auto& route : routes) {
        detail::ServerImpl::Route copy = route;
        copy.replyOnly = false; // mounted handlers observe rewritten request paths
        if (copy.pattern == "*" || copy.pattern == "/*") {
            // Wildcard/regex-wrapper routes match against the full path, so
            // strip the prefix for the handler and restore it afterwards.
            copy.pattern = base + "/*";
            auto inner = route.handler;
            const std::string strip = base;
            copy.handler = [strip, inner](HttpRequest& req, HttpResponse& res,
                                          Next& next) mutable -> Promise<void> {
                const std::string savedPath = req.path;
                const std::string savedBase = req.baseUrl;
                const std::string savedMount = req.mountPath;
                if (req.originalUrl.empty()) req.originalUrl = savedPath;
                req.baseUrl = savedBase + strip;
                req.mountPath = strip;
                req.path = req.path.size() <= strip.size()
                               ? std::string("/")
                               : req.path.substr(strip.size());
                Next restoreNext([&req, savedPath, savedBase, savedMount, next]() mutable {
                    req.path = savedPath;
                    req.baseUrl = savedBase;
                    req.mountPath = savedMount;
                    next();
                });
                try {
                    auto result = inner(req, res, restoreNext);
                    if (result.settled()) {
                        req.path = savedPath;
                        req.baseUrl = savedBase;
                        req.mountPath = savedMount;
                        return result;
                    }
                    return result.then(
                        [&req, savedPath, savedBase, savedMount]() {
                            req.path = savedPath;
                            req.baseUrl = savedBase;
                            req.mountPath = savedMount;
                        },
                        [&req, savedPath, savedBase, savedMount](Thrown e) -> Promise<void> {
                            req.path = savedPath;
                            req.baseUrl = savedBase;
                            req.mountPath = savedMount;
                            throw e;
                        });
                } catch (...) {
                    req.path = savedPath;
                    req.baseUrl = savedBase;
                    req.mountPath = savedMount;
                    throw;
                }
            };
        } else {
            copy.pattern = base + (copy.pattern == "/" ? std::string() : copy.pattern);
            if (copy.pattern.empty()) copy.pattern = "/";
            auto inner = route.handler;
            const std::string mp = base;
            copy.handler = [mp, inner](HttpRequest& req, HttpResponse& res,
                                       Next& next) mutable -> Promise<void> {
                const std::string savedMount = req.mountPath;
                req.mountPath = mp;
                try {
                    auto result = inner(req, res, next);
                    if (result.settled()) {
                        req.mountPath = savedMount;
                        return result;
                    }
                    return result.then(
                        [&req, savedMount]() { req.mountPath = savedMount; },
                        [&req, savedMount](Thrown e) -> Promise<void> {
                            req.mountPath = savedMount;
                            throw e;
                        });
                } catch (...) {
                    req.mountPath = savedMount;
                    throw;
                }
            };
        }
        impl_->routes.push_back(std::move(copy));
    }
}

void HttpServer::close() const { close(std::function<void()>{}); }

void HttpServer::close(std::function<void()> callback) const {
    if (!impl_) return;

    bool force = false;
    {
        std::lock_guard<std::mutex> lock(impl_->closeMutex);
        if (impl_->closeCompleted || impl_->closed) return;
        force = impl_->drainingClose;
        impl_->drainingClose = true;
        if (callback) impl_->closeCallbacks.push_back(std::move(callback));
        if (force) impl_->closeScheduled = true;  // block the drain timer
    }
    if (force) {
        // A second close() while draining force-closes every socket now
        // (and fires the queued callbacks exactly once).
        completeCloseNow(impl_);
        return;
    }
    // First close: stop accepting (listen socket only — live connections
    // keep draining), then complete once the in-flight count reaches zero.
    stopListenerOnly(impl_);
    maybeScheduleWhenDrained(impl_);
}

void HttpServer::closeIdleConnections() const {
    if (!impl_) return;
    // Best effort (documented deviation): uWS exposes no socket iteration,
    // so this closes the sockets we tracked as idle (a response finished
    // on them and no new request took them). Peer disconnects remove their
    // entries through the uWS filter even after a successful response.
    std::vector<void*> idle;
    {
        std::lock_guard<std::mutex> lock(impl_->closeMutex);
        auto& sockets = impl_->pendingBySocket;
        for (auto it = sockets.begin(); it != sockets.end();) {
            if (it->second != 0) {
                ++it;
                continue;
            }
            idle.push_back(it->first);
            it = sockets.erase(it);
        }
    }
    const int ssl = impl_->ssl ? 1 : 0;
    for (void* key : idle) {
        auto* socket = static_cast<us_socket_t*>(key);
        if (us_socket_is_closed(ssl, socket)) continue;
        us_socket_close(ssl, socket, 0, nullptr);
    }
}

}  // namespace cp3::runtime::network
