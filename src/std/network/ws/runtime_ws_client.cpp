// =============================================================================
// src/std/network/runtime_ws_client.cpp - `std/network` WebSocket client.
//
// OWNERSHIP: the std/network family (src/std/network/**). Same selection rule as
// runtime.cpp (the std/network native package row, D68).
//
// Hand-rolled RFC 6455 client on libuv (uWS v20 ships only a stub ClientApp):
// TCP connect (+ uv_getaddrinfo for a host name), the HTTP/1.1 upgrade
// handshake with a `Sec-WebSocket-Accept` check (SHA-1 + base64), masked
// client frames, fragmentation reassembly, ping/pong and the close handshake.
// One socket, one request at a time; the runtime loop counts the client as
// pending work from `wsClientStart` until the socket is done.
// =============================================================================
#include "cp3/std/network.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <cstring>
#include <memory>
#include <string>
#include <utility>

#include <uv.h>

// Real per-message-deflate uses the vendored zlib directly (raw deflate,
// RFC 7692). The guard only preserves the old pass-through behavior for
// builds that still define UWS_NO_ZLIB for every TU (the cp3_runtime CMake
// library; the per-program native row no longer does - see native.hpp).
#if !defined(UWS_NO_ZLIB)
#include <zlib.h>
#endif

#include "../runtime/runtime_loop.hpp"
#include "runtime_ws.hpp"
#include "cp3/std/network/tls.hpp"

namespace cp3::runtime::network::detail {

/// The client transport state. At namespace scope on purpose: WsImpl::client is
/// a shared_ptr to it, so the implementation in the anonymous namespace below
/// and the entry points at the bottom share one definition.
struct WsClient {
    std::shared_ptr<WsImpl> impl;
    uv_tcp_t tcp{};
    uv_connect_t connect{};
    uv_getaddrinfo_t dns{};
    bool tcpReady = false;
    bool finished = false;
    bool closing = false;  // a close frame was queued; retire once it is out
    double closeCode = 1000.0;
    std::string closeReason;
    std::string host;
    int port = 80;
    std::string target;
    std::string key;
    std::string protocolsHeader;  // the Sec-WebSocket-Protocol offer ("" = none)
    // Node `ws` client options (copied from the impl at start): handshake
    // headers/origin, the inbound frame cap, the handshake deadline and the
    // per-message-deflate offer (see PerMessageDeflateOptions in
    // network.hpp). Outgoing data frames at/above the threshold are
    // deflated once the server accepts the extension; incoming RSV1 frames
    // are inflated (see the pmd* state below).
    WebSocketClientOptions options;
    // Negotiation result, parsed from the Sec-WebSocket-Extensions response
    // in tryFinishHandshake; the reset policy follows RFC 7692: the
    // inflater resets per message iff the server said
    // server_no_context_takeover, our deflater resets iff the response
    // carried client_no_context_takeover. Absence of a parameter means
    // context takeover is allowed (persistent stream).
    bool pmdNegotiated = false;  // we offered it and the server accepted it
    bool pmdServerNoTakeover = false;
    bool pmdClientNoTakeover = false;
    int pmdServerMaxWindowBits = 15;  // response cap for the inflater (9..15)
    int pmdClientMaxWindowBits = 15;  // response cap for our deflater (9..15)
#if !defined(UWS_NO_ZLIB)
    // Persistent raw-deflate streams (not per-message objects): plain
    // copies must never happen after init - WsClient lives behind a
    // shared_ptr and is only ever handled through it.
    z_stream inflateStream{};
    bool inflateReady = false;
    z_stream deflateStream{};
    bool deflateReady = false;
#endif
    bool fragmentCompressed = false;  // RSV1 seen on the current fragmented message
    uv_timer_t handshakeTimer{};
    bool handshakeTimerActive = false;
    bool handshakeTimerClosing = false;
    std::string buffer;  // received bytes
    std::string outbox;  // bytes queued for the socket
    bool writeActive = false;
    // bufferedAmount accounting: payload bytes handed to
    // send/sendBinary/ping/pong but not yet written out. Each queued frame's
    // payload size sits in `writePayloads` until its bytes move into a write
    // (plain: attached to the WriteRequest and settled in onWriteDone;
    // TLS: settled as soon as the pump accepts the bytes).
    std::size_t pendingPayload = 0;
    std::deque<std::size_t> writePayloads;
    std::uint8_t fragmentOpcode = 0;
    std::string fragment;
    // wss:// only: the TLS socket (SNI = host; verification against host on
    // by default). Null for plain ws://.
    std::shared_ptr<void> tls;
};

namespace {

// =============================================================================
// URL parsing (runtime_ws.hpp)
// =============================================================================
std::string parsePortText(const std::string& text, int& port) {
    if (text.empty() || text.size() > 5) return "bad port";
    int value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return "bad port";
        value = value * 10 + (c - '0');
    }
    if (value <= 0 || value > 65535) return "bad port";
    port = value;
    return {};
}

// =============================================================================
// The client transport helpers
// =============================================================================
void attachClient(uv_handle_t* handle, const std::shared_ptr<WsClient>& client) {
    handle->data = new std::shared_ptr<WsClient>(client);
}

std::shared_ptr<WsClient> clientOf(const uv_handle_t* handle) {
    auto* holder = static_cast<std::shared_ptr<WsClient>*>(handle->data);
    return holder == nullptr ? nullptr : *holder;
}

void detachClient(uv_handle_t* handle) {
    // Release the holder LAST: dropping it can free the client (and this
    // handle) while libuv is still inside the close callback.
    auto* holder = static_cast<std::shared_ptr<WsClient>*>(handle->data);
    handle->data = nullptr;
    delete holder;
}

void closeClientSocket(const std::shared_ptr<WsClient>& client) {
    if (!client->tcpReady) return;
    uv_handle_t* handle = reinterpret_cast<uv_handle_t*>(&client->tcp);
    if (uv_is_closing(handle)) return;
    uv_read_stop(reinterpret_cast<uv_stream_t*>(&client->tcp));
    uv_close(handle, [](uv_handle_t* closing) { detachClient(closing); });
}

void failClient(const std::shared_ptr<WsClient>& client, const std::string& message);

/// Stops the handshake deadline timer (if armed) and closes its handle;
/// the close callback releases the holder last, like the TCP handle.
void stopHandshakeTimer(const std::shared_ptr<WsClient>& client) {
    if (!client->handshakeTimerActive || client->handshakeTimerClosing) return;
    client->handshakeTimerActive = false;
    uv_handle_t* handle = reinterpret_cast<uv_handle_t*>(&client->handshakeTimer);
    if (uv_is_closing(handle)) return;
    client->handshakeTimerClosing = true;
    uv_timer_stop(&client->handshakeTimer);
    uv_close(handle, [](uv_handle_t* closing) { detachClient(closing); });
}

void onHandshakeTimer(uv_timer_t* timer) {
    const std::shared_ptr<WsClient> client =
        clientOf(reinterpret_cast<uv_handle_t*>(timer));
    if (client == nullptr || client->finished || client->impl->opened) return;
    // failClient -> finishClient -> stopHandshakeTimer closes this timer
    // from inside its own callback (libuv allows uv_close there; the
    // handle finishes closing after the callback returns).
    client->handshakeTimerActive = false;
    client->handshakeTimerClosing = true;
    uv_close(reinterpret_cast<uv_handle_t*>(timer),
             [](uv_handle_t* closing) { detachClient(closing); });
    failClient(client, "std/network: WebSocket handshake timed out");
}

/// Arms the handshake deadline on the runtime loop (`handshakeTimeout > 0`
/// only; covers DNS/connect/handshake until `open`).
void startHandshakeTimer(const std::shared_ptr<WsClient>& client) {
    const double timeoutMs = client->options.handshakeTimeout;
    if (!(timeoutMs > 0.0)) return;
    uv_loop_t* loop = static_cast<uv_loop_t*>(loopHandle());
    if (loop == nullptr) return;
    uv_timer_init(loop, &client->handshakeTimer);
    attachClient(reinterpret_cast<uv_handle_t*>(&client->handshakeTimer), client);
    const unsigned long long delay =
        static_cast<unsigned long long>(timeoutMs);
    if (uv_timer_start(&client->handshakeTimer, onHandshakeTimer, delay, 0) == 0) {
        client->handshakeTimerActive = true;
    } else {
        uv_close(reinterpret_cast<uv_handle_t*>(&client->handshakeTimer),
                 [](uv_handle_t* closing) { detachClient(closing); });
    }
}

/// Retires the client once: releases the runtime loop and closes the socket.
void finishClient(const std::shared_ptr<WsClient>& client) {
    if (client->finished) return;
    client->finished = true;
    stopHandshakeTimer(client);
#if !defined(UWS_NO_ZLIB)
    if (client->inflateReady) {
        inflateEnd(&client->inflateStream);
        client->inflateReady = false;
    }
    if (client->deflateReady) {
        deflateEnd(&client->deflateStream);
        client->deflateReady = false;
    }
#endif
    releaseNetwork();
    // Release the TLS socket (no-op for ws://): settling drops the
    // client <-> socket <-> slot cycle. The TLS pump pins its impl across
    // callbacks, so dropping the socket here cannot free it mid-flight.
    client->tls.reset();
    closeClientSocket(client);
}

void closeClient(const std::shared_ptr<WsClient>& client, double code, const std::string& reason) {
    if (client->finished) return;
    finishClient(client);
    client->impl->emitClose(code, reason);
}

void failClient(const std::shared_ptr<WsClient>& client, const std::string& message) {
    if (client->finished) return;
    if (!client->impl->closed) {
        client->impl->emitError(message);
    }
    const bool alreadyClosed = client->impl->closed;
    finishClient(client);
    if (!alreadyClosed) {
        client->impl->emitClose(1006.0, "");
    }
}

void flushWrites(const std::shared_ptr<WsClient>& client);

struct WriteRequest {
    uv_write_t req{};
    std::string data;
    std::shared_ptr<WsClient> client;
    std::size_t payloadBytes = 0;  // queued payload bytes this write carried
};

void onWriteDone(uv_write_t* req, int status) {
    auto* write = reinterpret_cast<WriteRequest*>(req);
    const std::shared_ptr<WsClient> client = std::move(write->client);
    const std::size_t payloadBytes = write->payloadBytes;
    delete write;
    client->pendingPayload =
        payloadBytes >= client->pendingPayload ? 0 : client->pendingPayload - payloadBytes;
    if (client->finished) return;
    client->writeActive = false;
    if (status < 0) {
        failClient(client, "std/network: could not write to the WebSocket");
        return;
    }
    if (client->closing && client->outbox.empty()) {
        const double code = client->closeCode;
        const std::string reason = client->closeReason;
        closeClient(client, code, reason);
        return;
    }
    flushWrites(client);
}

/// Sum of the queued payload sizes waiting for their bytes to move, taken
/// out of the deque (the bytes themselves ride along in the same flush).
std::size_t takeQueuedPayload(const std::shared_ptr<WsClient>& client) {
    std::size_t sum = 0;
    for (const std::size_t size : client->writePayloads) sum += size;
    client->writePayloads.clear();
    return sum;
}

void flushWrites(const std::shared_ptr<WsClient>& client) {
    if (client->finished || client->writeActive || client->outbox.empty()) return;
    if (client->tls) {
        // TLS frames go out through the TlsSocket pump synchronously into its
        // engine; no external write-completion tracking (close finishes via
        // the peer's EOF like the plain path), so the queued payload settles
        // right after the handoff.
        static_cast<network::tls::TlsSocket*>(client->tls.get())->write(std::move(client->outbox));
        client->outbox.clear();
        const std::size_t moved = takeQueuedPayload(client);
        client->pendingPayload = moved >= client->pendingPayload ? 0 : client->pendingPayload - moved;
        return;
    }
    auto* write = new WriteRequest;
    write->client = client;
    write->payloadBytes = takeQueuedPayload(client);
    write->data = std::move(client->outbox);
    client->outbox.clear();
    client->writeActive = true;
    uv_buf_t buf = uv_buf_init(write->data.data(), static_cast<unsigned int>(write->data.size()));
    uv_stream_t* stream = reinterpret_cast<uv_stream_t*>(&client->tcp);
    if (uv_write(&write->req, stream, &buf, 1, onWriteDone) != 0) {
        delete write;
        client->writeActive = false;
        failClient(client, "std/network: could not write to the WebSocket");
    }
}

/// Parses the accepted `Sec-WebSocket-Extensions` response into the pmd*
/// negotiation state. Only an extension we actually offered counts as
/// negotiated (never start compressing on a server's say-so alone);
/// window-bit parameters clamp to zlib's usable 9..15 (8 raises to 9,
/// mirroring uWS's negotiateCompression; 1/absent/unparsable means any).
void negotiateWsPmd(const std::shared_ptr<WsClient>& client) {
    const WebSocketClientOptions& options = client->options;
    if (!options.hasPerMessageDeflate || !options.perMessageDeflate.enabled) return;
    std::string extensions = client->impl->extensions;
    for (char& c : extensions) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    if (extensions.find("permessage-deflate") == std::string::npos) return;
    client->pmdNegotiated = true;
    client->pmdServerNoTakeover =
        extensions.find("server_no_context_takeover") != std::string::npos;
    client->pmdClientNoTakeover =
        extensions.find("client_no_context_takeover") != std::string::npos;
    const auto windowBits = [&extensions](const char* name) {
        const std::size_t at = extensions.find(name);
        if (at == std::string::npos) return 15;
        std::size_t pos = at + std::string_view(name).size();
        int value = 0;
        bool any = false;
        while (pos < extensions.size() && extensions[pos] >= '0' && extensions[pos] <= '9') {
            value = value * 10 + (extensions[pos] - '0');
            ++pos;
            any = true;
        }
        if (!any) return 15;
        if (value == 8) return 9;
        if (value < 9 || value > 15) return 15;
        return value;
    };
    client->pmdServerMaxWindowBits = windowBits("server_max_window_bits=");
    client->pmdClientMaxWindowBits = windowBits("client_max_window_bits=");
}

#if !defined(UWS_NO_ZLIB)
/// Inflates one complete reassembled message payload in place: raw deflate
/// with the RFC 7692 tail (00 00 FF FF) stripped on the wire, so the tail
/// is re-appended first (the same shape uWS's InflationStream uses). The
/// stream persists across messages unless the negotiated
/// server_no_context_takeover demands a per-message reset. Returns false
/// on any zlib error or when the result would exceed maxInflated (the
/// client's maxPayload cap, applied as strictly as uWS applies its own).
bool wsInflateMessage(WsClient& client, std::string& payload, std::size_t maxInflated) {
    if (!client.inflateReady) {
        if (inflateInit2(&client.inflateStream, -client.pmdServerMaxWindowBits) != Z_OK) {
            return false;
        }
        client.inflateReady = true;
    } else if (client.pmdServerNoTakeover) {
        if (inflateReset(&client.inflateStream) != Z_OK) return false;
    }
    std::string compressed = payload;
    const unsigned char tail[4] = {0x00, 0x00, 0xFF, 0xFF};
    compressed.append(reinterpret_cast<const char*>(tail), sizeof(tail));
    z_stream& zs = client.inflateStream;
    zs.next_in = reinterpret_cast<Bytef*>(compressed.data());
    zs.avail_in = static_cast<uInt>(compressed.size());
    std::string out;
    char chunk[16384];
    int err = Z_OK;
    do {
        zs.next_out = reinterpret_cast<Bytef*>(chunk);
        zs.avail_out = static_cast<uInt>(sizeof(chunk));
        err = ::inflate(&zs, Z_SYNC_FLUSH);
        out.append(chunk, sizeof(chunk) - zs.avail_out);
        if (out.size() > maxInflated) return false;
    } while (zs.avail_out == 0);
    // Z_BUF_ERROR is the drained-at-a-chunk-boundary exit (uWS accepts it
    // too); a complete message must have consumed every input byte.
    if ((err != Z_OK && err != Z_BUF_ERROR) || zs.avail_in != 0) return false;
    payload = std::move(out);
    return true;
}

/// Deflates one whole message for the wire: raw deflate at Z_SYNC_FLUSH
/// with the trailing empty stored block (00 00 FF FF) stripped, per
/// RFC 7692 §7.2.1 - the exact inverse of wsInflateMessage. The stream
/// persists across messages unless the response carried
/// client_no_context_takeover, in which case it resets first. `level`
/// comes from the client options (-1 = zlib default, clamped to -1..9);
/// the window is the negotiated client_max_window_bits cap.
bool wsDeflateMessage(WsClient& client, std::string_view payload, std::string& out) {
    // avail_in is a uInt; absurd payloads fall back to a plain frame.
    if (payload.size() >= (std::size_t{1} << 31)) return false;
    if (!client.deflateReady) {
        int level = client.options.perMessageDeflate.level;
        if (level < -1) level = -1;
        if (level > 9) level = 9;
        if (deflateInit2(&client.deflateStream, level, Z_DEFLATED,
                         -client.pmdClientMaxWindowBits, 8,
                         Z_DEFAULT_STRATEGY) != Z_OK) {
            return false;
        }
        client.deflateReady = true;
    } else if (client.pmdClientNoTakeover) {
        if (deflateReset(&client.deflateStream) != Z_OK) return false;
    }
    z_stream& zs = client.deflateStream;
    // zlib's next_in is a non-const Bytef* for historical C reasons; deflate
    // never writes through it.
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(payload.data()));
    zs.avail_in = static_cast<uInt>(payload.size());
    out.clear();
    char chunk[16384];
    int err = Z_OK;
    do {
        zs.next_out = reinterpret_cast<Bytef*>(chunk);
        zs.avail_out = static_cast<uInt>(sizeof(chunk));
        err = ::deflate(&zs, Z_SYNC_FLUSH);
        if (err != Z_OK) return false;
        out.append(chunk, sizeof(chunk) - zs.avail_out);
    } while (zs.avail_out == 0);
    if (out.size() < 4) return false;
    out.resize(out.size() - 4);  // strip the empty stored block tail
    return true;
}
#endif  // !defined(UWS_NO_ZLIB)

/// Queues one counted outgoing frame (send/ping/pong): the payload size
/// enters the bufferedAmount accounting before the frame bytes queue.
/// With `tryCompress` (data frames only) the payload is deflated first
/// when the extension was negotiated and it clears the option's threshold;
/// any deflate failure falls back to a plain frame, which is always legal.
void queueFrame(const std::shared_ptr<WsClient>& client, std::uint8_t opcode,
                std::string_view payload, bool tryCompress = false) {
    client->pendingPayload += payload.size();
    client->writePayloads.push_back(payload.size());
    std::string wire(payload);
    bool rsv1 = false;
#if !defined(UWS_NO_ZLIB)
    if (tryCompress && client->pmdNegotiated && !payload.empty() &&
        payload.size() >= client->options.perMessageDeflate.threshold) {
        std::string compressed;
        if (wsDeflateMessage(*client, payload, compressed)) {
            wire = std::move(compressed);
            rsv1 = true;
        }
    }
#else
    (void)tryCompress;
#endif
    client->outbox += wsMakeFrame(opcode, wire, rsv1);
    flushWrites(client);
}

/// Queues an outgoing close frame; the socket retires once it is flushed.
void queueClose(const std::shared_ptr<WsClient>& client, double code, const std::string& reason) {
    if (client->closing) return;
    client->closing = true;
    client->closeCode = code;
    client->closeReason = reason;
    std::string payload(2, '\0');
    const int codeInt = static_cast<int>(code);
    payload[0] = static_cast<char>((codeInt >> 8) & 0xFF);
    payload[1] = static_cast<char>(codeInt & 0xFF);
    payload += reason;
    client->outbox += wsMakeFrame(0x8, payload);
    flushWrites(client);
}

// =============================================================================
// Handshake
// =============================================================================
bool wsHeaderLineSafe(const std::string& text) {
    return text.find_first_of("\r\n") == std::string::npos;
}

std::string lowerWsHeaderName(std::string name) {
    for (char& c : name) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return name;
}

/// The option-driven handshake lines (each CRLF-terminated): the `Origin`
/// line, the user `headers` (framing-owned names skipped case-insensitively:
/// host/connection/upgrade and any `sec-websocket-*`, plus `origin` when the
/// origin option also sends one; CR/LF-bearing lines dropped), and the
/// per-message-deflate offer when enabled.
std::string wsHandshakeExtraLines(const std::shared_ptr<WsClient>& client) {
    std::string lines;
    const WebSocketClientOptions& options = client->options;
    if (!options.origin.empty() && wsHeaderLineSafe(options.origin)) {
        lines += "Origin: " + options.origin + "\r\n";
    }
    for (const auto& [name, value] : options.headers) {
        const std::string lower = lowerWsHeaderName(name);
        if (lower.empty() || lower == "host" || lower == "connection" ||
            lower == "upgrade" || lower.rfind("sec-websocket-", 0) == 0 ||
            (!options.origin.empty() && lower == "origin")) {
            continue;
        }
        if (name.find(':') != std::string::npos || !wsHeaderLineSafe(name) ||
            !wsHeaderLineSafe(value)) {
            continue;
        }
        lines += name + ": " + value + "\r\n";
    }
    if (options.hasPerMessageDeflate && options.perMessageDeflate.enabled) {
        lines += "Sec-WebSocket-Extensions: permessage-deflate";
        if (options.perMessageDeflate.clientNoContextTakeover) {
            lines += "; client_no_context_takeover";
        }
        if (options.perMessageDeflate.serverNoContextTakeover) {
            lines += "; server_no_context_takeover";
        }
        lines += "\r\n";
    }
    return lines;
}

void tryFinishHandshake(const std::shared_ptr<WsClient>& client) {
    const std::size_t end = client->buffer.find("\r\n\r\n");
    if (end == std::string::npos) {
        if (client->buffer.size() > 16384) {
            failClient(client, "std/network: WebSocket handshake response too large");
        }
        return;
    }
    const std::string head = client->buffer.substr(0, end);
    client->buffer.erase(0, end + 4);
    if (head.rfind("HTTP/1.1 101", 0) != 0 && head.rfind("HTTP/1.1 101 ", 0) != 0) {
        const std::size_t space = head.find(' ');
        std::string code =
            space == std::string::npos ? std::string() : head.substr(space + 1, 3);
        // "unexpected-response" (statusCode, statusText) fires before the
        // error/close pair failClient emits.
        double statusCode = 0.0;
        std::string statusText;
        if (space != std::string::npos && code.size() == 3) {
            bool numeric = true;
            for (const char digit : code) {
                if (digit < '0' || digit > '9') { numeric = false; break; }
                statusCode = statusCode * 10.0 + static_cast<double>(digit - '0');
            }
            if (!numeric) {
                statusCode = 0.0;
                code.clear();
            }
            if (numeric) {
                const std::size_t textAt = space + 1 + code.size();
                if (textAt < head.size() && head[textAt] == ' ') {
                    const std::size_t eol = head.find("\r\n", textAt);
                    statusText = head.substr(
                        textAt + 1,
                        (eol == std::string::npos ? head.size() : eol) - (textAt + 1));
                }
            }
        }
        client->impl->emitKeyed("unexpected-response", statusCode, statusText);
        failClient(client, "std/network: WebSocket upgrade refused (HTTP " + code + ")");
        return;
    }
    const std::string accept = wsHeaderValue(head, "sec-websocket-accept");
    if (!accept.empty() && accept != wsAcceptToken(client->key)) {
        failClient(client, "std/network: WebSocket handshake accept token mismatch");
        return;
    }
    client->impl->protocol = wsHeaderValue(head, "sec-websocket-protocol");
    client->impl->extensions = wsHeaderValue(head, "sec-websocket-extensions");
    negotiateWsPmd(client);
    stopHandshakeTimer(client);
    client->impl->emitOpen();
}

// =============================================================================
// Frames
// =============================================================================
void handleTextFrame(const std::shared_ptr<WsClient>& client, std::uint8_t opcode,
                     const std::string& payload) {
    // 0x2 = BINARY reaches the Buffer listener slot; everything else is text.
    client->impl->emitMessage(payload, opcode == 0x2u);
}

/// Delivers one complete data message: an RSV1 message is inflated first
/// (compression applies to the whole reassembled message, never per
/// fragment). An inflate failure is a connection failure, like a frame
/// the cap rejects. In UWS_NO_ZLIB builds the payload passes through
/// untouched, matching the mock-era behavior of that configuration.
void deliverMessage(const std::shared_ptr<WsClient>& client, std::uint8_t opcode,
                    std::string message, bool compressed) {
#if !defined(UWS_NO_ZLIB)
    if (compressed) {
        const std::size_t maxInflated = client->options.maxPayload > 0.0
            ? static_cast<std::size_t>(client->options.maxPayload)
            : 16u * 1024u * 1024u;
        if (!wsInflateMessage(*client, message, maxInflated)) {
            failClient(client, "std/network: WebSocket compressed message could not be inflated");
            return;
        }
    }
#else
    (void)compressed;
#endif
    handleTextFrame(client, opcode, message);
}

void handleFrame(const std::shared_ptr<WsClient>& client, bool fin, std::uint8_t opcode,
                 const std::string& payload, bool rsv1) {
    if (opcode == 0x8u) {  // close
        double code = 1005.0;
        std::string reason;
        if (payload.size() >= 2) {
            code = static_cast<double>((static_cast<unsigned char>(payload[0]) << 8) |
                                       static_cast<unsigned char>(payload[1]));
            reason = payload.substr(2);
        }
        queueClose(client, code, reason);
        return;
    }
    if (opcode == 0x9u) {  // ping: notify first, then the automatic pong
        client->impl->emitPing(payload, false);
        client->outbox += wsMakeFrame(0xAu, payload);
        flushWrites(client);
        return;
    }
    if (opcode == 0xAu) {  // pong: notify only (no automatic behavior)
        client->impl->emitPong(payload, false);
        return;
    }
    if (opcode == 0x0u) {        // continuation
        if (client->fragmentOpcode == 0) return;
        client->fragment += payload;
        if (fin) {
            std::string message = std::move(client->fragment);
            const std::uint8_t first = client->fragmentOpcode;
            const bool compressed = client->fragmentCompressed;
            client->fragment.clear();
            client->fragmentOpcode = 0;
            client->fragmentCompressed = false;
            deliverMessage(client, first, std::move(message), compressed);
        }
        return;
    }
    if (!fin) {
        client->fragmentOpcode = opcode;
        client->fragment = payload;
        // RSV1 rides on the first fragment only (RFC 7692); continuations
        // carry no flag of their own.
        client->fragmentCompressed = rsv1;
        return;
    }
    deliverMessage(client, opcode, payload, rsv1);
}

void parseFrames(const std::shared_ptr<WsClient>& client) {
    while (!client->finished) {
        const std::string& buffer = client->buffer;
        if (buffer.size() < 2) return;
        const std::uint8_t first = static_cast<std::uint8_t>(buffer[0]);
        const std::uint8_t second = static_cast<std::uint8_t>(buffer[1]);
        const bool fin = (first & 0x80u) != 0;
        const bool rsv1 = (first & 0x40u) != 0;
        const std::uint8_t opcode = first & 0x0Fu;
        const bool masked = (second & 0x80u) != 0;
        std::uint64_t length = second & 0x7Fu;
        std::size_t offset = 2;
        if (length == 126u) {
            if (buffer.size() < 4) return;
            length = (static_cast<std::uint64_t>(static_cast<std::uint8_t>(buffer[2])) << 8) |
                     static_cast<std::uint8_t>(buffer[3]);
            offset = 4;
        } else if (length == 127u) {
            if (buffer.size() < 10) return;
            length = 0;
            for (int i = 0; i < 8; ++i) {
                length = (length << 8) | static_cast<std::uint8_t>(buffer[2 + i]);
            }
            offset = 10;
        }
        std::uint8_t mask[4] = {0, 0, 0, 0};
        if (masked) {
            if (buffer.size() < offset + 4) return;
            std::memcpy(mask, buffer.data() + offset, 4);
            offset += 4;
        }
        const std::uint64_t maxPayload = client->options.maxPayload > 0.0
            ? static_cast<std::uint64_t>(client->options.maxPayload)
            : 16u * 1024u * 1024u;
        if (length > maxPayload) {
            failClient(client, "std/network: WebSocket frame too large");
            return;
        }
        if (buffer.size() < offset + length) return;
        std::string payload = buffer.substr(offset, static_cast<std::size_t>(length));
        client->buffer.erase(0, offset + static_cast<std::size_t>(length));
        if (masked) {
            for (std::size_t i = 0; i < payload.size(); ++i) {
                payload[i] = static_cast<char>(static_cast<std::uint8_t>(payload[i]) ^ mask[i & 3]);
            }
        }
        handleFrame(client, fin, opcode, payload, rsv1);
    }
}

// =============================================================================
// libuv callbacks
// =============================================================================
void onAlloc(uv_handle_t*, std::size_t suggested, uv_buf_t* buf) {
    const std::size_t size = suggested == 0 ? 65536 : suggested;
    buf->base = new char[size];
    buf->len = size;
}

void onRead(uv_stream_t* stream, ssize_t nread, const uv_buf_t* buf) {
    const std::shared_ptr<WsClient> client = clientOf(reinterpret_cast<uv_handle_t*>(stream));
    if (client != nullptr && nread > 0) {
        client->buffer.append(buf->base, static_cast<std::size_t>(nread));
    }
    if (buf->base != nullptr) delete[] buf->base;
    if (client == nullptr || client->finished || nread == 0) return;
    if (nread < 0) {
        if (nread == UV_EOF) {
            closeClient(client, 1006.0, "");
        } else {
            failClient(client, "std/network: WebSocket connection error");
        }
        return;
    }
    if (!client->impl->opened) {
        tryFinishHandshake(client);
        if (!client->impl->opened || client->finished) return;
    }
    parseFrames(client);
}

void onConnected(uv_connect_t* req, int status) {
    const std::shared_ptr<WsClient> client = clientOf(reinterpret_cast<uv_handle_t*>(req->handle));
    if (client == nullptr || client->finished) return;
    if (status < 0) {
        failClient(client, "std/network: could not connect to " + client->host);
        return;
    }
    client->outbox += "GET " + client->target + " HTTP/1.1\r\nHost: " + client->host + ":" +
                      std::to_string(client->port) +
                      "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " +
                      client->key + "\r\nSec-WebSocket-Version: 13\r\n";
    if (!client->protocolsHeader.empty()) {
        client->outbox += "Sec-WebSocket-Protocol: " + client->protocolsHeader + "\r\n";
    }
    client->outbox += wsHandshakeExtraLines(client);
    client->outbox += "\r\n";
    flushWrites(client);
    uv_read_start(req->handle, onAlloc, onRead);
}

void onResolved(uv_getaddrinfo_t* req, int status, struct addrinfo* res) {
    std::unique_ptr<std::shared_ptr<WsClient>> holder(
        static_cast<std::shared_ptr<WsClient>*>(req->data));
    const std::shared_ptr<WsClient> client = *holder;
    if (client->finished) {
        if (res != nullptr) uv_freeaddrinfo(res);
        return;
    }
    if (status != 0 || res == nullptr) {
        if (res != nullptr) uv_freeaddrinfo(res);
        failClient(client, "std/network: DNS lookup failed for " + client->host);
        return;
    }
    const int rc = uv_tcp_connect(&client->connect, &client->tcp, res->ai_addr, onConnected);
    uv_freeaddrinfo(res);
    if (rc != 0) {
        failClient(client, "std/network: could not start the connection");
    }
}

// =============================================================================
// wss:// - ride the shared TLS pump (one engine: TlsSocket / OpenSSL)
// =============================================================================
// Same WS handshake/framing state machine as ws://, over the TlsSocket that
// connectTls creates (SNI = host, peer verification on, embedded Mozilla CA
// or $SSL_CERT_FILE). The HTTP upgrade request is written when secureConnect
// fires; every decrypted data chunk goes through the SAME
// tryFinishHandshake/parseFrames pair the plain pump uses; the socket's
// close_notify/EOF ends the connection exactly like UV_EOF on TCP.
// =============================================================================
void beginTlsWsClient(const std::shared_ptr<WsClient>& client) {
    network::tls::TlsOptions opts;
    opts.host = client->host;
    opts.port = static_cast<double>(client->port);
    try {
        auto socket = std::make_shared<network::tls::TlsSocket>(network::tls::connectTls(opts));
        client->tls = socket;
        // Strong captures keep the client (and its promise machinery) alive
        // until the connection settles; client <-> socket <-> slot cycle is
        // broken by finishClient(), which resets client->tls.
        socket->on("secureConnect", [client]() {
            if (client->finished) return;
            auto* sock = static_cast<network::tls::TlsSocket*>(client->tls.get());
            if (sock == nullptr) return;
            std::string request = "GET " + client->target + " HTTP/1.1\r\nHost: " + client->host +
                                  ":" + std::to_string(client->port) +
                                  "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " +
                                  client->key + "\r\nSec-WebSocket-Version: 13\r\n";
            if (!client->protocolsHeader.empty()) {
                request += "Sec-WebSocket-Protocol: " + client->protocolsHeader + "\r\n";
            }
            request += wsHandshakeExtraLines(client);
            request += "\r\n";
            sock->write(request);
        });
        socket->on("data", [client](const std::string& chunk) {
            if (client->finished) return;
            client->buffer.append(chunk);
            if (!client->impl->opened) {
                tryFinishHandshake(client);
                if (!client->impl->opened || client->finished) return;
            }
            parseFrames(client);
        });
        socket->on("end", [client]() {
            if (client->finished) return;
            closeClient(client, 1006.0, "");
        });
        socket->on("error", [client](const Thrown& err) {
            if (client->finished) return;
            failClient(client, err.toString());
        });
    } catch (const Thrown& err) {
        failClient(client, err.toString());
    }
}

}  // namespace

std::string parseWsUrl(const std::string& url, std::string& host, int& port, std::string& target,
                       bool& isTls) {
    isTls = false;
    const bool isWss = url.rfind("wss://", 0) == 0;
    if (!isWss && url.rfind("ws://", 0) != 0) {
        return "std/network: WebSocket needs a ws:// or wss:// URL, got: " + url;
    }
    const std::string prefix = isWss ? "wss://" : "ws://";
    if (isWss) isTls = true;
    const std::string rest = url.substr(prefix.size());
    const std::size_t slash = rest.find('/');
    const std::string authority = slash == std::string::npos ? rest : rest.substr(0, slash);
    if (slash != std::string::npos) {
        target = rest.substr(slash);
    }
    const std::size_t colon = authority.rfind(':');
    if (colon == std::string::npos) {
        host = authority;
        if (isTls) port = 443;
    } else {
        host = authority.substr(0, colon);
        const std::string error = parsePortText(authority.substr(colon + 1), port);
        if (!error.empty()) {
            return "std/network: " + error + " in URL: " + url;
        }
    }
    if (host.empty()) {
        return "std/network: missing host in URL: " + url;
    }
    return {};
}

void wsClientStart(const std::shared_ptr<WsImpl>& impl, const std::string& host, int port,
                   const std::string& target, bool isTls) {
    auto client = std::make_shared<WsClient>();
    client->impl = impl;
    // The constructor already stored url/protocolsHeader/readyState=0 on the
    // impl; the transport takes its own copy of the protocol offer.
    client->protocolsHeader = impl->protocolsHeader;
    client->options = impl->clientOptions;
    client->host = host;
    client->port = port;
    client->target = target;
    std::uint8_t keyBytes[16];
    randomBytes(keyBytes, sizeof(keyBytes));
    client->key = base64Encode(keyBytes, sizeof(keyBytes));
    impl->client = client;
    retainNetwork();
    if (isTls) {
        startHandshakeTimer(client);
        beginTlsWsClient(client);
        return;
    }
    uv_loop_t* loop = static_cast<uv_loop_t*>(loopHandle());
    if (loop == nullptr) {
        failClient(client, "std/network: could not create the libuv loop");
        return;
    }
    startHandshakeTimer(client);
    uv_tcp_init(loop, &client->tcp);
    attachClient(reinterpret_cast<uv_handle_t*>(&client->tcp), client);
    client->tcpReady = true;
    struct sockaddr_in addr{};
    if (uv_ip4_addr(host.c_str(), port, &addr) == 0) {
        const int rc = uv_tcp_connect(&client->connect, &client->tcp,
                                      reinterpret_cast<const struct sockaddr*>(&addr), onConnected);
        if (rc != 0) failClient(client, "std/network: could not start the connection");
        return;
    }
    struct addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    client->dns.data = new std::shared_ptr<WsClient>(client);
    const std::string portText = std::to_string(port);
    const int rc =
        uv_getaddrinfo(loop, &client->dns, onResolved, host.c_str(), portText.c_str(), &hints);
    if (rc != 0) {
        delete static_cast<std::shared_ptr<WsClient>*>(client->dns.data);
        client->dns.data = nullptr;
        failClient(client, "std/network: DNS lookup could not start");
    }
}

void wsClientSend(const std::shared_ptr<WsImpl>& impl, const std::string& data) {
    if (impl == nullptr || impl->client == nullptr || impl->client->finished) return;
    queueFrame(impl->client, 0x1u, data, true);
}

void wsClientSendBinary(const std::shared_ptr<WsImpl>& impl, std::string_view data) {
    if (impl == nullptr || impl->client == nullptr || impl->client->finished) return;
    queueFrame(impl->client, 0x2u, data, true);
}

void wsClientPing(const std::shared_ptr<WsImpl>& impl, std::string_view data) {
    if (impl == nullptr || impl->client == nullptr || impl->client->finished) return;
    queueFrame(impl->client, 0x9u, data);
}

void wsClientPong(const std::shared_ptr<WsImpl>& impl, std::string_view data) {
    if (impl == nullptr || impl->client == nullptr || impl->client->finished) return;
    queueFrame(impl->client, 0xAu, data);
}

void wsClientClose(const std::shared_ptr<WsImpl>& impl, double code, const std::string& reason) {
    if (impl == nullptr || impl->client == nullptr || impl->client->finished) return;
    impl->readyState = 2;
    if (!impl->opened) {
        // Still CONNECTING: abort the transport without a close frame; the
        // close event reports the abnormal 1006.
        finishClient(impl->client);
        impl->emitClose(1006.0, "");
        return;
    }
    queueClose(impl->client, code, reason);
}

void wsClientTerminate(const std::shared_ptr<WsImpl>& impl) {
    if (impl == nullptr || impl->client == nullptr || impl->client->finished) return;
    finishClient(impl->client);
    impl->emitClose(1006.0, "");
}

std::size_t wsClientBufferedAmount(const std::shared_ptr<WsImpl>& impl) {
    if (impl == nullptr || impl->client == nullptr) return 0;
    return impl->client->pendingPayload;
}

}  // namespace cp3::runtime::network::detail
