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
#include <memory>
#include <string>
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
    std::string data;
    std::shared_ptr<FetchOp> op;
};

void flushWrites(const std::shared_ptr<FetchOp>& op);

void onWriteDone(uv_write_t* req, int status) {
    auto* write = reinterpret_cast<WriteRequest*>(req);
    const std::shared_ptr<FetchOp> op = std::move(write->op);
    delete write;
    op->writeActive = false;
    if (op->done) return;
    if (status < 0) {
        failOp(op, "std/network: could not send the request");
        return;
    }
    flushWrites(op);
}

void flushWrites(const std::shared_ptr<FetchOp>& op) {
    if (op->done || op->writeActive || op->outbox.empty()) return;
    if (op->tls) {
        auto* sock = static_cast<tls::TlsSocket*>(op->tls.get());
        if (sock != nullptr) sock->write(std::move(op->outbox));
        else op->outbox.clear();
        return;
    }
    if (!op->tcpReady) return;  // queued before the handle exists (TLS-less path)
    auto* write = new WriteRequest;
    write->op = op;
    write->data = std::move(op->outbox);
    op->outbox.clear();
    op->writeActive = true;
    uv_buf_t buf = uv_buf_init(write->data.data(), static_cast<unsigned int>(write->data.size()));
    if (uv_write(&write->req, reinterpret_cast<uv_stream_t*>(&op->tcp), &buf, 1, onWriteDone) != 0) {
        delete write;
        op->writeActive = false;
        failOp(op, "std/network: could not send the request");
    }
}

/// Writes the request head (plus the one-shot body unless streaming), then
/// attaches the streaming upload source when there is one.
void sendRequest(const std::shared_ptr<FetchOp>& op) {
    // The outbox is empty on every reachable call (connect/secureConnect
    // fire once, before any upload chunk can be queued), so move-assign the
    // built head instead of appending a copy of it; the append branch keeps
    // the old semantics if that invariant is ever broken.
    if (op->outbox.empty()) {
        op->outbox = buildRequest(*op);
    } else {
        op->outbox.append(buildRequest(*op));
    }
    flushWrites(op);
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
    if (op != nullptr && !op->readBufLoaned) {
        if (op->readBufCap < size) {
            op->readBuf.reset(new char[size]);
            op->readBufCap = size;
        }
        op->readBufLoaned = true;
        buf->base = op->readBuf.get();
        buf->len = static_cast<unsigned int>(op->readBufCap);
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
    if (op != nullptr && op->readBuf != nullptr && buf->base == op->readBuf.get()) {
        op->readBufLoaned = false;  // our reusable buffer: keep it for the next read
    } else if (buf->base != nullptr) {
        delete[] buf->base;
    }
    if (op == nullptr || op->done || nread == 0) return;
    if (nread < 0) {
        if (nread == UV_EOF) {
            finishOnEof(op);
        } else {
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
    return uv_tcp_connect(&op->connect, &op->tcp, addr, onConnected);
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
    uv_tcp_init(loop, &op->tcp);
    attachOp(reinterpret_cast<uv_handle_t*>(&op->tcp), op);
    op->tcpReady = true;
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
    flushWrites(op);
}

void attachUploadStream(const std::shared_ptr<FetchOp>& op) {
    if (op->streamAttached || !op->init.streamAttach) return;
    op->streamAttached = true;
    auto attach = op->init.streamAttach;
    attach(
        [op](const std::string& chunk) {
            if (op->done || op->streamEnded) return;
            char hex[24];
            std::snprintf(hex, sizeof(hex), "%zx", chunk.size());
            queueUpload(op, std::string(hex) + "\r\n" + chunk + "\r\n");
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
