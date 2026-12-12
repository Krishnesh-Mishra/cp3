// =============================================================================
// src/std/network/runtime_fetch.hpp - PRIVATE std/network fetch surfaces.
//
// OWNERSHIP: the std/network family (src/std/network/**). Shared by
// runtime_fetch.cpp (URL parsing, the request head, the response readers and
// the op lifecycle) and runtime_fetch_io.cpp (handle attachment, the libuv
// callbacks and `beginFetch`); never installed and never part of the
// generated-code contract.
//
// One `FetchOp` per in-flight request (one redirect hop). `parseHttpUrl`,
// `failOp`, `buildRequest`, `consume` and `finishOnEof` are defined in
// runtime_fetch.cpp, `beginFetch` and the upload write queue in
// runtime_fetch_io.cpp; every other helper stays TU-local (anonymous
// namespace), like the other network units.
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <uv.h>

#include "cp3/std/network.hpp"

namespace cp3::runtime::network::detail {

/// Case-insensitive substring test (`needleLower` is already lower case):
/// scans the view, allocates nothing. (Shared by both fetch TUs.)
inline bool containsLower(std::string_view haystack, std::string_view needleLower) {
    if (needleLower.empty()) return true;
    if (haystack.size() < needleLower.size()) return false;
    const auto lower = [](char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    };
    for (std::size_t i = 0; i + needleLower.size() <= haystack.size(); ++i) {
        std::size_t j = 0;
        while (j < needleLower.size() && lower(haystack[i + j]) == needleLower[j]) ++j;
        if (j == needleLower.size()) return true;
    }
    return false;
}

/// Case-insensitive equality against an ASCII literal/keyword, in place over
/// the view: no lower-cased copy of the probed text is materialised.
inline bool equalsIgnoreCase(std::string_view text, std::string_view other) {
    if (text.size() != other.size()) return false;
    const auto lower = [](char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    };
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (lower(text[i]) != lower(other[i])) return false;
    }
    return true;
}

// =============================================================================
// URL parsing
// =============================================================================
struct UrlParts {
    std::string host;
    int port = 80;
    std::string target = "/";  // path + query, exactly as sent on the request line
    bool isTls = false;
};

/// Parses `http://host[:port][/path]` or `https://host[:port][/path]`;
/// empty result string = success, else the rejection message.
std::string parseHttpUrl(const std::string& url, UrlParts& out);

/// The original fetch() call behind a hop chain: the user promise (fulfilled
/// at the final hop's head), the shared signal/init, and the redirect count.
struct FetchChain {
    Promise<FetchResponse> outer;
    AbortSignal signal;
    FetchInit baseInit;
    int redirects = 0;
    bool outerSettled = false;
    std::weak_ptr<struct FetchOp> currentOp;
};

// =============================================================================
// One in-flight request (one hop)
// =============================================================================
enum class ResponsePhase { Head, SizeLine, Chunk, AfterChunk, Trailers, Length, Close };

enum class DecodeMode { Identity, Zlib, Brotli };

/// One reusable plain-HTTP connection (the pool unit): the libuv handle,
/// its reusable read buffer and any unparsed leftover bytes live here so
/// a settled op can hand the connection back for the next request to the
/// same origin (HTTP/1.1 keep-alive) instead of dialing a fresh socket
/// per fetch. TLS connections are never pooled (the TlsSocket owns its
/// handle); streaming uploads never return theirs (see FetchOp::dontPool).
struct FetchConn {
    uv_tcp_t tcp{};
    bool tcpReady = false;
    struct sockaddr_storage peerAddr {};
    socklen_t peerAddrLen = 0;
    bool hasPeerAddr = false;
    // Reusable libuv read buffer (see FetchOp's old loan comment): onAlloc
    // lends it and onRead un-lends it after copying bytes into the op's
    // raw buffer; owned by the connection so pooled reuse keeps it warm.
    std::unique_ptr<char[]> readBuf;
    std::size_t readBufCap = 0;
    bool readBufLoaned = false;
    std::string leftover;  // bytes past the last completed response
};

struct FetchOp {
    Promise<FetchResponse> promise;  // legacy per-hop handle (unused; chain settles)
    UrlParts url;
    FetchInit init;
    std::string authority;    // host:port, for Host: and diagnostics
    std::string requestUrl;   // full URL string of this hop (response url)

    uv_connect_t connect{};
    uv_getaddrinfo_t dns{};
    uv_timer_t timeout{};
    // Plain-HTTP pooled connection (null on the TLS path); the handle,
    // read buffer and leftover bytes live in FetchConn so a settled op
    // can return the connection to the origin pool for reuse.
    std::shared_ptr<FetchConn> conn;
    bool timerReady = false;
    bool done = false;
    bool dnsPending = false;
    // Reused inflate/brotli output scratch for this connection's decodes
    // (grown once, refilled per segment; releaseOp-era hops allocate fresh).
    std::vector<unsigned char> decodeScratch;
    // https:// only: owns the `tls::TlsSocket` until the op settles (weak
    // captures in its slot lambdas keep the op ↔ socket cycle breakable).
    std::shared_ptr<void> tls;

    // Chain + delivery state.
    std::shared_ptr<FetchChain> chain;
    std::shared_ptr<FetchBodyState> bodyState;  // user-facing (final) or scratch
    bool delivered = false;                     // response handed to the user
    bool redirecting = false;                   // head decided: follow a redirect
    std::string redirectLocation;
    bool headHandled = false;

    std::string raw;         // unread input, or the body for non-chunked responses
    std::size_t cursor = 0;  // parse cursor into `raw`
    std::size_t fedRaw = 0;  // Length/Close body bytes already fed to the decoder
    std::uint16_t statusCode = 0;
    std::string statusText;
    std::vector<std::pair<std::string, std::string>> responseHeaders;  // name lower cased
    long long contentLength = -1;
    ResponsePhase phase = ResponsePhase::Head;
    long long chunkLeft = 0;

    // Incremental decompression (set up at the head).
    DecodeMode decodeMode = DecodeMode::Identity;
    void* zlibState = nullptr;    // z_stream*, owned here
    void* brotliState = nullptr;  // BrotliDecoderState*, owned here
    bool zStarted = false;
    bool zTriedRaw = false;

    // Upload write queue (one-shot request, or chunked streaming upload).
    std::string outbox;
    bool writeActive = false;
    bool streamUpload = false;
    bool streamAttached = false;
    bool streamEnded = false;

    // Connection-pool state (plain http only).
    bool framingComplete = false;      // response framing fully consumed
    bool respConnectionClose = false;  // response asked to close
    bool dontPool = false;             // streaming upload / user Connection: close
    bool returnToPool = false;         // decided in succeedOp, acted on in releaseOp
    bool reusedConn = false;           // checked out of the pool (stale-retry eligible)
    bool retriedFresh = false;
    std::size_t leftoverBytes = 0;     // raw.size() at pool checkout (stale detection)
    struct sockaddr_storage peerAddr {};
    socklen_t peerAddrLen = 0;
    bool hasPeerAddr = false;
};

// =============================================================================
// Shared entry points
// =============================================================================
/// Settles `op` as rejected (outer promise pre-head, body state post-head)
/// and releases its handles (runtime_fetch.cpp).
void failOp(const std::shared_ptr<FetchOp>& op, const std::string& message);

/// The request head (and, unless streaming, the body) built from `op.init`;
/// removes framing-owned names and adds the default Accept-Encoding.
std::string buildRequest(const FetchOp& op);

/// Releases the op's handles and its loop retain (exactly once), like the
/// fail/succeed paths always have (runtime_fetch.cpp).
void releaseOp(const std::shared_ptr<FetchOp>& op);

/// Feeds every received byte through the response state machine, delivering
/// the head at parse time and decoded segments as they arrive.
void consume(const std::shared_ptr<FetchOp>& op);

/// Handles the connection closing before the body is complete.
void finishOnEof(const std::shared_ptr<FetchOp>& op);

/// Starts tcp + timeout + DNS/connect for one hop (runtime_fetch_io.cpp).
std::shared_ptr<FetchOp> beginFetch(const UrlParts& url, const FetchInit& init,
                                     const std::shared_ptr<FetchChain>& chain,
                                     const std::string& requestUrl);

/// Returns a settled op's connection to the origin pool (or closes it when
/// the pool is full). Called by releaseOp for poolable ops (plain http
/// only; runtime_fetch_io.cpp).
void releaseConnToPool(const std::string& originKey,
                       const std::shared_ptr<FetchConn>& conn);

/// Stale-pooled-connection retry: when a reused connection turns out to
/// have been closed by the peer before any new response byte arrived,
/// restart an idempotent (GET/HEAD) request on a fresh connection.
/// True when the op was restarted (the caller must not fail it).
bool retryStaleConn(const std::shared_ptr<FetchOp>& op);

/// Queues one upload chunk through the op's write queue (runtime_fetch_io.cpp).
void queueUpload(const std::shared_ptr<FetchOp>& op, std::string bytes);

/// Attaches the init's streaming body source, framing chunks as they arrive.
void attachUploadStream(const std::shared_ptr<FetchOp>& op);

/// The rejection message for an aborted signal (`AbortError: ...`).
std::string abortMessage(const AbortSignal& signal);

}  // namespace cp3::runtime::network::detail
