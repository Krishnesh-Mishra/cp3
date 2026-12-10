// =============================================================================
// src/std/network/runtime_ws.cpp - `std/network` WebSocket API surface.
//
// OWNERSHIP: the std/network family (src/std/network/**). Same selection rule as
// runtime.cpp (the std/network native package row, D68).
//
// This TU defines the public WebSocket class (event slots + send/close) and
// WebSocketServer (one uWS App with a single `ws<WsUserData>` route at the
// configured path). Accepted connections become ordinary WebSocket handles:
// their native pointer is stored in the shared impl, and live connections are
// tracked per server so close events can retire them. The client transport
// (TCP, framing, handshake) is runtime_ws_client.cpp.
//
// The upgrade callback captures the HTTP request (method, path, query,
// headers, cookies, remote address, scheme) into the socket user data, so
// the connection listener's `req` argument is populated at `open`; the same
// callback negotiates the subprotocol against the server's allow-list.
// Ping/pong frames surface as "ping"/"pong" events in both directions (the
// client still auto-pongs, like uWS does), and `maxPayloadLength` defaults
// to 16 MiB here rather than uWS's 16 KiB.
// =============================================================================
#include "cp3/std/network.hpp"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <utility>

#include "App.h"
#include "Loop.h"
#include "LoopData.h"
#include "WebSocketContextData.h"

#include "../runtime/runtime_loop.hpp"
#include "runtime_ws.hpp"

namespace cp3::runtime::network {

// =============================================================================
// WsImpl event emission (shared by both directions)
// =============================================================================
namespace detail {

/// Per-connection user data for the uWS websocket context. uWS requires the
/// type to fit its socket extension; the actual handle state lives in the
/// `WsImpl` map below, keyed by the native pointer.
struct WsUserData {
    std::uint32_t reserved = 0;
    /// The negotiated subprotocol ("" when none was agreed).
    std::string protocol;
    /// The upgrade request, captured by the upgrade handler (the native
    /// socket does not exist yet there, so keying a side map by it later is
    /// not possible; uWS move-constructs this into the socket extension and
    /// destroys it with the socket, so owning strings are safe). The
    /// headers ride as one `"key: value\r\n"` joined block.
    std::string reqMethod;
    std::string reqPath;
    std::string reqFullUrl;
    std::string reqQuery;
    std::string reqIp;
    std::string reqScheme;
    std::string reqHeadersBlock;
};

void serverSend(WsImpl& impl, std::string_view data, uWS::OpCode op) {
    if (impl.native == nullptr) return;
    if (impl.ssl) {
        static_cast<uWS::WebSocket<true, true, WsUserData>*>(impl.native)->send(data, op);
    } else {
        static_cast<uWS::WebSocket<false, true, WsUserData>*>(impl.native)->send(data, op);
    }
}

void serverEnd(WsImpl& impl, int code, const std::string& reason) {
    if (impl.native == nullptr) return;
    if (impl.ssl) {
        static_cast<uWS::WebSocket<true, true, WsUserData>*>(impl.native)->end(code, reason);
    } else {
        static_cast<uWS::WebSocket<false, true, WsUserData>*>(impl.native)->end(code, reason);
    }
}

/// `terminate()` on a server socket: uWS `close()` drops the socket at once
/// (no close frame); its close handler still runs (`onServerClose`).
void serverTerminate(WsImpl& impl) {
    if (impl.native == nullptr) return;
    if (impl.ssl) {
        static_cast<uWS::WebSocket<true, true, WsUserData>*>(impl.native)->close();
    } else {
        static_cast<uWS::WebSocket<false, true, WsUserData>*>(impl.native)->close();
    }
}

std::size_t serverBufferedAmount(WsImpl& impl) {
    if (impl.native == nullptr) return 0;
    if (impl.ssl) {
        return static_cast<uWS::WebSocket<true, true, WsUserData>*>(impl.native)->getBufferedAmount();
    }
    return static_cast<uWS::WebSocket<false, true, WsUserData>*>(impl.native)->getBufferedAmount();
}

void WsImpl::emitOpen() {
    if (closed) return;
    opened = true;
    readyState = 1;
    const auto it = slots.find("open");
    if (it != slots.end() && it->second.none) it->second.none();
}

void WsImpl::emitKeyed(const std::string& event, const std::string& data, bool isBinary) {
    if (closed) return;
    const auto it = slots.find(event);
    if (it == slots.end()) return;
    // The documented payload is `string | Buffer`: the frame kind picks the
    // matching slot when the handler registered one, otherwise the payload
    // converts so a single handler still sees every frame (the pre-buffer
    // behavior for text handlers).
    if (isBinary) {
        if (it->second.binary) {
            it->second.binary(buffer::from(data));
        } else if (it->second.text) {
            it->second.text(data);
        } else if (it->second.none) {
            it->second.none();
        }
        return;
    }
    if (it->second.text) {
        it->second.text(data);
    } else if (it->second.binary) {
        it->second.binary(buffer::from(data));
    } else if (it->second.none) {
        it->second.none();
    }
}

void WsImpl::emitKeyed(const std::string& event, double code, const std::string& reason) {
    if (closed) return;
    const auto it = slots.find(event);
    if (it == slots.end()) return;
    if (it->second.pair) {
        it->second.pair(code, reason);
    } else if (it->second.none) {
        it->second.none();
    }
}

void WsImpl::emitMessage(const std::string& data, bool isBinary) {
    emitKeyed("message", data, isBinary);
}

void WsImpl::emitPing(const std::string& data, bool isBinary) {
    emitKeyed("ping", data, isBinary);
}

void WsImpl::emitPong(const std::string& data, bool isBinary) {
    emitKeyed("pong", data, isBinary);
}

void WsImpl::emitClose(double code, const std::string& reason) {
    if (closed) return;
    closed = true;
    readyState = 3;
    const auto it = slots.find("close");
    if (it == slots.end()) return;
    if (it->second.pair) {
        it->second.pair(code, reason);
    } else if (it->second.none) {
        it->second.none();
    }
}

void WsImpl::emitError(const std::string& message) {
    if (closed) return;
    const auto it = slots.find("error");
    if (it == slots.end()) return;
    if (it->second.thr) {
        it->second.thr(Thrown::make(message));
    } else if (it->second.none) {
        it->second.none();
    }
}

}  // namespace detail

// =============================================================================
// WebSocket
// =============================================================================
namespace {

/// Joins the array-form protocol offer with ", " ("" for a null/empty array).
std::string joinWsProtocols(const ::cp3::runtime::Array<std::string>& protocols) {
    if (!protocols) return {};
    std::string joined;
    for (const std::string& protocol : *protocols) {
        if (!joined.empty()) joined += ", ";
        joined += protocol;
    }
    return joined;
}

/// `send`/`ping`/`pong` are only legal on an OPEN socket.
void ensureWsOpen(const detail::WsImpl& impl) {
    if (impl.readyState != 1) {
        throw Thrown::make("std/network: WebSocket is not open");
    }
}

void ensureControlPayload(std::size_t size) {
    if (size > 123) {
        throw Thrown::make("std/network: WebSocket ping/pong payload too large");
    }
}

}  // namespace

WebSocket::WebSocket(const std::string& url)
    : WebSocket(url, std::string(), WebSocketClientOptions()) {}

WebSocket::WebSocket(const std::string& url, const std::string& protocols)
    : WebSocket(url, protocols, WebSocketClientOptions()) {}

WebSocket::WebSocket(const std::string& url, const std::string& protocols,
                     const WebSocketClientOptions& options)
    : impl_(std::make_shared<detail::WsImpl>()) {
    impl_->kind = detail::WsImpl::Kind::Client;
    impl_->readyState = 0;
    impl_->url = url;
    impl_->protocolsHeader = protocols;
    impl_->clientOptions = options;
    std::string host;
    int port = 80;
    std::string target;
    bool isTls = false;
    const std::string error = detail::parseWsUrl(url, host, port, target, isTls);
    if (!error.empty()) {
        throw Thrown::make(error);
    }
    ensureLoop();
    detail::wsClientStart(impl_, host, port, target, isTls);
}

WebSocket::WebSocket(const std::string& url, const ::cp3::runtime::Array<std::string>& protocols)
    : WebSocket(url, joinWsProtocols(protocols), WebSocketClientOptions()) {}

WebSocket::WebSocket(const std::string& url, const ::cp3::runtime::Array<std::string>& protocols,
                     const WebSocketClientOptions& options)
    : WebSocket(url, joinWsProtocols(protocols), options) {}

WebSocket WebSocket::adopt(void* native) {
    WebSocket socket;
    socket.impl_ = std::make_shared<detail::WsImpl>();
    socket.impl_->kind = detail::WsImpl::Kind::Server;
    socket.impl_->opened = true;
    socket.impl_->readyState = 1;
    socket.impl_->native = native;
    return socket;
}

void WebSocket::on(const std::string& event, std::function<void()> handler) const {
    if (impl_) impl_->slots[event].none = std::move(handler);
}

void WebSocket::on(const std::string& event, std::function<void(std::string)> handler) const {
    if (impl_) impl_->slots[event].text = std::move(handler);
}

void WebSocket::on(const std::string& event,
                   std::function<void(const buffer::Buffer&)> handler) const {
    if (impl_) impl_->slots[event].binary = std::move(handler);
}

void WebSocket::on(const std::string& event,
                   std::function<void(double, std::string)> handler) const {
    if (impl_) impl_->slots[event].pair = std::move(handler);
}

void WebSocket::on(const std::string& event, std::function<void(Thrown)> handler) const {
    if (impl_) impl_->slots[event].thr = std::move(handler);
}

int WebSocket::readyState() const {
    return impl_ ? impl_->readyState : CLOSED;
}

const std::string& WebSocket::url() const {
    static const std::string empty;
    return impl_ ? impl_->url : empty;
}

const std::string& WebSocket::protocol() const {
    static const std::string empty;
    return impl_ ? impl_->protocol : empty;
}

const std::string& WebSocket::extensions() const {
    static const std::string empty;
    return impl_ ? impl_->extensions : empty;
}

double WebSocket::bufferedAmount() const {
    if (!impl_) return 0.0;
    if (impl_->kind == detail::WsImpl::Kind::Server) {
        return static_cast<double>(detail::serverBufferedAmount(*impl_));
    }
    return static_cast<double>(detail::wsClientBufferedAmount(impl_));
}

void WebSocket::send(const std::string& data) const {
    if (!impl_) throw Thrown::make("std/network: WebSocket is not open");
    ensureWsOpen(*impl_);
    if (impl_->kind == detail::WsImpl::Kind::Server) {
        detail::serverSend(*impl_, data, uWS::OpCode::TEXT);
        return;
    }
    detail::wsClientSend(impl_, data);
}

void WebSocket::send(const buffer::Buffer& data) const {
    if (!impl_) throw Thrown::make("std/network: WebSocket is not open");
    ensureWsOpen(*impl_);
    const auto bytes = data.view();
    if (impl_->kind == detail::WsImpl::Kind::Server) {
        detail::serverSend(*impl_, bytes.empty() ? std::string_view("") : bytes,
                           uWS::OpCode::BINARY);
        return;
    }
    detail::wsClientSendBinary(impl_, bytes);
}

void WebSocket::ping(const std::string& data) const {
    if (!impl_) throw Thrown::make("std/network: WebSocket is not open");
    ensureWsOpen(*impl_);
    ensureControlPayload(data.size());
    if (impl_->kind == detail::WsImpl::Kind::Server) {
        detail::serverSend(*impl_, data, uWS::OpCode::PING);
        return;
    }
    detail::wsClientPing(impl_, data);
}

void WebSocket::ping(const buffer::Buffer& data) const {
    if (!impl_) throw Thrown::make("std/network: WebSocket is not open");
    ensureWsOpen(*impl_);
    const auto bytes = data.view();
    ensureControlPayload(bytes.size());
    if (impl_->kind == detail::WsImpl::Kind::Server) {
        detail::serverSend(*impl_, bytes, uWS::OpCode::PING);
        return;
    }
    detail::wsClientPing(impl_, bytes);
}

void WebSocket::pong(const std::string& data) const {
    if (!impl_) throw Thrown::make("std/network: WebSocket is not open");
    ensureWsOpen(*impl_);
    ensureControlPayload(data.size());
    if (impl_->kind == detail::WsImpl::Kind::Server) {
        detail::serverSend(*impl_, data, uWS::OpCode::PONG);
        return;
    }
    detail::wsClientPong(impl_, data);
}

void WebSocket::pong(const buffer::Buffer& data) const {
    if (!impl_) throw Thrown::make("std/network: WebSocket is not open");
    ensureWsOpen(*impl_);
    const auto bytes = data.view();
    ensureControlPayload(bytes.size());
    if (impl_->kind == detail::WsImpl::Kind::Server) {
        detail::serverSend(*impl_, bytes, uWS::OpCode::PONG);
        return;
    }
    detail::wsClientPong(impl_, bytes);
}

void WebSocket::close(double code, const std::string& reason) const {
    if (!impl_ || impl_->readyState >= CLOSING) return;
    impl_->readyState = CLOSING;
    if (impl_->kind == detail::WsImpl::Kind::Server) {
        detail::serverEnd(*impl_, static_cast<int>(code), reason);
        return;
    }
    // A still-CONNECTING client aborts its transport inside wsClientClose
    // (no close frame bytes); an OPEN one queues the close frame.
    detail::wsClientClose(impl_, code, reason);
}

void WebSocket::terminate() const {
    if (!impl_ || impl_->closed) return;
    if (impl_->kind == detail::WsImpl::Kind::Server) {
        impl_->readyState = CLOSING;
        detail::serverTerminate(*impl_);
        return;
    }
    impl_->readyState = CLOSING;
    detail::wsClientTerminate(impl_);
}

// =============================================================================
// WebSocketServer
// =============================================================================
namespace detail {

/// State behind one `new WebSocketServer({port, path})`. The uWS App is leaked
/// on purpose (process lifetime); live connections are tracked so the close
/// callback can retire the right handle.
struct WssImpl {
    uWS::App* app = nullptr;       // plain flavor
    uWS::SSLApp* sslApp = nullptr; // TLS flavor (only when tls options were passed)
    bool ssl = false;
    bool listening = false;
    bool closed = false;
    std::string host;                          // "" = all interfaces
    std::vector<std::string> allowedProtocols; // subprotocol allow-list
    double maxPayload = 0;                     // 0 = 16 MiB default
    double boundPort = 0;                      // requested, then resolved at listen
    // WS advanced extras (appended): per-message-deflate negotiation state,
    // the upgrade gate / protocol picker, the listen backlog (accepted and
    // ignored - this uWS version's listen `options` is a libusockets flag
    // bitmask, not a backlog; see startWss), client tracking, and the
    // "listening"/"error" listener slots with their pending-delivery state
    // (binding is synchronous in the constructor, so a handler registered
    // after the bind is delivered to at registration time - see
    // WebSocketServer::on).
    PerMessageDeflateOptions perMessageDeflate;
    uWS::CompressOptions compression = uWS::DISABLED;  // mapped in startWss
    std::function<bool(const WebSocketVerifyInfo&)> verifyClient;
    std::function<std::string(const std::vector<std::string>&, const HttpRequest&)>
        handleProtocols;
    double backlog = 0;
    bool clientTracking = true;
    std::function<void()> listening0;                          // "listening"
    std::function<void(const std::string&)> error0;            // "error"
    bool listenReady = false;     // the listen callback saw a socket
    bool listeningNotified = false;
    bool listenFailed = false;    // the listen callback saw nullptr
    bool errorDelivered = false;
    std::string listenError;      // pending listen-failure message
    std::function<void(WebSocket&)> connection0;              // (ws)
    std::function<void(WebSocket&, HttpRequest)> connection1; // (ws, req)
    std::map<void*, std::unique_ptr<WebSocket>> connections;
    // TLS material (outlives uWS context creation; the uWS app is leaked).
    std::string sslCertFile;
    std::string sslKeyFile;
    std::string sslCaFile;
    std::string sslPassphrase;
};

}  // namespace detail

namespace detail {

template <bool Ssl>
using NativeServerWs = uWS::WebSocket<Ssl, true, WsUserData>;

/// One `getRemoteAddressAsText` normalization for a WS upgrade request,
/// mirroring `remoteAddressText` (runtime_server.cpp): uWS spells an
/// IPv4-mapped IPv6 peer (a loopback IPv4 client on Windows) in expanded
/// hex groups (`0000:...:ffff:7f00:0001`), while `req.ip` is documented
/// dotted-quad text (`127.0.0.1`). The dotted `::ffff:a.b.c.d` spelling
/// normalizes the same way; everything else passes through unchanged.
static bool parseWsHexGroup(std::string_view part, unsigned& value) {
    if (part.empty() || part.size() > 4) return false;
    value = 0;
    for (const char c : part) {
        unsigned digit;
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

static std::string wsRemoteAddressText(std::string_view raw) {
    constexpr std::string_view kMappedPrefix = "::ffff:";
    if (raw.rfind(kMappedPrefix, 0) == 0) {
        const std::string_view quad = raw.substr(kMappedPrefix.size());
        unsigned parts[4] = {};
        std::size_t pos = 0;
        bool ok = true;
        for (std::size_t i = 0; i < 4 && ok; ++i) {
            const std::size_t dot = quad.find('.', pos);
            const std::string_view part =
                quad.substr(pos, dot == std::string_view::npos
                                     ? std::string_view::npos
                                     : dot - pos);
            if (part.empty() || part.size() > 3) {
                ok = false;
                break;
            }
            for (const char c : part) {
                if (c < '0' || c > '9') {
                    ok = false;
                    break;
                }
                parts[i] = parts[i] * 10 + static_cast<unsigned>(c - '0');
            }
            if (parts[i] > 255) ok = false;
            if (i == 3) {
                ok = ok && dot == std::string_view::npos;
                break;
            }
            if (dot == std::string_view::npos) {
                ok = false;
                break;
            }
            pos = dot + 1;
        }
        if (ok) return std::string(quad);
    }
    unsigned groups[8] = {};
    std::size_t pos = 0;
    bool valid = true;
    for (std::size_t i = 0; i < 8; ++i) {
        const std::size_t colon = raw.find(':', pos);
        const std::string_view part =
            raw.substr(pos, colon == std::string_view::npos
                                ? std::string_view::npos
                                : colon - pos);
        if (!parseWsHexGroup(part, groups[i])) {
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
        return std::to_string(groups[6] >> 8) + "." +
               std::to_string(groups[6] & 0xff) + "." +
               std::to_string(groups[7] >> 8) + "." +
               std::to_string(groups[7] & 0xff);
    }
    return std::string(raw);
}

static std::string trimWsText(std::string_view text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) return {};
    const std::size_t last = text.find_last_not_of(" \t\r\n");
    return std::string(text.substr(first, last - first + 1));
}

/// Percent-decoding for one query component, mirroring the HTTP server's
/// `parseQuery` (runtime_server.cpp): `%xx`, and `+` as space.
static std::string wsPercentDecode(const std::string& text) {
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

static StringMap parseWsQuery(const std::string& text) {
    StringMap map = collections::makeMap<std::string, std::string>();
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t amp = text.find('&', start);
        const std::size_t end = amp == std::string::npos ? text.size() : amp;
        const std::string part = text.substr(start, end - start);
        if (!part.empty()) {
            const std::size_t eq = part.find('=');
            const std::string name =
                wsPercentDecode(eq == std::string::npos ? part : part.substr(0, eq));
            const std::string value =
                eq == std::string::npos ? std::string() : wsPercentDecode(part.substr(eq + 1));
            map->set(name, value);
        }
        if (amp == std::string::npos) break;
        start = amp + 1;
    }
    return map;
}

static StringMap parseWsCookies(const std::string& header) {
    StringMap map = collections::makeMap<std::string, std::string>();
    std::size_t start = 0;
    while (start < header.size()) {
        const std::size_t semi = header.find(';', start);
        const std::size_t end = semi == std::string::npos ? header.size() : semi;
        const std::string part = header.substr(start, end - start);
        const std::size_t eq = part.find('=');
        if (eq != std::string::npos) {
            const std::string name = trimWsText(part.substr(0, eq));
            map->set(name, part.substr(eq + 1));
        }
        if (semi == std::string::npos) break;
        start = semi + 1;
    }
    return map;
}

static std::string lowerWsName(std::string name) {
    for (char& c : name) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return name;
}

/// The captured `"key: value\r\n"` header lines back into a headers Map
/// (names lower cased, like the HTTP server's request headers).
static StringMap parseWsHeadersBlock(const std::string& block) {
    StringMap map = collections::makeMap<std::string, std::string>();
    std::size_t start = 0;
    while (start < block.size()) {
        const std::size_t eol = block.find("\r\n", start);
        const std::size_t end = eol == std::string::npos ? block.size() : eol;
        const std::string line = block.substr(start, end - start);
        const std::size_t colon = line.find(':');
        if (colon != std::string::npos) {
            map->set(lowerWsName(trimWsText(line.substr(0, colon))),
                     trimWsText(line.substr(colon + 1)));
        }
        if (eol == std::string::npos) break;
        start = eol + 2;
    }
    return map;
}

/// The client-offered subprotocol list from one
/// `Sec-WebSocket-Protocol` header value (comma-split, trimmed, empties
/// dropped).
static std::vector<std::string> parseOfferedWsProtocols(const std::string& offeredHeader) {
    std::vector<std::string> offered;
    std::size_t start = 0;
    while (start <= offeredHeader.size()) {
        const std::size_t comma = offeredHeader.find(',', start);
        const std::size_t end = comma == std::string::npos ? offeredHeader.size() : comma;
        std::string one = trimWsText(std::string_view(offeredHeader).substr(start, end - start));
        if (!one.empty()) offered.push_back(std::move(one));
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return offered;
}

/// Subprotocol negotiation: the first offered protocol the allow-list
/// accepts, or (with no allow-list) the first offered one; "" for none.
static std::string chooseWsProtocol(const WssImpl& impl, const std::string& offeredHeader) {
    const std::vector<std::string> offered = parseOfferedWsProtocols(offeredHeader);
    if (offered.empty()) return {};
    if (impl.allowedProtocols.empty()) return offered.front();
    for (const std::string& one : offered) {
        if (std::find(impl.allowedProtocols.begin(), impl.allowedProtocols.end(), one) !=
            impl.allowedProtocols.end()) {
            return one;
        }
    }
    return {};
}

/// Builds the connection listener's `req` from the upgrade-time capture
/// held in the socket user data.
static HttpRequest buildWsRequest(const WsUserData& captured, bool ssl) {
    HttpRequest req;
    req.method = captured.reqMethod;
    req.path = captured.reqPath;
    req.originalUrl = captured.reqFullUrl;
    req.protocol = captured.reqScheme.empty() ? (ssl ? "wss" : "ws") : captured.reqScheme;
    req.ip = captured.reqIp;
    req.setQuery(parseWsQuery(captured.reqQuery));
    StringMap headers = parseWsHeadersBlock(captured.reqHeadersBlock);
    if (const auto cookie = headers->get("cookie")) {
        req.setCookies(parseWsCookies(*cookie));
    }
    req.setHeaders(std::move(headers));
    return req;
}

void onServerOpenImpl(const std::shared_ptr<WssImpl>& impl, bool ssl, void* native) {
    const WebSocket handle = WebSocket::adopt(native);
    // Read the captured upgrade request and the negotiated protocol out of
    // the user data BEFORE any handler runs (copying both out, so a handler
    // that closes the socket cannot invalidate them mid-flight).
    std::string negotiated;
    HttpRequest connectionReq;
    {
        WsUserData* captured = nullptr;
        if (ssl) {
            captured = static_cast<uWS::WebSocket<true, true, WsUserData>*>(native)->getUserData();
        } else {
            captured = static_cast<uWS::WebSocket<false, true, WsUserData>*>(native)->getUserData();
        }
        if (captured != nullptr && captured->reqMethod != "") {
            negotiated = captured->protocol;
            connectionReq = buildWsRequest(*captured, ssl);
        } else if (captured != nullptr) {
            negotiated = captured->protocol;
        }
    }
    if (const std::shared_ptr<detail::WsImpl> adopted = WebSocket::sharedImpl(handle)) {
        adopted->ssl = ssl;
        adopted->protocol = negotiated;
    }
    if (WebSocket::sharedImpl(handle) == nullptr) return;
    // The stored handle is what the connection listener receives: a `[&]`
    // capture of it in a nested handler stays valid for the life of the
    // connection (std::map nodes are stable), which is what generated closures
    // rely on. The listener runs with the entry already in place.
    WebSocket& stored = *impl->connections.emplace(native, std::make_unique<WebSocket>(handle))
                             .first->second;
    try {
        if (impl->connection1) {
            impl->connection1(stored, connectionReq);
        } else if (impl->connection0) {
            impl->connection0(stored);
        }
    } catch (...) {
        // A connection handler threw: close just this socket.
        if (ssl) {
            static_cast<uWS::WebSocket<true, true, WsUserData>*>(native)->end(1011, "handler error");
        } else {
            static_cast<uWS::WebSocket<false, true, WsUserData>*>(native)->end(1011, "handler error");
        }
    }
}

void onServerMessage(const std::shared_ptr<WssImpl>& impl, void* native,
                     std::string_view message, uWS::OpCode opCode) {
    if (opCode != uWS::OpCode::TEXT && opCode != uWS::OpCode::BINARY) return;
    const auto it = impl->connections.find(native);
    if (it == impl->connections.end() || it->second == nullptr) return;
    const std::shared_ptr<detail::WsImpl> connection = WebSocket::sharedImpl(*it->second);
    if (connection != nullptr) {
        connection->emitMessage(std::string(message), opCode == uWS::OpCode::BINARY);
    }
}

/// A ping from the peer: uWS has already auto-ponged before calling this
/// handler (WebSocketContext sends the PONG first), so registering the
/// handler only observes, never duplicates, the reply. The payload is a
/// byte string delivered through the text slot rules (`isBinary=false`),
/// exactly like a text message payload.
void onServerPing(const std::shared_ptr<WssImpl>& impl, void* native,
                  std::string_view payload) {
    const auto it = impl->connections.find(native);
    if (it == impl->connections.end() || it->second == nullptr) return;
    const std::shared_ptr<detail::WsImpl> connection = WebSocket::sharedImpl(*it->second);
    if (connection != nullptr) {
        connection->emitPing(std::string(payload), false);
    }
}

void onServerPong(const std::shared_ptr<WssImpl>& impl, void* native,
                  std::string_view payload) {
    const auto it = impl->connections.find(native);
    if (it == impl->connections.end() || it->second == nullptr) return;
    const std::shared_ptr<detail::WsImpl> connection = WebSocket::sharedImpl(*it->second);
    if (connection != nullptr) {
        connection->emitPong(std::string(payload), false);
    }
}

void onServerClose(const std::shared_ptr<WssImpl>& impl, void* native, int code,
                   std::string_view message) {
    const auto it = impl->connections.find(native);
    if (it == impl->connections.end() || it->second == nullptr) return;
    // Emit while the stored handle is still alive (`emitClose` runs the close
    // listeners), then retire the entry that nested handlers referenced.
    const std::shared_ptr<detail::WsImpl> connection = WebSocket::sharedImpl(*it->second);
    if (connection != nullptr) {
        connection->native = nullptr;
        connection->emitClose(static_cast<double>(code), std::string(message));
    }
    // Erase by key, not by `it`: a close handler may have called
    // wss.close(), which clears the map (and would invalidate `it`).
    impl->connections.erase(native);
}

/// uWS takes FILE paths for TLS, never inline PEM: validate the pair exists
/// and carries PEM markers (same rule as the HTTP server path).
void readTlsPemFile(const std::string& path, const char* field, const char* marker) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw Thrown::make(std::string("[ERR_TLS_INVALID_OPTIONS] tls.") + field +
                           " file not found or unreadable: " + path);
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string content = ss.str();
    if (content.find(marker) == std::string::npos) {
        throw Thrown::make(std::string("[ERR_TLS_INVALID_OPTIONS] tls.") + field +
                           " file does not contain '" + marker + "': " + path);
    }
}

/// One WebSocketServer app (plain App or TLS SSLApp) with the full RFC 6455
/// behavior registered; the flavor is a template parameter so the handlers
/// see the concrete uWS::WebSocket<false|true, ...> type.
template <bool Ssl>
void startWss(const std::shared_ptr<WssImpl>& impl, const std::string& path, double port) {
    using A = uWS::TemplatedApp<Ssl>;
    uWS::SocketContextOptions options{};
    if constexpr (Ssl) {
        options.key_file_name = impl->sslKeyFile.c_str();
        options.cert_file_name = impl->sslCertFile.c_str();
        if (!impl->sslPassphrase.empty()) options.passphrase = impl->sslPassphrase.c_str();
    }
    A* app = new A(options);  // leaked on purpose (process lifetime)
    if constexpr (Ssl) {
        if (app->constructorFailed()) {
            throw Thrown::make(
                "[ERR_TLS_INVALID_OPTIONS] could not create the TLS context (check tls.cert / tls.key)");
        }
    }
    typename A::template WebSocketBehavior<WsUserData> behavior;
    // perMessageDeflate -> the vendored `CompressOptions` enum (see the
    // mapping table on PerMessageDeflateOptions in network.hpp): shared
    // compressor+decompressor by default, the dedicated pair when a
    // no-context-takeover flag or a concurrency limit asks for per-socket
    // streams. `serverMaxWindowBits` (9..15) picks the dedicated compressor
    // size in dedicated mode only. `level`/`threshold` and the numeric
    // `concurrencyLimit` have no uWS counterpart and are ignored beyond
    // the shared/dedicated choice.
    {
        uWS::CompressOptions compression = uWS::DISABLED;
        const PerMessageDeflateOptions& pmd = impl->perMessageDeflate;
        if (pmd.enabled) {
            const bool dedicated = pmd.clientNoContextTakeover ||
                                   pmd.serverNoContextTakeover ||
                                   pmd.concurrencyLimit > 0;
            if (dedicated) {
                uWS::CompressOptions compressor = uWS::DEDICATED_COMPRESSOR;
                switch (pmd.serverMaxWindowBits) {
                    case 9: compressor = uWS::DEDICATED_COMPRESSOR_3KB; break;
                    case 10: compressor = uWS::DEDICATED_COMPRESSOR_8KB; break;
                    case 11: compressor = uWS::DEDICATED_COMPRESSOR_16KB; break;
                    case 12: compressor = uWS::DEDICATED_COMPRESSOR_32KB; break;
                    case 13: compressor = uWS::DEDICATED_COMPRESSOR_64KB; break;
                    case 14: compressor = uWS::DEDICATED_COMPRESSOR_128KB; break;
                    case 15: compressor = uWS::DEDICATED_COMPRESSOR_256KB; break;
                    default: break;
                }
                compression = static_cast<uWS::CompressOptions>(
                    compressor | uWS::DEDICATED_DECOMPRESSOR);
            } else {
                compression = static_cast<uWS::CompressOptions>(
                    uWS::SHARED_COMPRESSOR | uWS::SHARED_DECOMPRESSOR);
            }
        }
        behavior.compression = compression;
        impl->compression = compression;
    }
    // Documented change from uWS's 16 KiB default: one inbound message may
    // grow to 16 MiB unless the server configured a smaller cap.
    behavior.maxPayloadLength =
        impl->maxPayload > 0 ? static_cast<unsigned int>(impl->maxPayload) : 16u * 1024u * 1024u;
    behavior.ping = [impl](uWS::WebSocket<Ssl, true, WsUserData>* native, std::string_view payload) {
        onServerPing(impl, static_cast<void*>(native), payload);
    };
    behavior.pong = [impl](uWS::WebSocket<Ssl, true, WsUserData>* native, std::string_view payload) {
        onServerPong(impl, static_cast<void*>(native), payload);
    };
    // Capture the upgrade request into the socket user data (the native
    // socket pointer does not exist yet, so no side map can be keyed by it),
    // negotiate the subprotocol, then upgrade exactly like uWS's default
    // handler (App.h): key length was already checked by the ws route.
    behavior.upgrade = [impl](uWS::HttpResponse<Ssl>* res, uWS::HttpRequest* req,
                              us_socket_context_t* context) {
        WsUserData captured;
        captured.reqMethod = std::string(req->getCaseSensitiveMethod());
        captured.reqPath = std::string(req->getUrl());
        captured.reqFullUrl = std::string(req->getFullUrl());
        captured.reqQuery = std::string(req->getQuery());
        captured.reqScheme = Ssl ? "wss" : "ws";
        captured.reqIp = wsRemoteAddressText(res->getRemoteAddressAsText());
        std::string headersBlock;
        for (const auto& [key, value] : *req) {
            headersBlock.append(key);
            headersBlock.append(": ");
            headersBlock.append(value);
            headersBlock.append("\r\n");
        }
        captured.reqHeadersBlock = std::move(headersBlock);
        // verifyClient gate: refused upgrades answer 401 and never upgrade.
        // The info carries the captured upgrade request (origin header
        // value, TLS-ness of this flavor, the full HttpRequest shape the
        // connection listener would receive).
        if (impl->verifyClient) {
            HttpRequest verifyReq = buildWsRequest(captured, Ssl);
            WebSocketVerifyInfo info;
            if (const auto origin = verifyReq.headers->get("origin")) {
                info.origin = *origin;
            }
            info.secure = Ssl;
            info.req = verifyReq;
            bool accepted = false;
            try {
                accepted = impl->verifyClient(info);
            } catch (...) {
                accepted = false;
            }
            if (!accepted) {
                res->writeStatus("401 Unauthorized");
                res->end();
                return;
            }
        }
        std::string chosen;
        if (impl->handleProtocols) {
            // The callback's pick ("" = none) overrides the allow-list logic.
            HttpRequest handleReq = buildWsRequest(captured, Ssl);
            const std::vector<std::string> offered = parseOfferedWsProtocols(
                std::string(req->getHeader("sec-websocket-protocol")));
            try {
                chosen = impl->handleProtocols(offered, handleReq);
            } catch (...) {
                chosen.clear();
            }
        } else {
            chosen = chooseWsProtocol(
                *impl, std::string(req->getHeader("sec-websocket-protocol")));
        }
        captured.protocol = chosen;
        std::string_view extensions = req->getHeader("sec-websocket-extensions");
        if (uWS::hasBrokenCompression(req->getHeader("user-agent"))) {
            extensions = "";
        }
        // App.h force-disables behavior.compression under UWS_NO_ZLIB
        // ("Quick fix to disable any compression if set"), so the mapped
        // value never reaches the context data App::ws copies it into.
        // Re-apply it here (and lazily initialize the loop's mock zlib
        // streams the ws() registration skipped) so negotiation actually
        // happens: the mock DeflationStream/InflationStream pass bytes
        // through unchanged, so frames are flagged compressed but carry
        // raw payloads - readable by this runtime's client (which ignores
        // RSV1) and a documented deviation for real zlib clients.
        if (impl->perMessageDeflate.enabled) {
            if (auto* ctxData = static_cast<uWS::WebSocketContextData<Ssl, WsUserData>*>(
                    us_socket_context_ext(Ssl ? 1 : 0, context))) {
                ctxData->compression = impl->compression;
            }
            if (auto* loopData = static_cast<uWS::LoopData*>(
                    us_loop_ext(us_socket_context_loop(Ssl ? 1 : 0, context)))) {
                if (loopData->zlibContext == nullptr) {
                    loopData->zlibContext = new uWS::ZlibContext;
                    loopData->inflationStream = new uWS::InflationStream(
                        uWS::CompressOptions::DEDICATED_DECOMPRESSOR);
                    loopData->deflationStream = new uWS::DeflationStream(
                        uWS::CompressOptions::DEDICATED_COMPRESSOR);
                }
            }
        }
        res->template upgrade<WsUserData>(std::move(captured), req->getHeader("sec-websocket-key"),
                                          chosen, extensions, context);
    };
    behavior.open = [impl](uWS::WebSocket<Ssl, true, WsUserData>* native) {
        onServerOpenImpl(impl, Ssl, native);
    };
    behavior.message = [impl](uWS::WebSocket<Ssl, true, WsUserData>* native, std::string_view message,
                              uWS::OpCode opCode) {
        onServerMessage(impl, native, message, opCode);
    };
    behavior.close = [impl](uWS::WebSocket<Ssl, true, WsUserData>* native, int code,
                            std::string_view message) {
        onServerClose(impl, native, code, message);
    };
    // The documented default path "*" means every path. uWS routing treats
    // "*" as a literal pattern that does not match "/chat", so spell the
    // catch-all explicitly ("/*" is the App.h wildcard route). Explicit
    // paths register unchanged.
    const std::string routePath = path == "*" ? "/*" : path;
    app->template ws<WsUserData>(routePath, std::move(behavior));
    const auto onListen = [impl](us_listen_socket_t* socket) {
        if (socket == nullptr) {
            // Binding is synchronous during construction, so no "error"
            // handler can be registered yet: park the message as pending
            // (delivered at registration, or thrown from port()/clients()
            // when no handler ever registers - see WebSocketServer::on).
            // An already-registered handler (impossible today, kept for
            // the deferred-listen shape) fires immediately.
            impl->listenFailed = true;
            impl->listenError =
                "std/network: could not listen (port already in use?)";
            if (impl->error0 && !impl->errorDelivered) {
                impl->errorDelivered = true;
                const auto handler = impl->error0;
                handler(impl->listenError);
            }
            return;
        }
        const int local =
            us_socket_local_port(Ssl ? 1 : 0, reinterpret_cast<us_socket_t*>(socket));
        if (local > 0) impl->boundPort = static_cast<double>(local);
        impl->listenReady = true;
        if (impl->listening0 && !impl->listeningNotified) {
            impl->listeningNotified = true;
            const auto handler = impl->listening0;
            handler();
        }
    };
    // `backlog`: accepted and ignored. This uWS version's listen overloads
    // take an `int options` libusockets flag bitmask
    // (LIBUS_LISTEN_EXCLUSIVE_PORT etc.), not a listen() backlog, and no
    // overload accepts a backlog value.
    if (!impl->host.empty()) {
        app->listen(impl->host, static_cast<int>(port), onListen);
    } else {
        app->listen(static_cast<int>(port), onListen);
    }
    if constexpr (Ssl) impl->sslApp = app;
    else impl->app = app;
    if (impl->listenFailed) {
        impl->listening = false;  // nothing bound: retain nothing
        return;
    }
    impl->listening = true;
    retainNetwork();
}

}  // namespace detail

WebSocketServer::WebSocketServer(
    double port, std::string path, tls::TlsOptions tlsOptions, std::string host,
    std::vector<std::string> protocols, double maxPayload,
    PerMessageDeflateOptions perMessageDeflate,
    std::function<bool(const WebSocketVerifyInfo&)> verifyClient,
    std::function<std::string(const std::vector<std::string>&, const HttpRequest&)>
        handleProtocols,
    double backlog, bool clientTracking)
    : impl_(std::make_shared<detail::WssImpl>()) {
    impl_->host = std::move(host);
    impl_->allowedProtocols = std::move(protocols);
    impl_->maxPayload = maxPayload;
    impl_->perMessageDeflate = perMessageDeflate;
    impl_->verifyClient = std::move(verifyClient);
    impl_->handleProtocols = std::move(handleProtocols);
    impl_->backlog = backlog;
    impl_->clientTracking = clientTracking;
    impl_->boundPort = port;
    ensureLoop();
    if (loopHandle() == nullptr) return;
    if (!tlsOptions.cert.empty() || !tlsOptions.key.empty()) {
        // TLS requested: validate, then serve TLS only (fail closed).
        if (tlsOptions.cert.empty() || tlsOptions.key.empty()) {
            throw Thrown::make(
                "[ERR_TLS_INVALID_OPTIONS] WebSocketServer({tls}) requires tls.cert and tls.key (PEM file paths)");
        }
        detail::readTlsPemFile(tlsOptions.cert, "cert", "-----BEGIN CERTIFICATE-----");
        detail::readTlsPemFile(tlsOptions.key, "key", "PRIVATE KEY-----");
        impl_->ssl = true;
        impl_->sslCertFile = tlsOptions.cert;
        impl_->sslKeyFile = tlsOptions.key;
        impl_->sslPassphrase = tlsOptions.keyPassphrase;
        detail::startWss<true>(impl_, path, port);
        return;
    }
    detail::startWss<false>(impl_, path, port);
}

void WebSocketServer::on(const std::string& event, std::function<void(WebSocket&)> handler) const {
    if (!impl_ || event != "connection") return;
    impl_->connection0 = std::move(handler);
}

void WebSocketServer::on(const std::string& event,
                         std::function<void(WebSocket&, HttpRequest)> handler) const {
    if (!impl_ || event != "connection") return;
    impl_->connection1 = std::move(handler);
}

void WebSocketServer::on(const std::string& event, std::function<void()> handler) const {
    if (!impl_ || event != "listening") return;
    impl_->listening0 = handler;
    // The bind already happened (synchronously, in the constructor): a
    // handler registered afterwards is delivered to right here, once.
    if (impl_->listenReady && !impl_->listeningNotified) {
        impl_->listeningNotified = true;
        handler();
    }
}

void WebSocketServer::on(const std::string& event,
                         std::function<void(const std::string&)> handler) const {
    if (!impl_ || event != "error") return;
    impl_->error0 = handler;
    // A listen failure parked during construction is delivered to the
    // first error handler registered for it, exactly once.
    if (impl_->listenFailed && !impl_->errorDelivered) {
        impl_->errorDelivered = true;
        handler(impl_->listenError);
    }
}

namespace {

/// The pre-handler listen failure, thrown from `port()`/`clients()` when
/// no "error" handler was ever registered to receive it.
void throwPendingListenError(const detail::WssImpl& impl) {
    if (impl.listenFailed && !impl.errorDelivered) {
        throw Thrown::make(impl.listenError);
    }
}

}  // namespace

::cp3::runtime::Array<WebSocket> WebSocketServer::clients() const {
    // clientTracking=false: clients() reports nothing (the internal routing
    // map is still maintained so message/close delivery keeps working).
    if (impl_ && !impl_->clientTracking) {
        return ::cp3::runtime::makeArray<WebSocket>(std::vector<WebSocket>{});
    }
    if (impl_) throwPendingListenError(*impl_);
    std::vector<WebSocket> live;
    if (impl_) {
        live.reserve(impl_->connections.size());
        for (const auto& [native, handle] : impl_->connections) {
            (void)native;
            if (handle) live.push_back(*handle);
        }
    }
    return ::cp3::runtime::makeArray<WebSocket>(std::move(live));
}

double WebSocketServer::port() const {
    if (impl_) throwPendingListenError(*impl_);
    return impl_ ? impl_->boundPort : 0.0;
}

void WebSocketServer::close() const {
    if (!impl_ || impl_->closed) return;
    impl_->closed = true;
    if (impl_->ssl && impl_->sslApp != nullptr) {
        impl_->sslApp->close();
    } else if (impl_->app != nullptr) {
        impl_->app->close();
    } else {
        return;
    }
    impl_->connections.clear();
    if (impl_->listening) {
        impl_->listening = false;
        releaseNetwork();
    }
}

}  // namespace cp3::runtime::network
