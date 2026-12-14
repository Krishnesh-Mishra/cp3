// =============================================================================
// src/std/network/runtime_fetch_io.cpp - `std/network` fetch transport.
//
// OWNERSHIP: the std/network family (src/std/network/**). Same selection rule as
// runtime.cpp (the std/network native package row, D68): compiled + linked only
// for a program that imports "std/network".
//
// The libuv side of the HTTP client: the shared_ptr holder behind
// `handle->data`, the connect / DNS / timeout / write callbacks and `beginFetch`
// (tcp + optional timeout + IPv4/DNS connect for http://, or the shared OpenSSL
// pump in ./cp3/std/network/tls.hpp for https://). Requests go out through a
// small sequential write queue (the one-shot head+body, or the head followed
// by framed streaming-upload chunks). An abort listener is registered on the
// init's signal per hop: firing it fails the op (pre-head failures reject the
// fetch promise; post-head failures error the body state). The URL parsing,
// request head, redirect/decompression logic and response readers live in
// runtime_fetch.cpp; both files share FetchOp through runtime_fetch.hpp.
// =============================================================================
#include "cp3/std/network.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include <uv.h>

#include "runtime_fetch.hpp"
#include "runtime_loop.hpp"
#include "cp3/std/network/tls.hpp"

namespace cp3::runtime::network::detail {
namespace {

void attachOp(uv_handle_t* handle, const std::shared_ptr<FetchOp>& op) {
    handle->data = new std::shared_ptr<FetchOp>(op);
}

std::shared_ptr<FetchOp> opOf(const uv_handle_t* handle) {
    auto* holder = static_cast<std::shared_ptr<FetchOp>*>(handle->data);
    return holder == nullptr ? nullptr : *holder;
}

// Detaches the op holder from a handle (deleting it now; every caller
// holds its own shared_ptr<FetchOp> reference across the call, so freeing
// the holder cannot free the op underfoot).
void detachOp(uv_handle_t* handle) {
    auto* holder = static_cast<std::shared_ptr<FetchOp>*>(handle->data);
    handle->data = nullptr;
    delete holder;
}

void closeConnHandle(const std::shared_ptr<FetchConn>& conn) {
    if (conn == nullptr || !conn->tcpReady) return;
    if (uv_is_closing(reinterpret_cast<uv_handle_t*>(&conn->tcp))) return;
    // Only detached connections reach here. Keep the embedded handle alive
    // through the close callback, even when the request immediately retries.
    auto* handle = reinterpret_cast<uv_handle_t*>(&conn->tcp);
    handle->data = new std::shared_ptr<FetchConn>(conn);
    uv_close(handle, [](uv_handle_t* closing) {
        delete static_cast<std::shared_ptr<FetchConn>*>(closing->data);
    });
}

// libuv loops are thread-local. Never lend a socket to another worker.
constexpr std::size_t kMaxIdlePerOrigin = 64;
constexpr std::size_t kMaxIdleTotal = 128;
struct IdlePool {
    std::unordered_map<std::string, std::vector<std::shared_ptr<FetchConn>>> origins;
    std::size_t count = 0;
    ~IdlePool() {
        for (auto& [key, entries] : origins)
            for (auto& conn : entries) closeConnHandle(conn);
    }
};

IdlePool& idlePool() {
    static thread_local IdlePool pool;
    return pool;
}

std::shared_ptr<FetchConn> acquireConn(const std::string& originKey) {
    auto& pool = idlePool().origins;
    auto it = pool.find(originKey);
    if (it == pool.end() || it->second.empty()) return nullptr;
    std::shared_ptr<FetchConn> conn = it->second.back();
    it->second.pop_back();
    --idlePool().count;
    if (it->second.empty()) pool.erase(it);
    return conn;
}

std::shared_ptr<FetchOp> makeOp(const UrlParts& url, const FetchInit& init,
                                const std::shared_ptr<FetchChain>& chain,
                                const std::string& requestUrl) {
    auto op = std::make_shared<FetchOp>();
    op->url = url;
    op->init = init;
    op->authority.reserve(url.host.size() + 6);
    op->authority = url.host;
    op->authority.push_back(':');
    op->authority.append(std::to_string(url.port));
    op->requestUrl = requestUrl;
    op->chain = chain;
    op->bodyState = std::make_shared<FetchBodyState>();
    // Pooling exclusions decided once, at op creation: streaming uploads
    // consume their source as they go (a stale-connection retry could
    // not resend), and a user-supplied `Connection: close` asks for a
    // one-shot connection.
    op->dontPool = init.bodyKind == FetchInit::BodyKind::Stream;
    if (init.headers) {
        init.headers->forEach([&op](const std::string& value,
                                     const std::string& name) {
            if (equalsIgnoreCase(name, "connection") &&
                containsLower(value, "close")) {
                op->dontPool = true;
            }
        });
    }
    op->streamUpload = init.bodyKind == FetchInit::BodyKind::Stream;
    // Body-stream cancel aborts the transfer: fail the op (the body state
    // errors through the usual post-head path).
    op->bodyState->cancelTransport = [weak = std::weak_ptr<FetchOp>(op)]() {
        if (auto locked = weak.lock()) {
            failOp(locked, "AbortError: aborted");
        }
    };
    return op;
}

/// Registers the abort listener and checks the pre-aborted case. False = the
/// op already failed (caller returns it without starting the network).
bool prepareOp(const std::shared_ptr<FetchOp>& op) {
    retainNetwork();
    const AbortSignal signal = op->init.signal;
    if (signal.aborted()) {
        failOp(op, abortMessage(signal));
        return false;
    }
    signal.addEventListener(
        "abort",
        [weak = std::weak_ptr<FetchOp>(op),
         implWeak = std::weak_ptr<AbortSignal::Impl>(signal.impl_)]() {
            auto locked = weak.lock();
            if (!locked) return;
            std::string message = "AbortError: aborted";
            if (auto impl = implWeak.lock()) {
                if (!impl->reason.empty()) message = "AbortError: " + impl->reason;
            }
            failOp(locked, message);
        });
    return true;
}

// =============================================================================
// Outgoing write queue
// =============================================================================
struct WriteRequest {
    uv_write_t req{};
    std::string data;  // owned: request head, or accumulated upload bytes
    // A one-shot body rides as bufs[1]: a view into op->init.body /
    // op->init.blobBody, kept alive (and unmutated) by the shared_ptr below
    // until onWriteDone deletes this request -- no head+body copy/alloc.
    uv_buf_t bufs[2]{};
    unsigned int nbufs = 1;
    std::shared_ptr<FetchOp> op;
    std::shared_ptr<FetchConn> conn;
};

void flushWrites(const std::shared_ptr<FetchOp>& op, std::string_view bodyView);

void onWriteDone(uv_write_t* req, int status) {
    auto* write = reinterpret_cast<WriteRequest*>(req);
    const std::shared_ptr<FetchOp> op = std::move(write->op);
    const bool current = write->conn == op->conn;
    delete write;
    if (!current) return;
    op->writeActive = false;
    if (op->done) return;
    if (status < 0) {
        if (retryStaleConn(op)) return;
        failOp(op, "std/network: could not send the request");
        return;
    }
    flushWrites(op, std::string_view{});
}

void flushWrites(const std::shared_ptr<FetchOp>& op, std::string_view bodyView) {
    if (op->done || op->writeActive || op->outbox.empty()) {
        // A body view that cannot start now (write in flight) falls back to
        // an owned append behind the queued head, so the later flush still
        // sends head+body in order. Unreachable on the normal path, where
        // sendRequest runs before any write is active.
        if (!op->done && !bodyView.empty()) {
            op->outbox.append(bodyView.data(), bodyView.size());
        }
        return;
    }
    if (op->tls) {
        // bodyView is always empty here: sendRequest appends the body to
        // the outbox for the TLS sink, whose write() copies into its queue.
        auto* sock = static_cast<tls::TlsSocket*>(op->tls.get());
        if (sock != nullptr) {
            // write() takes a const& (the old std::move moved nothing), so
            // erase the sent prefix explicitly; the previous code left the
            // whole outbox queued and re-sent it with the next chunk.
            // Erasing only the sent prefix also preserves any chunk a
            // reentrant callback appended during write().
            const std::size_t sent = op->outbox.size();
            if (sock->write(op->outbox)) op->outbox.erase(0, sent);
        } else {
            op->outbox.clear();
        }
        return;
    }
    if (!op->conn || !op->conn->tcpReady) {  // queued before the handle exists (TLS-less path)
        if (!bodyView.empty()) op->outbox.append(bodyView.data(), bodyView.size());
        return;
    }
    auto* write = new WriteRequest;
    write->op = op;
    write->conn = op->conn;
    write->data = std::move(op->outbox);
    op->outbox.clear();
    op->writeActive = true;
    write->bufs[0] = uv_buf_init(write->data.data(), static_cast<unsigned int>(write->data.size()));
    write->nbufs = 1;
    if (!bodyView.empty()) {
        // libuv never writes into write buffers; the non-const char* is
        // uv_buf_init's signature. The view stays valid until onWriteDone:
        // this request holds the op (and its init) alive.
        write->bufs[1] = uv_buf_init(const_cast<char*>(bodyView.data()),
                                     static_cast<unsigned int>(bodyView.size()));
        write->nbufs = 2;
    }
    if (uv_write(&write->req, reinterpret_cast<uv_stream_t*>(&op->conn->tcp), write->bufs,
                 write->nbufs, onWriteDone) != 0) {
        delete write;
        op->writeActive = false;
        failOp(op, "std/network: could not send the request");
    }
}

/// Writes the request head (plus the one-shot body unless streaming), then
/// attaches the streaming upload source when there is one.
void sendRequest(const std::shared_ptr<FetchOp>& op) {
    const bool hasBody = !op->streamUpload && op->init.hasBody;
    // One-shot body viewed in place (selection must match buildRequest):
    // Blob bytes live in the shared blobBody, string/Buffer bytes in
    // init.body. The plain path sends it as a second uv_buf with no copy;
    // the TLS sink takes one string, so there it is appended once.
    const std::string& bodyBytes =
        (op->init.bodyKind == FetchInit::BodyKind::BlobBody && op->init.blobBody)
            ? op->init.blobBody->rawBytes()
            : op->init.body;
    // The outbox is empty on every reachable call (connect/secureConnect
    // fire once, before any upload chunk can be queued), so move-assign the
    // built head instead of appending a copy of it; the append branch keeps
    // the old semantics if that invariant is ever broken.
    std::string head = buildRequest(*op);
    if (op->outbox.empty()) {
        op->outbox = std::move(head);
    } else {
        op->outbox.append(head);
    }
    if (op->tls) {
        if (hasBody) op->outbox.append(bodyBytes);
        flushWrites(op, std::string_view{});
    } else {
        flushWrites(op, hasBody ? std::string_view(bodyBytes) : std::string_view{});
    }
    if (op->streamUpload) attachUploadStream(op);
}

// =============================================================================
// libuv callbacks
// =============================================================================
void onAlloc(uv_handle_t* handle, std::size_t suggested, uv_buf_t* buf) {
    const std::size_t size = suggested == 0 ? 65536 : suggested;
    // Lend the op's reusable buffer when one is free (the normal case: libuv
    // has at most one alloc outstanding per stream and onRead un-lends it
    // before returning). The fallback allocation covers any unexpected
    // concurrent loan and is freed by onRead exactly as before.
    const std::shared_ptr<FetchOp> op = opOf(handle);
    if (op != nullptr && op->conn && !op->conn->readBufLoaned) {
        if (op->conn->readBufCap < size) {
            op->conn->readBuf.reset(new char[size]);
            op->conn->readBufCap = size;
        }
        op->conn->readBufLoaned = true;
        buf->base = op->conn->readBuf.get();
        buf->len = static_cast<unsigned int>(op->conn->readBufCap);
        return;
    }
    buf->base = new char[size];
    buf->len = static_cast<unsigned int>(size);
}

void onRead(uv_stream_t* stream, ssize_t nread, const uv_buf_t* buf) {
    const std::shared_ptr<FetchOp> op = opOf(reinterpret_cast<uv_handle_t*>(stream));
    if (op != nullptr && nread > 0) {
        op->raw.append(buf->base, static_cast<std::size_t>(nread));
    }
    if (op != nullptr && op->conn && op->conn->readBuf != nullptr &&
        buf->base == op->conn->readBuf.get()) {
        op->conn->readBufLoaned = false;  // our reusable buffer: keep it for the next read
    } else if (buf->base != nullptr) {
        delete[] buf->base;
    }
    if (op == nullptr || op->done || nread == 0) return;
    if (nread < 0) {
        if (nread == UV_EOF) {
            finishOnEof(op);
        } else if (!retryStaleConn(op)) {
            failOp(op, "std/network: connection error while reading the response");
        }
        return;
    }
    consume(op);
}

void onTimeout(uv_timer_t* timer) {
    const std::shared_ptr<FetchOp> op = opOf(reinterpret_cast<uv_handle_t*>(timer));
    if (op != nullptr) {
        failOp(op, "std/network: request timed out after " +
                       std::to_string(static_cast<long long>(op->init.timeoutMs)) + " ms");
    }
}

void onConnected(uv_connect_t* req, int status);
void onResolved(uv_getaddrinfo_t* req, int status, struct addrinfo* res);

int connectTo(const std::shared_ptr<FetchOp>& op, const struct sockaddr* addr) {
    // Remember the peer address so a stale pooled connection can be
    // retried on a fresh socket without re-resolving.
    const std::size_t len = addr->sa_family == AF_INET
                                ? sizeof(struct sockaddr_in)
                                : sizeof(struct sockaddr_in6);
    std::memcpy(&op->peerAddr, addr, len);
    op->peerAddrLen = static_cast<socklen_t>(len);
    op->hasPeerAddr = true;
    if (op->conn) {
        std::memcpy(&op->conn->peerAddr, addr, len);
        op->conn->peerAddrLen = static_cast<socklen_t>(len);
        op->conn->hasPeerAddr = true;
    }
    return uv_tcp_connect(&op->connect, &op->conn->tcp, addr, onConnected);
}

void onConnected(uv_connect_t* req, int status) {
    const std::shared_ptr<FetchOp> op = opOf(reinterpret_cast<uv_handle_t*>(req->handle));
    if (op == nullptr || op->done) return;
    if (status < 0) {
        failOp(op, "std/network: could not connect to " + op->authority);
        return;
    }
    uv_read_start(req->handle, onAlloc, onRead);
    sendRequest(op);
}

void onResolved(uv_getaddrinfo_t* req, int status, struct addrinfo* res) {
    std::unique_ptr<std::shared_ptr<FetchOp>> holder(
        static_cast<std::shared_ptr<FetchOp>*>(req->data));
    const std::shared_ptr<FetchOp> op = *holder;
    op->dnsPending = false;
    if (op->done) {
        if (res != nullptr) uv_freeaddrinfo(res);
        return;
    }
    if (status != 0 || res == nullptr) {
        if (res != nullptr) uv_freeaddrinfo(res);
        failOp(op, "std/network: DNS lookup failed for " + op->url.host);
        return;
    }
    const int rc = connectTo(op, res->ai_addr);
    uv_freeaddrinfo(res);
    if (rc != 0) {
        failOp(op, "std/network: could not start the connection");
    }
}

void startTimer(const std::shared_ptr<FetchOp>& op, uv_loop_t* loop) {
    if (op->init.timeoutMs <= 0) return;
    uv_timer_init(loop, &op->timeout);
    attachOp(reinterpret_cast<uv_handle_t*>(&op->timeout), op);
    op->timerReady = true;
    uv_timer_start(&op->timeout, onTimeout,
                   static_cast<std::uint64_t>(op->init.timeoutMs), 0);
}

}  // namespace

void releaseConnToPool(const std::string& originKey,
                       const std::shared_ptr<FetchConn>& conn) {
    // Detach the settled op (the caller holds its own reference across
    // releaseOp, so freeing the holder cannot free the op underfoot) and
    // stop watching the socket while it idles in the pool.
    detachOp(reinterpret_cast<uv_handle_t*>(&conn->tcp));
    uv_read_stop(reinterpret_cast<uv_stream_t*>(&conn->tcp));
    bool pooled = false;
    auto& pool = idlePool();
    if (pool.count < kMaxIdleTotal) {
        auto& vec = pool.origins[originKey];
        if (vec.size() < kMaxIdlePerOrigin) {
            vec.push_back(conn);
            ++pool.count;
            pooled = true;
        }
    }
    if (!pooled) closeConnHandle(conn);
}

bool retryStaleConn(const std::shared_ptr<FetchOp>& op) {
    if (!op->reusedConn || op->retriedFresh || !op->conn || op->done) {
        return false;
    }
    if (op->phase != ResponsePhase::Head || op->headHandled) return false;
    // New bytes arriving means the peer is alive and speaking HTTP to us;
    // only a peer that closed the idle connection hits this path.
    if (!op->raw.empty()) return false;
    const std::string& method = op->init.method;
    if (!method.empty() && !equalsIgnoreCase(method, "GET") &&
        !equalsIgnoreCase(method, "HEAD")) {
        return false;  // only idempotent requests may be resent
    }
    if (!op->hasPeerAddr) return false;
    uv_loop_t* loop = static_cast<uv_loop_t*>(loopHandle());
    if (loop == nullptr) return false;
    op->retriedFresh = true;
    op->writeActive = false;
    op->reusedConn = false;
    detachOp(reinterpret_cast<uv_handle_t*>(&op->conn->tcp));
    closeConnHandle(op->conn);
    op->conn = std::make_shared<FetchConn>();
    uv_tcp_init(loop, &op->conn->tcp);
    attachOp(reinterpret_cast<uv_handle_t*>(&op->conn->tcp), op);
    op->conn->tcpReady = true;
    const int rc = uv_tcp_connect(
        &op->connect, &op->conn->tcp,
        reinterpret_cast<const struct sockaddr*>(&op->peerAddr), onConnected);
    return rc == 0;
}

std::shared_ptr<FetchOp> beginTlsFetch(const UrlParts& url, const FetchInit& init,
                                       const std::shared_ptr<FetchChain>& chain,
                                       const std::string& requestUrl) {
    auto op = makeOp(url, init, chain, requestUrl);
    if (!prepareOp(op)) return op;
    uv_loop_t* loop = static_cast<uv_loop_t*>(loopHandle());
    if (loop == nullptr) {
        failOp(op, "std/network: could not create the libuv loop");
        return op;
    }
    startTimer(op, loop);
    tls::TlsOptions opts;
    opts.host = url.host;
    opts.port = static_cast<double>(url.port);
    if (init.timeoutMs > 0) {
        opts.handshakeTimeoutMs = static_cast<double>(init.timeoutMs);
    }
    // Per-request TLS options.
    opts.rejectUnauthorized = init.tls.rejectUnauthorized;
    if (!init.tls.servername.empty()) opts.servername = init.tls.servername;
    if (!init.tls.ca.empty()) opts.ca = init.tls.ca;
    if (!init.tls.rejectUnauthorized) opts.checkServerIdentity = false;
    try {
        auto socket = std::make_shared<tls::TlsSocket>(tls::connectTls(opts));
        op->tls = socket;
        // Strong captures: the libuv loop owns the socket's handles, but only
        // the slot lambdas keep the FetchOp (and its promise) alive until the
        // op settles. The cycle op -> socket -> slot -> op is broken by
        // releaseOp(), which resets op->tls on settle.
        socket->on("secureConnect", [op]() {
            if (op->done) return;
            sendRequest(op);
        });
        socket->on("data", [op](const std::string& chunk) {
            if (op->done) return;
            op->raw.append(chunk);
            consume(op);
        });
        socket->on("end", [op]() {
            finishOnEof(op);
        });
        socket->on("error", [op](const Thrown& err) {
            failOp(op, err.toString());
        });
        return op;
    } catch (const Thrown& err) {
        failOp(op, err.toString());
        return op;
    }
}

// =============================================================================
// Entry point
// =============================================================================
std::shared_ptr<FetchOp> beginFetch(const UrlParts& url, const FetchInit& init,
                                     const std::shared_ptr<FetchChain>& chain,
                                     const std::string& requestUrl) {
    if (url.isTls) return beginTlsFetch(url, init, chain, requestUrl);
    auto op = makeOp(url, init, chain, requestUrl);
    if (!prepareOp(op)) return op;
    uv_loop_t* loop = static_cast<uv_loop_t*>(loopHandle());
    if (loop == nullptr) {
        failOp(op, "std/network: could not create the libuv loop");
        return op;
    }
    // Reuse an idle pooled connection for this origin when one is
    // available: skip DNS/connect and go straight to read + send. The
    // peer address rides along so a stale connection (closed by the
    // peer while idle) can be retried fresh (retryStaleConn).
    const auto& method = op->init.method;
    const bool reusable = !op->dontPool && (method.empty() ||
        equalsIgnoreCase(method, "GET") || equalsIgnoreCase(method, "HEAD"));
    if (auto pooled = reusable ? acquireConn(op->authority) : nullptr) {
        op->conn = pooled;
        op->reusedConn = true;
        attachOp(reinterpret_cast<uv_handle_t*>(&op->conn->tcp), op);
        op->peerAddr = pooled->peerAddr;
        op->peerAddrLen = pooled->peerAddrLen;
        op->hasPeerAddr = pooled->hasPeerAddr;
        startTimer(op, loop);
        uv_read_start(reinterpret_cast<uv_stream_t*>(&op->conn->tcp), onAlloc, onRead);
        sendRequest(op);
        return op;
    }
    op->conn = std::make_shared<FetchConn>();
    uv_tcp_init(loop, &op->conn->tcp);
    attachOp(reinterpret_cast<uv_handle_t*>(&op->conn->tcp), op);
    op->conn->tcpReady = true;
    startTimer(op, loop);
    struct sockaddr_in addr{};
    if (uv_ip4_addr(url.host.c_str(), url.port, &addr) == 0) {
        const int rc = connectTo(op, reinterpret_cast<const struct sockaddr*>(&addr));
        if (rc != 0) failOp(op, "std/network: could not start the connection");
        return op;
    }
    struct addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    op->dns.data = new std::shared_ptr<FetchOp>(op);
    op->dnsPending = true;
    const std::string port = std::to_string(url.port);
    const int rc =
        uv_getaddrinfo(loop, &op->dns, onResolved, url.host.c_str(), port.c_str(), &hints);
    if (rc != 0) {
        delete static_cast<std::shared_ptr<FetchOp>*>(op->dns.data);
        op->dns.data = nullptr;
        op->dnsPending = false;
        failOp(op, "std/network: DNS lookup could not start");
    }
    return op;
}

// =============================================================================
// Streaming upload (chunked request body)
// =============================================================================
void queueUpload(const std::shared_ptr<FetchOp>& op, std::string bytes) {
    if (op->done) return;
    op->outbox += std::move(bytes);
    flushWrites(op, std::string_view{});
}

void attachUploadStream(const std::shared_ptr<FetchOp>& op) {
    if (op->streamAttached || !op->init.streamAttach) return;
    op->streamAttached = true;
    auto attach = op->init.streamAttach;
    attach(
        [op](const std::string& chunk) {
            if (op->done || op->streamEnded) return;
            char hex[24];
            const int hexLen = std::snprintf(hex, sizeof(hex), "%zx", chunk.size());
            // Frame straight into the outbox. The previous temporary
            // (std::string(hex) + "\r\n" + chunk + "\r\n") allocated and
            // copied the chunk once, then queueUpload copied it again.
            op->outbox.append(hex, hexLen > 0 ? static_cast<std::size_t>(hexLen) : 0);
            op->outbox.append("\r\n");
            op->outbox.append(chunk);
            op->outbox.append("\r\n");
            flushWrites(op, std::string_view{});
        },
        [op]() {
            if (op->done || op->streamEnded) return;
            op->streamEnded = true;
            queueUpload(op, "0\r\n\r\n");
        },
        [op](const std::string& message) {
            failOp(op, "std/network: streaming request body error: " + message);
        });
}

}  // namespace cp3::runtime::network::detail
