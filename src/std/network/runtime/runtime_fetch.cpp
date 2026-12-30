// =============================================================================
// src/std/network/runtime_fetch.cpp - `std/network` HTTP client (`fetch`).
//
// OWNERSHIP: the std/network family (src/std/network/**). Same selection rule as
// runtime.cpp (the std/network native package row, D68): compiled + linked only
// for a program that imports "std/network".
// One request, one connection, `Connection: close`: fetch is an HTTP/1.1
// client - no connection reuse. Plain http:// goes over its own libuv TCP pump
// (runtime_fetch_io.cpp); https:// rides the same OpenSSL `TlsSocket` pump as
// `connectTls` / `createTlsServer` (beginTlsFetch there), with SNI + hostname
// verification and the embedded Mozilla CA bundle (or $SSL_CERT_FILE) unless
// the per-request TLS options relax them. The `fetch()` promise settles when
// the final response head arrives; the body then streams into the shared
// `FetchBodyState` behind the response (incrementally decompressed), and the
// readers (`text`/`json`/`arrayBuffer`/`blob`/`bytes`/`formData`) wait for
// that state to complete. Redirect chains run hop by hop: a redirect head
// suppresses user delivery, the hop body drains, and the next hop is built
// from the chain's base init (method rewriting, cross-origin header strips).
// This TU also carries the moved Ledger-L value types (Headers, FormData,
// Request, Response and their readers) formerly in runtime_web.cpp.
// =============================================================================
#include "cp3/std/network.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <uv.h>

#define ZLIB_CONST
#include <zlib.h>
#include <brotli/decode.h>

#include "runtime_fetch.hpp"
#include "runtime_loop.hpp"
#include "cp3/async/eventloop.hpp"
// NOTE: `cp3/std/url.hpp` is not on the cp3_runtime include path, so the
// redirect resolver below is a small manual RFC 3986 merge instead of
// reusing std/url's detail::resolve.

namespace cp3::runtime::network::detail {
namespace {

// =============================================================================
// Small string helpers (shared with the public value types below)
// =============================================================================
std::string lowerAscii(const std::string& text) {
    std::string out = text;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

std::string trimAscii(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string::npos) return {};
    const std::size_t last = text.find_last_not_of(" \t");
    return text.substr(first, last - first + 1);
}

/// Zero-copy trim: a view of `text` without the surrounding space/tab.
std::string_view trimView(std::string_view text) {
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos) return {};
    const std::size_t last = text.find_last_not_of(" \t");
    return text.substr(first, last - first + 1);
}

std::string upperAscii(const std::string& text) {
    std::string out = text;
    for (char& c : out) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

bool parsePort(std::string_view text, int& port) {
    if (text.empty() || text.size() > 5) return false;
    int value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
        value = value * 10 + (c - '0');
    }
    if (value <= 0 || value > 65535) return false;
    port = value;
    return true;
}

bool parseStatusCode(std::string_view text, std::uint16_t& code) {
    if (text.size() != 3) return false;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
    }
    code = static_cast<std::uint16_t>((text[0] - '0') * 100 +
                                      (text[1] - '0') * 10 + (text[2] - '0'));
    return true;
}

bool parseContentLength(std::string_view text, long long& length) {
    if (text.empty() || text.size() > 18) return false;
    long long value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
        value = value * 10 + (c - '0');
    }
    length = value;
    return true;
}

bool parseChunkSize(std::string_view text, long long& size) {
    if (text.empty() || text.size() > 15) return false;
    long long value = 0;
    for (char c : text) {
        int digit = -1;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return false;
        value = value * 16 + digit;
    }
    size = value;
    return true;
}

/// First value for `nameLower` as a view into the stored header strings
/// (valid while `headers` is untouched; every caller consumes it
/// synchronously). Avoids copying the value out just to inspect it.
std::string_view headerFirstView(
    const std::vector<std::pair<std::string, std::string>>& headers,
    std::string_view nameLower) {
    for (const auto& [name, value] : headers) {
        if (name == nameLower) return value;
    }
    return {};
}

// =============================================================================
// Settling and handle lifetime
// =============================================================================
/// Closes a handle and drops the reference it held; the op dies with its last
/// reference (in-flight DNS requests and writes keep it alive). The holder is
/// released LAST: dropping it can free the op inside libuv's close callback.
void closeOpHandle(uv_handle_t* handle) {
    if (uv_is_closing(handle)) return;
    uv_close(handle, [](uv_handle_t* closing) {
        auto* holder = static_cast<std::shared_ptr<FetchOp>*>(closing->data);
        closing->data = nullptr;
        delete holder;
    });
}

void destroyDecoder(FetchOp& op) {
    if (op.zlibState != nullptr) {
        auto* zs = static_cast<z_stream*>(op.zlibState);
        inflateEnd(zs);
        delete zs;
        op.zlibState = nullptr;
    }
    if (op.brotliState != nullptr) {
        BrotliDecoderDestroyInstance(static_cast<BrotliDecoderState*>(op.brotliState));
        op.brotliState = nullptr;
    }
    op.zStarted = false;
}

/// Rejects the chain's outer promise (pre-delivery failure).
void chainReject(FetchChain& chain, const std::string& message) {
    if (chain.outerSettled) return;
    chain.outerSettled = true;
    chain.outer.rejectWith(Thrown::make(message));
}

// =============================================================================
// Incremental decompression
// =============================================================================
void initDecoder(FetchOp& op) {
    op.decodeMode = DecodeMode::Identity;
    std::string_view encoding = headerFirstView(op.responseHeaders, "content-encoding");
    const std::size_t comma = encoding.find(',');
    if (comma != std::string_view::npos) encoding = encoding.substr(0, comma);
    encoding = trimView(encoding);
    if (equalsIgnoreCase(encoding, "gzip") || equalsIgnoreCase(encoding, "x-gzip") ||
        equalsIgnoreCase(encoding, "deflate")) {
        auto* zs = new z_stream{};
        if (inflateInit2(zs, MAX_WBITS + 32) == Z_OK) {
            op.zlibState = zs;
            op.decodeMode = DecodeMode::Zlib;
            return;
        }
        delete zs;
    } else if (equalsIgnoreCase(encoding, "br")) {
        BrotliDecoderState* state = BrotliDecoderCreateInstance(nullptr, nullptr, nullptr);
        if (state != nullptr) {
            op.brotliState = state;
            op.decodeMode = DecodeMode::Brotli;
        }
    }
}

/// The per-op inflate/decode scratch, grown once and reused across every
/// segment of this connection (also across pooled hops). The buffer is only
/// borrowed synchronously: produced bytes are copied into the body state
/// before the next inflate step, and `out.data()` is re-fetched every round,
/// so a reentrant body callback cannot invalidate the borrow.
std::vector<unsigned char>& decodeScratch(FetchOp& op) {
    if (op.decodeScratch.size() < 16384) op.decodeScratch.resize(16384);
    return op.decodeScratch;
}

/// Feeds one decoded segment into the body state. False = op failed here.
/// `segment` is a view into the receive buffer: it is consumed synchronously
/// (identity appends copy it into the body buffer; the decoders read it
/// directly) and never retained past this call.
bool emitDecoded(const std::shared_ptr<FetchOp>& op, std::string_view segment) {
    if (segment.empty() || op->done) return true;
    if (op->redirecting) return true;  // draining a redirect hop: discard
    if (op->decodeMode == DecodeMode::Identity) {
        op->bodyState->appendSegment(segment);
        return true;
    }
    if (op->decodeMode == DecodeMode::Zlib) {
        auto* zs = static_cast<z_stream*>(op->zlibState);
        zs->next_in = reinterpret_cast<const Bytef*>(segment.data());
        zs->avail_in = static_cast<uInt>(segment.size());
        std::vector<unsigned char>& out = decodeScratch(*op);
        for (;;) {
            zs->next_out = out.data();
            zs->avail_out = static_cast<uInt>(out.size());
            const int rc = inflate(zs, Z_NO_FLUSH);
            const std::size_t produced = out.size() - zs->avail_out;
            if (produced != 0) {
                op->zStarted = true;
                op->bodyState->appendSegment(
                    std::string(reinterpret_cast<const char*>(out.data()), produced));
            }
            if (rc == Z_STREAM_END) return true;
            if (rc == Z_OK || rc == Z_BUF_ERROR) {
                if (zs->avail_in == 0 && produced == 0) return true;
                if (rc == Z_BUF_ERROR && zs->avail_in == 0) return true;
                if (produced == out.size()) continue;
                return true;
            }
            // Raw-deflate fallback: one retry with -MAX_WBITS at stream start.
            if (!op->zStarted && !op->zTriedRaw) {
                op->zTriedRaw = true;
                inflateEnd(zs);
                if (inflateInit2(zs, -MAX_WBITS) == Z_OK) {
                    zs->next_in = reinterpret_cast<const Bytef*>(segment.data());
                    zs->avail_in = static_cast<uInt>(segment.size());
                    continue;
                }
            }
            failOp(op, "std/network: malformed compressed response");
            return false;
        }
    }
    // Brotli
    auto* state = static_cast<BrotliDecoderState*>(op->brotliState);
    const unsigned char* nextIn = reinterpret_cast<const unsigned char*>(segment.data());
    std::size_t availIn = segment.size();
    std::vector<unsigned char>& out = decodeScratch(*op);
    for (;;) {
        unsigned char* nextOut = out.data();
        std::size_t availOut = out.size();
        const BrotliDecoderResult rc =
            BrotliDecoderDecompressStream(state, &availIn, &nextIn, &availOut, &nextOut, nullptr);
        const std::size_t produced = out.size() - availOut;
        if (produced != 0) {
            op->bodyState->appendSegment(
                std::string(reinterpret_cast<const char*>(out.data()), produced));
        }
        if (rc == BROTLI_DECODER_RESULT_SUCCESS) return true;
        if (rc == BROTLI_DECODER_RESULT_NEEDS_MORE_INPUT) return true;
        if (rc == BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT) continue;
        failOp(op, "std/network: malformed compressed response");
        return false;
    }
}

/// Flushes any remaining decoded output at body completion (best effort).
void finishDecoder(const std::shared_ptr<FetchOp>& op) {
    if (op->redirecting) return;
    if (op->decodeMode == DecodeMode::Zlib && op->zlibState != nullptr) {
        auto* zs = static_cast<z_stream*>(op->zlibState);
        std::vector<unsigned char>& out = decodeScratch(*op);
        for (int guard = 0; guard < 64; ++guard) {
            zs->next_in = nullptr;
            zs->avail_in = 0;
            zs->next_out = out.data();
            zs->avail_out = static_cast<uInt>(out.size());
            const int rc = inflate(zs, Z_NO_FLUSH);
            const std::size_t produced = out.size() - zs->avail_out;
            if (produced != 0) {
                op->bodyState->appendSegment(
                    std::string(reinterpret_cast<const char*>(out.data()), produced));
            }
            if (rc != Z_OK || produced == 0) break;
        }
    } else if (op->decodeMode == DecodeMode::Brotli && op->brotliState != nullptr) {
        auto* state = static_cast<BrotliDecoderState*>(op->brotliState);
        std::vector<unsigned char>& out = decodeScratch(*op);
        for (int guard = 0; guard < 64; ++guard) {
            std::size_t availIn = 0;
            const unsigned char* nextIn = nullptr;
            unsigned char* nextOut = out.data();
            std::size_t availOut = out.size();
            const BrotliDecoderResult rc = BrotliDecoderDecompressStream(
                state, &availIn, &nextIn, &availOut, &nextOut, nullptr);
            const std::size_t produced = out.size() - availOut;
            if (produced != 0) {
                op->bodyState->appendSegment(
                    std::string(reinterpret_cast<const char*>(out.data()), produced));
            }
            if (rc != BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT || produced == 0) break;
        }
    }
}

// =============================================================================
// Response head: delivery / redirect decision
// =============================================================================
void deliverFinal(const std::shared_ptr<FetchOp>& op) {
    op->delivered = true;
    // Move (not copy) the head-time strings into the response: this runs at
    // most once per op (phase-guarded in consume, `delivered` set above),
    // the redirect path never reaches here, and nothing reads statusText /
    // requestUrl / responseHeaders after delivery (startNextHop reads
    // requestUrl only of redirecting ops, which are not delivered).
    FetchResponse response(op->statusCode, std::move(op->statusText),
                           Headers(std::move(op->responseHeaders)),
                           op->bodyState, std::move(op->requestUrl),
                           op->chain && op->chain->redirects > 0);
    if (op->chain) {
        if (!op->chain->outerSettled) {
            op->chain->outerSettled = true;
            op->chain->outer.fulfill(std::move(response));
        }
    } else {
        op->promise.fulfill(std::move(response));
    }
}

bool isRedirectStatus(std::uint16_t status) {
    return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

/// Head-time decision: redirect hops suppress delivery; anything else is
/// delivered to the user now and streams into its body state from here.
void decideHead(const std::shared_ptr<FetchOp>& op) {
    // View into the stored header value, consumed synchronously below (the
    // redirect branch copies it into `redirectLocation` before returning;
    // the deliver branch never touches it after deliverFinal moves the
    // headers out).
    const std::string_view location = headerFirstView(op->responseHeaders, "location");
    if (isRedirectStatus(op->statusCode) && !location.empty()) {
        std::string_view mode =
            op->chain ? std::string_view(op->chain->baseInit.redirect)
                      : std::string_view(op->init.redirect);
        if (mode.empty()) mode = "follow";
        if (mode == std::string_view("error")) {
            failOp(op, "std/network: redirect mode is error");
            return;
        }
        if (mode == std::string_view("follow")) {
            if (op->chain && op->chain->redirects >= 20) {
                failOp(op, "std/network: too many redirects");
                return;
            }
            op->redirecting = true;
            op->redirectLocation.assign(location.data(), location.size());
            return;
        }
        // "manual" (and unknown values): deliver this response as final.
    }
    deliverFinal(op);
}

// =============================================================================
// Redirect hop construction
// =============================================================================
struct SimpleUrl {
    std::string scheme;
    std::string authority;
    std::string host;
    int port = -1;  // explicit port, -1 = scheme default
    std::string path;
    std::string query;
    bool hasQuery = false;
};

SimpleUrl parseSimpleUrl(const std::string& url) {
    SimpleUrl out;
    std::string rest = url;
    const std::size_t hash = rest.find('#');
    if (hash != std::string::npos) rest = rest.substr(0, hash);
    const std::size_t schemeEnd = rest.find("://");
    if (schemeEnd != std::string::npos) {
        out.scheme = lowerAscii(rest.substr(0, schemeEnd));
        rest = rest.substr(schemeEnd + 3);
    }
    const std::size_t authEnd = rest.find_first_of("/?");
    out.authority = authEnd == std::string::npos ? rest : rest.substr(0, authEnd);
    rest = authEnd == std::string::npos ? std::string() : rest.substr(authEnd);
    const std::size_t q = rest.find('?');
    if (q != std::string::npos) {
        out.hasQuery = true;
        out.query = rest.substr(q + 1);
        out.path = rest.substr(0, q);
    } else {
        out.path = rest;
    }
    const std::size_t colon = out.authority.rfind(':');
    int parsedPort = -1;
    if (colon != std::string::npos && parsePort(out.authority.substr(colon + 1), parsedPort)) {
        out.host = lowerAscii(out.authority.substr(0, colon));
        out.port = parsedPort;
    } else {
        out.host = lowerAscii(out.authority);
    }
    return out;
}

int effectivePort(const SimpleUrl& url) {
    if (url.port >= 0) return url.port;
    return url.scheme == "https" ? 443 : 80;
}

std::string removeDotSegments(const std::string& path) {
    std::vector<std::string> segments;
    bool absolute = !path.empty() && path.front() == '/';
    bool trailingSlash = path.size() > 1 && path.back() == '/';
    std::size_t pos = 0;
    while (pos <= path.size()) {
        const std::size_t slash = path.find('/', pos);
        const std::string segment =
            slash == std::string::npos ? path.substr(pos) : path.substr(pos, slash - pos);
        if (segment == "..") {
            if (!segments.empty()) segments.pop_back();
            trailingSlash = true;
        } else if (!segment.empty() && segment != ".") {
            segments.push_back(segment);
        }
        if (slash == std::string::npos) break;
        pos = slash + 1;
    }
    std::string out = absolute ? "/" : "";
    for (std::size_t i = 0; i < segments.size(); ++i) {
        if (i != 0) out += "/";
        out += segments[i];
    }
    if (trailingSlash && !out.empty() && out.back() != '/') out += "/";
    if (out.empty()) out = absolute ? "/" : ".";
    return out;
}

std::string resolveLocation(const std::string& base, const std::string& location) {
    std::string loc = location;
    const std::size_t hash = loc.find('#');
    if (hash != std::string::npos) loc = loc.substr(0, hash);
    const SimpleUrl b = parseSimpleUrl(base);
    const std::string prefix = b.scheme + "://" + b.authority;
    if (loc.empty()) return prefix + b.path + (b.hasQuery ? "?" + b.query : std::string());
    if (loc.find("://") != std::string::npos) return loc;
    if (loc.rfind("//", 0) == 0) return b.scheme + ":" + loc;
    if (loc.front() == '/') return prefix + removeDotSegments(loc.substr(0, loc.find('?'))) +
                                   (loc.find('?') != std::string::npos
                                        ? loc.substr(loc.find('?'))
                                        : std::string());
    if (loc.front() == '?') return prefix + b.path + loc;
    const std::size_t q = loc.find('?');
    const std::string locPath = q == std::string::npos ? loc : loc.substr(0, q);
    const std::string locQuery = q == std::string::npos ? std::string() : loc.substr(q);
    std::string merged;
    if (b.path.empty()) {
        merged = "/" + locPath;
    } else {
        const std::size_t slash = b.path.rfind('/');
        merged = b.path.substr(0, slash + 1) + locPath;
    }
    return prefix + removeDotSegments(merged) + locQuery;
}

bool sameOrigin(const std::string& a, const std::string& b) {
    const SimpleUrl pa = parseSimpleUrl(a);
    const SimpleUrl pb = parseSimpleUrl(b);
    return pa.scheme == pb.scheme && pa.host == pb.host &&
           effectivePort(pa) == effectivePort(pb);
}

/// Returns the headers map without the named (lower-cased) entries.
StringMap withoutHeaders(const StringMap& in,
                         const std::vector<std::string>& dropLower) {
    if (!in) return in;
    StringMap out = collections::makeMap<std::string, std::string>();
    const auto entries = in->entries();
    for (const auto& [name, value] : *entries) {
        bool drop = false;
        for (const auto& d : dropLower) {
            if (lowerAscii(name) == d) { drop = true; break; }
        }
        if (!drop) out->set(name, value);
    }
    return out;
}

/// Builds the next hop from a completed redirect hop and releases the old op.
void startNextHop(const std::shared_ptr<FetchOp>& op) {
    auto chain = op->chain;
    const std::string location = op->redirectLocation;
    const std::uint16_t status = op->statusCode;
    const std::string oldMethod = upperAscii(op->init.method.empty() ? "GET" : op->init.method);
    const std::string oldUrl = op->requestUrl;

    auto failChain = [&](const std::string& message) {
        if (chain) chainReject(*chain, message);
        releaseOp(op);
    };

    if (!chain) {
        failChain("std/network: redirect without a fetch chain");
        return;
    }
    const std::string resolved = resolveLocation(oldUrl, location);
    UrlParts parts;
    const std::string error = parseHttpUrl(resolved, parts);
    if (!error.empty()) {
        failChain(error);
        return;
    }

    FetchInit next = chain->baseInit;
    bool dropBody = false;
    if (status == 303) {
        if (oldMethod != "HEAD") {
            next.method = "GET";
            dropBody = true;
        }
    } else if ((status == 301 || status == 302) && oldMethod == "POST") {
        next.method = "GET";
        dropBody = true;
    }
    if (dropBody) {
        next.body.clear();
        next.hasBody = false;
        next.bodyKind = FetchInit::BodyKind::None;
        next.blobBody.reset();
        next.form.reset();
        next.streamAttach = nullptr;
        next.headers = withoutHeaders(next.headers, {"content-type", "content-length",
                                                     "transfer-encoding"});
    }
    if (!sameOrigin(oldUrl, resolved)) {
        next.headers = withoutHeaders(next.headers, {"authorization", "cookie"});
    }

    chain->redirects += 1;
    auto nextOp = beginFetch(parts, next, chain, resolved);
    chain->currentOp = nextOp;
    releaseOp(op);
}

void succeedOp(const std::shared_ptr<FetchOp>& op) {
    if (op->done) return;
    finishDecoder(op);
    destroyDecoder(*op);
    op->done = true;
    if (op->redirecting) {
        startNextHop(op);
        return;
    }
    if (!op->delivered) deliverFinal(op);
    if (op->bodyState) op->bodyState->finishComplete();
    // No pipelining: trailing bytes cannot belong to a future request.
    op->returnToPool = op->conn && op->framingComplete && !op->respConnectionClose &&
        !op->dontPool && !op->writeActive && op->statusCode >= 200 &&
        op->cursor + op->fedRaw == op->raw.size();
    releaseOp(op);
}

// =============================================================================
// Request head and response parsing
// =============================================================================
/// Parses the status line and headers (headEnd = offset of the "\r\n\r\n" that
/// closes the head). False means "malformed".
bool parseHead(FetchOp& op, std::size_t headEnd) {
    // Zero-copy scan: every field is first located as a view into the
    // receive buffer; the only owning copies are the header name/value
    // strings stored for the Headers object (one allocation each, built
    // straight from the view - no intermediate line/key/value substrings).
    const std::string_view text(op.raw.data(), op.raw.size());
    const std::size_t firstEnd = text.find("\r\n");
    if (firstEnd == std::string_view::npos || firstEnd < 12) return false;
    if (!parseStatusCode(text.substr(9, 3), op.statusCode)) return false;
    op.statusText =
        firstEnd > 13 ? std::string(text.substr(13, firstEnd - 13)) : std::string();
    op.contentLength = -1;
    op.respConnectionClose = !text.starts_with("HTTP/1.1 ");
    op.responseHeaders.clear();
    if (op.responseHeaders.capacity() < 8) op.responseHeaders.reserve(8);
    bool chunked = false;
    for (std::size_t pos = firstEnd + 2; pos < headEnd;) {
        const std::size_t end = text.find("\r\n", pos);
        if (end == std::string_view::npos || end > headEnd) return false;
        const std::string_view line = text.substr(pos, end - pos);
        pos = end + 2;
        const std::size_t colon = line.find(':');
        if (colon == std::string_view::npos) continue;
        const std::string_view keyView = line.substr(0, colon);
        const std::string_view valueView = trimView(line.substr(colon + 1));
        std::string key;
        key.reserve(keyView.size());
        for (const char c : keyView) {
            key.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
        }
        std::string value(valueView);
        // Read the framing names BEFORE moving `key`/`value` into the
        // headers list: comparing a moved-from string is always false.
        const bool isContentLength = key == "content-length";
        const bool isTransferEncoding =
            key == "transfer-encoding" && containsLower(valueView, "chunked");
        const bool isConnectionClose =
            key == "connection" && containsLower(valueView, "close");
        long long parsedLength = -1;
        if (isContentLength && !parseContentLength(valueView, parsedLength)) return false;
        // Every header is kept (duplicates included) for the Headers object;
        // the framing names are also read out below.
        op.responseHeaders.emplace_back(std::move(key), std::move(value));
        if (isContentLength) {
            op.contentLength = parsedLength;
        } else if (isTransferEncoding) {
            chunked = true;
        } else if (isConnectionClose) {
            op.respConnectionClose = true;
        }
    }
    op.cursor = headEnd + 4;
    op.phase = chunked ? ResponsePhase::SizeLine
                       : (op.contentLength >= 0 ? ResponsePhase::Length : ResponsePhase::Close);
    return true;
}

void parseChunkedBody(const std::shared_ptr<FetchOp>& op) {
    while (!op->done) {
        const std::string& text = op->raw;
        const std::size_t available = text.size() - op->cursor;
        if (op->phase == ResponsePhase::SizeLine) {
            const std::size_t end = text.find("\r\n", op->cursor);
            if (end == std::string::npos) return;
            const std::size_t semi = text.find(';', op->cursor);
            const std::size_t hexEnd = semi != std::string::npos && semi < end ? semi : end;
            long long size = 0;
            if (!parseChunkSize(trimView(std::string_view(text.data() + op->cursor,
                                                          hexEnd - op->cursor)),
                                size)) {
                failOp(op, "std/network: malformed chunked response");
                return;
            }
            op->cursor = end + 2;
            op->chunkLeft = size;
            op->phase = size == 0 ? ResponsePhase::Trailers : ResponsePhase::Chunk;
            continue;
        }
        if (op->phase == ResponsePhase::Chunk) {
            const std::size_t take = static_cast<std::size_t>(
                available < static_cast<std::size_t>(op->chunkLeft) ? available : op->chunkLeft);
            // View into the receive buffer, consumed synchronously by
            // emitDecoded (its documented contract); cursor/chunkLeft are
            // advanced first, exactly as with the previous owning copy.
            const std::string_view piece(text.data() + op->cursor, take);
            op->cursor += take;
            op->chunkLeft -= static_cast<long long>(take);
            if (!piece.empty() && !emitDecoded(op, piece)) return;
            if (op->done) return;
            if (op->chunkLeft > 0) return;
            op->phase = ResponsePhase::AfterChunk;
            continue;
        }
        if (op->phase == ResponsePhase::AfterChunk) {
            if (available < 2) return;
            op->cursor += 2;
            op->phase = ResponsePhase::SizeLine;
            continue;
        }
        if (op->phase == ResponsePhase::Trailers) {
            const std::size_t end = text.find("\r\n", op->cursor);
            if (end == std::string::npos) return;
            const bool emptyLine = end == op->cursor;
            op->cursor = end + 2;
            if (emptyLine) {
                op->framingComplete = true;
                succeedOp(op);
                return;
            }
            continue;
        }
        return;
    }
}

bool noBodyResponse(const FetchOp& op) {
    if (equalsIgnoreCase(op.init.method, "HEAD")) return true;
    if (op.statusCode == 204 || op.statusCode == 304) return true;
    if (op.statusCode >= 100 && op.statusCode < 200) return true;
    return false;
}

}  // namespace

void releaseOp(const std::shared_ptr<FetchOp>& op) {
    if (op->dnsPending) {
        uv_cancel(reinterpret_cast<uv_req_t*>(&op->dns));
        op->dnsPending = false;
    }
    // Break the upload cycle: op -> streamAttach -> source -> handlers -> op.
    op->init.streamAttach = nullptr;
    op->outbox.clear();
    releaseNetwork();
    // Break the op -> socket -> slot -> op cycle introduced by the TLS
    // fetch's strong captures. The socket is NOT destroyed inline: settle
    // usually happens inside a libuv callback (the socket's own read pump),
    // and ~TlsSocket -> destroy() frees the impl that the pump is still
    // using. Defer the drop to the next drain point; the libuv handles are
    // closed inside it, after the current callback stack unwinds.
    if (op->tls) {
        std::shared_ptr<void> tls = std::move(op->tls);
        op->tls.reset();
        currentLoop().post([tls = std::move(tls)]() {});
    }
    if (op->timerReady) {
        uv_timer_stop(&op->timeout);
        closeOpHandle(reinterpret_cast<uv_handle_t*>(&op->timeout));
    }
    if (op->conn) {
        if (op->returnToPool) {
            releaseConnToPool(op->authority, op->conn);
            op->conn.reset();
        } else {
            // The handle holds the op until uv_close completes. Keep its storage.
            closeOpHandle(reinterpret_cast<uv_handle_t*>(&op->conn->tcp));
        }
    }
}

std::string abortMessage(const AbortSignal& signal) {
    const std::string r = signal.reason();
    return "AbortError: " + (r.empty() ? std::string("aborted") : r);
}

// =============================================================================
// Body state (FetchBodyState members + the buffered-reader claim)
// =============================================================================
FetchBodyState::FetchBodyState() {
    // A failed body with no reader/stream attached must not surface as an
    // unhandled rejection; readers observe the rejection through their own
    // derived promises.
    (void)donePromise.catchError([](Thrown) {});
}

bool claimFetchBody(FetchBodyState& state) {
    if (state.mode != 0) return false;
    state.mode = 1;
    return true;
}

void FetchBodyState::appendSegment(const std::string& segment) {
    appendSegment(std::string_view(segment));
}

void FetchBodyState::appendSegment(std::string_view segment) {
    if (cancelled || complete || !error.empty() || segment.empty()) return;
    buffer.append(segment.data(), segment.size());
    const auto sinks = cloneSinks;
    for (const auto& sink : sinks) {
        if (sink && sink.get() != this) sink->appendSegment(segment);
    }
    if (mode == 2) {
        delivered = buffer.size();
        if (onChunk) {
            auto cb = onChunk;
            cb(std::string(segment));
        }
        if (onChunkBuffer) {
            auto cb = onChunkBuffer;
            cb(buffer::from(std::string(segment)));
        }
    }
}

void FetchBodyState::finishComplete() {
    if (complete || !error.empty()) return;
    complete = true;
    const auto sinks = cloneSinks;
    for (const auto& sink : sinks) {
        if (sink && sink.get() != this) sink->finishComplete();
    }
    if (mode == 2 && onDone && !endFired) {
        endFired = true;
        auto cb = onDone;
        cb();
    }
    donePromise.fulfill();
}

void FetchBodyState::finishError(const std::string& message) {
    if (complete || !error.empty()) return;
    error = message;
    const auto sinks = cloneSinks;
    for (const auto& sink : sinks) {
        if (sink && sink.get() != this) sink->finishError(message);
    }
    if (mode == 2 && !errorFired) {
        bool fired = false;
        if (onError) {
            fired = true;
            auto cb = onError;
            cb(message);
        }
        if (onErrorThrown) {
            fired = true;
            auto cb = onErrorThrown;
            cb(Thrown::make(message));
        }
        errorFired = fired;
    }
    donePromise.rejectWith(Thrown::make(message));
}

// =============================================================================
// URL parsing / op lifecycle (shared with runtime_fetch_io.cpp)
// =============================================================================
std::string parseHttpUrl(const std::string& url, UrlParts& out) {
    const bool isHttps = url.rfind("https://", 0) == 0;
    if (!isHttps && url.rfind("http://", 0) != 0) {
        return "std/network: fetch() needs an http:// or https:// URL, got: " + url;
    }
    // One scan over views into `url`; the only owning copies are the two
    // fields that are actually stored (`host`, `target`), made once each
    // straight from the view (previously `rest` and `authority` were owning
    // substrings copied again into those fields).
    const std::size_t prefixSize = isHttps ? 8 : 7;
    std::string_view rest(url.data() + prefixSize, url.size() - prefixSize);
    const std::size_t hash = rest.find('#');
    if (hash != std::string_view::npos) rest = rest.substr(0, hash);
    const std::size_t slash = rest.find('/');
    const std::string_view authority =
        slash == std::string_view::npos ? rest : rest.substr(0, slash);
    if (slash != std::string_view::npos) {
        out.target.assign(rest.data() + slash, rest.size() - slash);
    }
    const std::size_t colon = authority.rfind(':');
    if (colon == std::string_view::npos) {
        out.host.assign(authority.data(), authority.size());
        if (isHttps) out.port = 443;
    } else {
        out.host.assign(authority.data(), colon);
        if (!parsePort(authority.substr(colon + 1), out.port)) {
            return "std/network: bad port in URL: " + url;
        }
    }
    if (isHttps) out.isTls = true;
    if (out.host.empty()) {
        return "std/network: missing host in URL: " + url;
    }
    return {};
}

void failOp(const std::shared_ptr<FetchOp>& op, const std::string& message) {
    if (op->done) return;
    op->done = true;
    destroyDecoder(*op);
    if (!op->delivered) {
        if (op->chain) {
            chainReject(*op->chain, message);
        } else {
            op->promise.rejectWith(Thrown::make(message));
        }
        if (op->bodyState && !op->redirecting) op->bodyState->finishError(message);
    } else if (op->bodyState) {
        op->bodyState->finishError(message);
    }
    releaseOp(op);
}

std::string buildRequest(const FetchOp& op) {
    const bool streaming = op.init.bodyKind == FetchInit::BodyKind::Stream;
    const std::string_view method =
        op.init.method.empty() ? std::string_view("GET") : std::string_view(op.init.method);
    // One-shot body viewed in place (never copied into the head): Blob
    // bytes live in the shared blobBody, string/Buffer bytes in init.body.
    // The transport sends this view as a second write buffer (plain http)
    // or appends it for the one-string TLS sink (runtime_fetch_io.cpp);
    // only its size is needed here, for Content-Length.
    const std::string& bodyBytes =
        (op.init.bodyKind == FetchInit::BodyKind::BlobBody && op.init.blobBody)
            ? op.init.blobBody->rawBytes()
            : op.init.body;
    // Estimate the whole head up front and append into one reserved buffer:
    // no `operator+` intermediate strings and no growth reallocs. The
    // 192-byte slack covers every fixed line (request-line suffix,
    // Host/Accept/Connection, the default Accept-Encoding or the chunked
    // line, the Content-Length line, the blank line).
    std::size_t headerBytes = 0;
    if (op.init.headers) {
        // First pass only sizes the reserve; `forEach` visits the map in the
        // same order `entries()` did, in place, with no owning Array copy.
        op.init.headers->forEach(
            [&headerBytes](const std::string& value, const std::string& name) {
                headerBytes += name.size() + value.size() + 4;
            });
    }
    std::string request;
    request.reserve(method.size() + op.url.target.size() + op.authority.size() +
                    headerBytes + 192);
    const auto append = [&request](std::string_view part) {
        request.append(part.data(), part.size());
    };
    append(method);
    append(" ");
    append(op.url.target);
    append(" HTTP/1.1\r\nHost: ");
    append(op.authority);
    // No Connection header: HTTP/1.1 persistent by default, so the
    // connection can return to the origin pool for reuse (a user
    // Connection header is framing-owned and skipped below either way).
    append("\r\nAccept: */*\r\n");
    bool userAcceptEncoding = false;
    if (op.init.headers) {
        op.init.headers->forEach([&](const std::string& value, const std::string& name) {
            // Framing-owned names are classified in place (no lowered copy)
            // and skipped exactly as before; a user Accept-Encoding is kept
            // and suppresses the default below.
            if (equalsIgnoreCase(name, "host") || equalsIgnoreCase(name, "content-length") ||
                equalsIgnoreCase(name, "connection") ||
                equalsIgnoreCase(name, "transfer-encoding")) {
                return;
            }
            if (equalsIgnoreCase(name, "accept-encoding")) userAcceptEncoding = true;
            append(name);
            append(": ");
            append(value);
            append("\r\n");
        });
    }
    if (!userAcceptEncoding) {
        append("Accept-Encoding: gzip, deflate, br\r\n");
    }
    if (streaming) {
        append("Transfer-Encoding: chunked\r\n");
    } else if (op.init.hasBody) {
        append("Content-Length: ");
        // Stack-buffer decimal: no std::to_string temporary for the length.
        char digits[24];
        std::size_t pos = sizeof(digits);
        std::size_t value = bodyBytes.size();
        do {
            digits[--pos] = static_cast<char>('0' + value % 10);
            value /= 10;
        } while (value != 0);
        append(std::string_view(digits + pos, sizeof(digits) - pos));
        append("\r\n");
    }
    append("\r\n");
    return request;
}

void consume(const std::shared_ptr<FetchOp>& op) {
    if (op->done) return;
    if (op->phase == ResponsePhase::Head) {
        const std::size_t headEnd = op->raw.find("\r\n\r\n");
        if (headEnd == std::string::npos) {
            if (op->raw.size() > 65536) {
                failOp(op, "std/network: response head too large");
            }
            return;
        }
        if (!parseHead(*op, headEnd)) {
            failOp(op, "std/network: malformed response head");
            return;
        }
        op->headHandled = true;
        initDecoder(*op);
        decideHead(op);
        if (op->done) return;
        if (noBodyResponse(*op)) {
            op->framingComplete = true;
            succeedOp(op);
            return;
        }
    }
    if (op->phase == ResponsePhase::Length || op->phase == ResponsePhase::Close) {
        const std::size_t available = op->raw.size() - op->cursor;
        std::size_t want = available;
        if (op->phase == ResponsePhase::Length) {
            const auto total = static_cast<std::size_t>(op->contentLength);
            if (want > total) want = total;
        }
        if (want > op->fedRaw) {
            // View into `raw` instead of an owning substr copy: emitDecoded
            // consumes the segment synchronously (identity appends copy the
            // bytes into the body state). fedRaw still advances first.
            const std::string_view segment(op->raw.data() + op->cursor + op->fedRaw,
                                           want - op->fedRaw);
            op->fedRaw = want;
            if (!emitDecoded(op, segment)) return;
            if (op->done) return;
        }
        if (op->phase == ResponsePhase::Length &&
            op->fedRaw >= static_cast<std::size_t>(op->contentLength)) {
            op->framingComplete = true;
            succeedOp(op);
        }
        return;
    }
    parseChunkedBody(op);
    // Keep only input the decoder has yet to consume, including a partial
    // size line, chunk terminator, or trailer carried over to the next read.
    if (!op->done && op->cursor != 0) {
        op->raw.erase(0, op->cursor);
        op->cursor = 0;
    }
}

void finishOnEof(const std::shared_ptr<FetchOp>& op) {
    if (op->done) return;
    if (op->phase == ResponsePhase::Head) {
        // A pooled connection the peer closed while idle surfaces here;
        // retry idempotent requests once on a fresh connection.
        if (retryStaleConn(op)) return;
        failOp(op, "std/network: connection closed before the response head");
        return;
    }
    if (op->phase == ResponsePhase::Close) {
        succeedOp(op);
        return;
    }
    if (op->phase == ResponsePhase::Length &&
        op->fedRaw >= static_cast<std::size_t>(op->contentLength)) {
        succeedOp(op);
        return;
    }
    failOp(op, "std/network: response body truncated");
}

}  // namespace cp3::runtime::network::detail

// =============================================================================
// Public value types: FetchBodyStream, FetchResponse readers, Headers,
// FormData, Request, Response (moved here from runtime_web.cpp).
// =============================================================================
namespace cp3::runtime::network {

// Upgrade requests use the same body state as HTTP. WebSocket-only clients
// link the fetch transport but do not pull in the HTTP server dispatcher.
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

namespace {

constexpr const char* kBodyUsedMessage = "TypeError: Body is unusable: body already used";
constexpr const char* kFormBoundary = "----cp3formboundary7c1a";

std::string lowerText(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

std::string trimText(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const std::size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

/// The bare media type of a Content-Type header (parameters stripped).
std::string mimeOf(const std::string& contentType) {
    return lowerText(trimText(contentType.substr(0, contentType.find(';'))));
}

bool mapHasHeader(const StringMap& map, const std::string& nameLower) {
    if (!map) return false;
    const auto entries = map->entries();
    for (const auto& [name, value] : *entries) {
        (void)value;
        if (lowerText(name) == nameLower) return true;
    }
    return false;
}

void mapSetHeader(FetchInit& init, const std::string& name, const std::string& value) {
    if (!init.headers) init.headers = collections::makeMap<std::string, std::string>();
    init.headers->set(name, value);
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string percentDecode(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '+') {
            out.push_back(' ');
        } else if (c == '%' && i + 2 < text.size() && hexDigit(text[i + 1]) >= 0 &&
                   hexDigit(text[i + 2]) >= 0) {
            out.push_back(static_cast<char>((hexDigit(text[i + 1]) << 4) | hexDigit(text[i + 2])));
            i += 2;
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string quotedParam(const std::string& text, const std::string& key) {
    // `key="value"` with a real parameter boundary before the key (so a
    // search for `name=` cannot land inside `filename=`).
    const std::string needle = key + "=";
    std::size_t pos = 0;
    while ((pos = text.find(needle, pos)) != std::string::npos) {
        const bool boundary = pos == 0 || text[pos - 1] == ';' || text[pos - 1] == ' ' ||
                              text[pos - 1] == '\t';
        const std::size_t valueAt = pos + needle.size();
        if (boundary && valueAt < text.size() && text[valueAt] == '"') {
            const std::size_t end = text.find('"', valueAt + 1);
            if (end != std::string::npos) return text.substr(valueAt + 1, end - valueAt - 1);
            return text.substr(valueAt + 1);
        }
        pos += needle.size();
    }
    return {};
}

bool hasQuotedParam(const std::string& text, const std::string& key) {
    const std::string needle = key + "=\"";
    std::size_t pos = 0;
    while ((pos = text.find(needle, pos)) != std::string::npos) {
        if (pos == 0 || text[pos - 1] == ';' || text[pos - 1] == ' ' || text[pos - 1] == '\t') {
            return true;
        }
        pos += needle.size();
    }
    return false;
}

FormData parseFormDataBody(const std::string& body, const std::string& contentType) {
    FormData form;
    const std::string mime = mimeOf(contentType);
    if (mime == "application/x-www-form-urlencoded") {
        std::size_t pos = 0;
        while (pos <= body.size()) {
            const std::size_t amp = body.find('&', pos);
            const std::string part =
                amp == std::string::npos ? body.substr(pos) : body.substr(pos, amp - pos);
            if (!part.empty()) {
                const std::size_t eq = part.find('=');
                if (eq == std::string::npos) {
                    form.append(percentDecode(part), std::string());
                } else {
                    form.append(percentDecode(part.substr(0, eq)),
                                percentDecode(part.substr(eq + 1)));
                }
            }
            if (amp == std::string::npos) break;
            pos = amp + 1;
        }
        return form;
    }
    if (mime != "multipart/form-data") return form;
    std::string boundary;
    {
        const std::size_t at = lowerText(contentType).find("boundary=");
        if (at == std::string::npos) return form;
        std::string rest = trimText(contentType.substr(at + 9));
        if (!rest.empty() && rest.front() == '"') {
            const std::size_t end = rest.find('"', 1);
            boundary = rest.substr(1, end == std::string::npos ? end : end - 1);
        } else {
            boundary = rest.substr(0, rest.find(';'));
            boundary = trimText(boundary);
        }
    }
    if (boundary.empty()) return form;
    const std::string delim = "--" + boundary;
    std::size_t pos = 0;
    while (true) {
        const std::size_t at = body.find(delim, pos);
        if (at == std::string::npos) break;
        std::size_t cursor = at + delim.size();
        if (body.compare(cursor, 2, "--") == 0) break;
        if (body.compare(cursor, 2, "\r\n") == 0) cursor += 2;
        else if (cursor < body.size() && body[cursor] == '\n') cursor += 1;
        const std::size_t headEnd = body.find("\r\n\r\n", cursor);
        if (headEnd == std::string::npos) break;
        const std::string headBlock = body.substr(cursor, headEnd - cursor);
        const std::size_t bodyStart = headEnd + 4;
        const std::string closeSeq = "\r\n" + delim;
        const std::size_t nextAt = body.find(closeSeq, bodyStart);
        const std::string partBody =
            nextAt == std::string::npos ? body.substr(bodyStart)
                                        : body.substr(bodyStart, nextAt - bodyStart);
        std::string disposition;
        std::string partContentType;
        std::size_t linePos = 0;
        while (linePos <= headBlock.size()) {
            const std::size_t eol = headBlock.find("\r\n", linePos);
            const std::string line = eol == std::string::npos
                                         ? headBlock.substr(linePos)
                                         : headBlock.substr(linePos, eol - linePos);
            const std::size_t colon = line.find(':');
            if (colon != std::string::npos) {
                const std::string key = lowerText(trimText(line.substr(0, colon)));
                const std::string value = trimText(line.substr(colon + 1));
                if (key == "content-disposition") disposition = value;
                else if (key == "content-type") partContentType = value;
            }
            if (eol == std::string::npos) break;
            linePos = eol + 2;
        }
        const std::string name = quotedParam(disposition, "name");
        if (!name.empty() || hasQuotedParam(disposition, "name")) {
            if (hasQuotedParam(disposition, "filename")) {
                FormData::Entry entry;
                entry.name = name;
                entry.isBlob = true;
                entry.blob = buffer::Blob(partBody, partContentType);
                entry.filename = quotedParam(disposition, "filename");
                entry.contentType = partContentType;
                form.appendEntry(std::move(entry));
            } else {
                form.append(name, partBody);
            }
        }
        if (nextAt == std::string::npos) break;
        pos = nextAt + 2;
    }
    return form;
}

bool claimRequestBody(const Request& request) {
    if (request.bodyUsed) return false;
    request.bodyUsed = true;
    return true;
}

std::string requestBodyBytes(const Request& request) {
    if (request.form && !request.hasBody) return request.form->encode(kFormBoundary);
    return request.body;
}

template <class F>
void fireStreamError(detail::FetchBodyState& state, F&& invoke) {
    const std::string message = !state.error.empty() ? state.error : state.streamError;
    if (message.empty() || state.errorFired) return;
    state.errorFired = true;
    invoke(message);
}

void maybeFireEnd(detail::FetchBodyState& state) {
    if (state.complete && state.onDone && !state.endFired) {
        state.endFired = true;
        auto cb = state.onDone;
        cb();
    }
}

bool claimStreamData(detail::FetchBodyState& state) {
    if (state.mode == 1) {
        state.streamError = kBodyUsedMessage;
        fireStreamError(state, [&state](const std::string& message) {
            if (state.onError) state.onError(message);
            if (state.onErrorThrown) state.onErrorThrown(Thrown::make(message));
        });
        return false;
    }
    if (state.mode == 0) state.mode = 2;
    return true;
}

}  // namespace

// --- FetchBodyStream -----------------------------------------------------------
void FetchBodyStream::on(const std::string& event,
                         std::function<void(const std::string&)> handler) const {
    if (!state_ || state_->cancelled || !handler) return;
    auto& state = *state_;
    if (event == "data") {
        if (!claimStreamData(state)) return;
        state.onChunk = handler;
        if (state.delivered < state.buffer.size()) {
            std::string segment = state.buffer.substr(state.delivered);
            state.delivered = state.buffer.size();
            handler(segment);
        }
        maybeFireEnd(state);
    } else if (event == "error") {
        state.onError = handler;
        fireStreamError(state, [&state](const std::string& message) {
            if (state.onError) state.onError(message);
        });
    }
}

void FetchBodyStream::on(const std::string& event,
                         std::function<void(const buffer::Buffer&)> handler) const {
    if (!state_ || state_->cancelled || !handler) return;
    auto& state = *state_;
    if (event != "data") return;
    if (!claimStreamData(state)) return;
    state.onChunkBuffer = handler;
    if (state.delivered < state.buffer.size()) {
        std::string segment = state.buffer.substr(state.delivered);
        state.delivered = state.buffer.size();
        handler(buffer::from(segment));
    }
    maybeFireEnd(state);
}

void FetchBodyStream::on(const std::string& event, std::function<void()> handler) const {
    if (!state_ || state_->cancelled || !handler) return;
    auto& state = *state_;
    if (event == "end") {
        state.onDone = handler;
        maybeFireEnd(state);
    } else if (event == "data") {
        if (!claimStreamData(state)) return;
        if (state.delivered < state.buffer.size()) state.delivered = state.buffer.size();
        handler();
        maybeFireEnd(state);
    }
}

void FetchBodyStream::on(const std::string& event, std::function<void(Thrown)> handler) const {
    if (!state_ || state_->cancelled || !handler) return;
    auto& state = *state_;
    if (event != "error") return;
    state.onErrorThrown = handler;
    fireStreamError(state, [&state](const std::string& message) {
        if (state.onErrorThrown) state.onErrorThrown(Thrown::make(message));
    });
}

void FetchBodyStream::cancel() const {
    if (!state_ || state_->cancelled) return;
    state_->cancelled = true;
    if (state_->cancelTransport) {
        auto cb = state_->cancelTransport;
        state_->cancelTransport = nullptr;
        cb();
    }
}

// --- FetchResponse -------------------------------------------------------------
FetchResponse::FetchResponse() : bodyState_(std::make_shared<BodyState>()) {}

FetchResponse::FetchResponse(std::uint16_t statusCode, std::string statusText_,
                             std::string body, StringMap headers_)
    : ok(statusCode >= 200 && statusCode < 300),
      status(statusCode),
      statusText(std::move(statusText_)),
      headers(headers_),
      bodyState_(std::make_shared<BodyState>()) {
    bodyState_->buffer = std::move(body);
    bodyState_->complete = true;
    bodyState_->donePromise.fulfill();
}

Promise<std::string> FetchResponse::text() const {
    if (!bodyState_ || !detail::claimFetchBody(*bodyState_)) {
        return Promise<std::string>::reject(Thrown::make(kBodyUsedMessage));
    }
    auto state = bodyState_;
    return state->donePromise.then([state]() { return state->buffer; });
}

Promise<buffer::Buffer> FetchResponse::arrayBuffer() const {
    if (!bodyState_ || !detail::claimFetchBody(*bodyState_)) {
        return Promise<buffer::Buffer>::reject(Thrown::make(kBodyUsedMessage));
    }
    auto state = bodyState_;
    return state->donePromise.then([state]() { return buffer::from(state->buffer); });
}

Promise<buffer::Buffer> FetchResponse::bytes() const { return arrayBuffer(); }

Promise<buffer::Blob> FetchResponse::blob() const {
    if (!bodyState_ || !detail::claimFetchBody(*bodyState_)) {
        return Promise<buffer::Blob>::reject(Thrown::make(kBodyUsedMessage));
    }
    auto state = bodyState_;
    const std::string type = mimeOf(headers.get("content-type"));
    return state->donePromise.then([state, type]() { return buffer::Blob(state->buffer, type); });
}

Promise<FormData> FetchResponse::formData() const {
    if (!bodyState_ || !detail::claimFetchBody(*bodyState_)) {
        return Promise<FormData>::reject(Thrown::make(kBodyUsedMessage));
    }
    auto state = bodyState_;
    const std::string contentType = headers.get("content-type");
    return state->donePromise.then(
        [state, contentType]() { return parseFormDataBody(state->buffer, contentType); });
}

FetchBodyStream FetchResponse::bodyStream() const {
    if (!bodyState_) return FetchBodyStream();
    return FetchBodyStream(bodyState_);
}

FetchResponse FetchResponse::clone() const {
    if (!bodyState_) return *this;
    if (bodyState_->mode == 2) {
        throw Thrown::make("TypeError: Body is unusable: cannot clone a streamed body");
    }
    auto fresh = std::make_shared<BodyState>();
    fresh->buffer = bodyState_->buffer;
    if (bodyState_->complete) {
        fresh->complete = true;
        fresh->donePromise.fulfill();
    } else if (!bodyState_->error.empty()) {
        fresh->error = bodyState_->error;
        fresh->donePromise.rejectWith(Thrown::make(fresh->error));
    } else {
        bodyState_->cloneSinks.push_back(fresh);
    }
    FetchResponse out = *this;
    out.bodyState_ = std::move(fresh);
    return out;
}

// --- Headers -------------------------------------------------------------------
Headers::Headers(const StringMap& map) {
    if (map) {
        // `entries()` returns an owning `Array` (a `Ref`); keep it in a named
        // local so the vector outlives the loop (no deref of a prvalue Ref).
        const auto entries = map->entries();
        for (const auto& [k, v] : *entries) entries_.emplace_back(k, v);
    }
}
Headers::Headers(std::vector<std::pair<std::string, std::string>> pairs)
    : entries_(std::move(pairs)) {}
std::string Headers::get(const std::string& name) const {
    const std::string want = lowerText(name);
    for (const auto& [k, v] : entries_) if (lowerText(k) == want) return v;
    return {};
}
bool Headers::has(const std::string& name) const {
    const std::string want = lowerText(name);
    for (const auto& [k, v] : entries_) { (void)v; if (lowerText(k) == want) return true; }
    return false;
}
void Headers::set(const std::string& name, const std::string& value) {
    const std::string want = lowerText(name);
    bool found = false;
    for (auto& [k, v] : entries_) if (lowerText(k) == want) { v = value; found = true; }
    if (!found) entries_.emplace_back(name, value);
}
void Headers::append(const std::string& name, const std::string& value) {
    entries_.emplace_back(name, value);
}
void Headers::remove(const std::string& name) {
    const std::string want = lowerText(name);
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
        [&](const auto& p) { return lowerText(p.first) == want; }), entries_.end());
}
StringMap Headers::toMap() const {
    StringMap map = collections::makeMap<std::string, std::string>();
    for (const auto& [k, v] : entries_) map->set(lowerText(k), v);
    return map;
}
Array<std::pair<std::string, std::string>> Headers::entries() const {
    return ::cp3::runtime::makeArray<std::pair<std::string, std::string>>(entries_);
}
Array<std::string> Headers::getSetCookie() const {
    std::vector<std::string> out;
    for (const auto& [k, v] : entries_) {
        if (lowerText(k) == "set-cookie") out.push_back(v);
    }
    return ::cp3::runtime::makeArray<std::string>(std::move(out));
}
Array<std::string> Headers::keys() const {
    std::vector<std::string> out;
    for (const auto& [k, v] : entries_) {
        (void)v;
        const std::string name = lowerText(k);
        if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(name);
    }
    return ::cp3::runtime::makeArray<std::string>(std::move(out));
}
Array<std::string> Headers::values() const {
    std::vector<std::string> names;
    std::vector<std::string> values;
    for (const auto& [k, v] : entries_) {
        const std::string name = lowerText(k);
        const auto at = std::find(names.begin(), names.end(), name);
        if (at == names.end()) {
            names.push_back(name);
            values.push_back(v);
        } else {
            values[static_cast<std::size_t>(at - names.begin())] += ", " + v;
        }
    }
    return ::cp3::runtime::makeArray<std::string>(std::move(values));
}

// --- FormData ------------------------------------------------------------------
FormDataValue FormData::valueOf(const Entry& entry) {
    FormDataValue value;
    value.isBlob = entry.isBlob;
    value.text = entry.text;
    value.blob = entry.blob;
    value.filename = entry.filename;
    value.contentType = entry.contentType;
    return value;
}

namespace {
FormData::Entry textEntryOf(const std::string& name, const std::string& text) {
    FormData::Entry entry;
    entry.name = name;
    entry.text = text;
    return entry;
}
FormData::Entry blobEntryOf(const std::string& name, const buffer::Blob& blob,
                            const std::string& filename) {
    FormData::Entry entry;
    entry.name = name;
    entry.isBlob = true;
    entry.blob = blob;
    entry.filename = filename;
    entry.contentType = blob.type();
    return entry;
}
void setEntry(FormData& form, FormData::Entry entry) {
    std::vector<FormData::Entry> next;
    next.reserve(form.entries().size() + 1);
    bool replaced = false;
    for (const auto& existing : form.entries()) {
        if (existing.name == entry.name) {
            if (!replaced) {
                next.push_back(entry);
                replaced = true;
            }
        } else {
            next.push_back(existing);
        }
    }
    if (!replaced) next.push_back(std::move(entry));
    form = FormData();
    for (auto& e : next) form.appendEntry(std::move(e));
}
std::string attrEscape(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == '"') out += "%22";
        else if (c != '\r' && c != '\n') out.push_back(c);
    }
    return out;
}
}  // namespace

void FormData::append(const std::string& name, const std::string& value) const {
    appendEntry(textEntryOf(name, value));
}
void FormData::append(const std::string& name, const buffer::Buffer& value) const {
    appendEntry(textEntryOf(name, value.bytes()));
}
void FormData::append(const std::string& name, const buffer::Blob& value) const {
    appendEntry(blobEntryOf(name, value, "blob"));
}
void FormData::append(const std::string& name, const buffer::File& value) const {
    appendEntry(blobEntryOf(name, buffer::Blob(value.rawBytes(), value.type()),
                            value.name().empty() ? std::string("blob") : value.name()));
}
void FormData::append(const std::string& name, const buffer::Blob& value,
                      const std::string& filename) const {
    appendEntry(blobEntryOf(name, value, filename));
}
void FormData::append(const std::string& name, const buffer::File& value,
                      const std::string& filename) const {
    appendEntry(blobEntryOf(name, buffer::Blob(value.rawBytes(), value.type()), filename));
}
void FormData::append(const std::string& name, const buffer::Buffer& value,
                      const std::string& filename) const {
    appendEntry(blobEntryOf(name, buffer::Blob(value.bytes(), ""), filename));
}
std::string FormData::get(const std::string& name) const {
    for (const auto& e : entries_) {
        if (e.name == name) return e.isBlob ? e.blob.rawBytes() : e.text;
    }
    return {};
}
std::optional<FormDataValue> FormData::getValue(const std::string& name) const {
    for (const auto& e : entries_) {
        if (e.name == name) return valueOf(e);
    }
    return std::nullopt;
}
std::vector<FormDataValue> FormData::getAll(const std::string& name) const {
    std::vector<FormDataValue> out;
    for (const auto& e : entries_) {
        if (e.name == name) out.push_back(valueOf(e));
    }
    return out;
}
bool FormData::has(const std::string& name) const {
    for (const auto& e : entries_) if (e.name == name) return true;
    return false;
}
void FormData::set(const std::string& name, const std::string& value) const {
    setEntry(const_cast<FormData&>(*this), textEntryOf(name, value));
}
void FormData::set(const std::string& name, const buffer::Buffer& value) const {
    setEntry(const_cast<FormData&>(*this), textEntryOf(name, value.bytes()));
}
void FormData::set(const std::string& name, const buffer::Blob& value) const {
    setEntry(const_cast<FormData&>(*this), blobEntryOf(name, value, "blob"));
}
void FormData::set(const std::string& name, const buffer::File& value) const {
    setEntry(const_cast<FormData&>(*this),
             blobEntryOf(name, buffer::Blob(value.rawBytes(), value.type()),
                         value.name().empty() ? std::string("blob") : value.name()));
}
void FormData::set(const std::string& name, const buffer::Blob& value,
                   const std::string& filename) const {
    setEntry(const_cast<FormData&>(*this), blobEntryOf(name, value, filename));
}
void FormData::set(const std::string& name, const buffer::File& value,
                   const std::string& filename) const {
    setEntry(const_cast<FormData&>(*this),
             blobEntryOf(name, buffer::Blob(value.rawBytes(), value.type()), filename));
}
void FormData::set(const std::string& name, const buffer::Buffer& value,
                   const std::string& filename) const {
    setEntry(const_cast<FormData&>(*this),
             blobEntryOf(name, buffer::Blob(value.bytes(), ""), filename));
}
void FormData::remove(const std::string& name) const {
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
        [&](const Entry& e) { return e.name == name; }), entries_.end());
}
Array<std::string> FormData::keys() const {
    std::vector<std::string> out;
    for (const auto& e : entries_) {
        if (std::find(out.begin(), out.end(), e.name) == out.end()) out.push_back(e.name);
    }
    return ::cp3::runtime::makeArray<std::string>(std::move(out));
}
std::vector<FormDataValue> FormData::values() const {
    std::vector<FormDataValue> out;
    out.reserve(entries_.size());
    for (const auto& e : entries_) out.push_back(valueOf(e));
    return out;
}
std::string FormData::encode(const std::string& boundary) const {
    std::string out;
    for (const auto& e : entries_) {
        out += "--" + boundary + "\r\nContent-Disposition: form-data; name=\"" +
               attrEscape(e.name) + "\"";
        if (e.isBlob) {
            std::string contentType = e.contentType;
            if (contentType.empty()) contentType = e.blob.type();
            if (contentType.empty()) contentType = "application/octet-stream";
            out += "; filename=\"" + attrEscape(e.filename.empty() ? std::string("blob") : e.filename) +
                   "\"\r\nContent-Type: " + contentType + "\r\n\r\n" + e.blob.rawBytes() + "\r\n";
        } else {
            out += "\r\n\r\n" + e.text + "\r\n";
        }
    }
    out += "--" + boundary + "--\r\n";
    return out;
}

// --- Request / Response ----------------------------------------------------------
Request::Request(std::string url_) : url(std::move(url_)) {}
Request::Request(std::string url_, RequestInit init)
    : url(std::move(url_)), method(init.method), body(std::move(init.body)),
      hasBody(init.hasBody), form(init.form), signal(init.signal),
      mode(std::move(init.mode)), credentials(std::move(init.credentials)),
      cache(std::move(init.cache)), redirect(std::move(init.redirect)),
      referrer(std::move(init.referrer)), integrity(std::move(init.integrity)),
      keepalive(init.keepalive) {
    if (init.headersObj) headers = *init.headersObj;
    else if (init.headers) headers = Headers(init.headers);
}

Promise<std::string> Request::text() const {
    if (!claimRequestBody(*this)) return Promise<std::string>::reject(Thrown::make(kBodyUsedMessage));
    return Promise<std::string>::resolve(requestBodyBytes(*this));
}
Promise<buffer::Buffer> Request::arrayBuffer() const {
    if (!claimRequestBody(*this)) return Promise<buffer::Buffer>::reject(Thrown::make(kBodyUsedMessage));
    return Promise<buffer::Buffer>::resolve(buffer::from(requestBodyBytes(*this)));
}
Promise<buffer::Buffer> Request::bytes() const { return arrayBuffer(); }
Promise<buffer::Blob> Request::blob() const {
    if (!claimRequestBody(*this)) return Promise<buffer::Blob>::reject(Thrown::make(kBodyUsedMessage));
    return Promise<buffer::Blob>::resolve(
        buffer::Blob(requestBodyBytes(*this), mimeOf(headers.get("content-type"))));
}
Promise<FormData> Request::formData() const {
    if (!claimRequestBody(*this)) return Promise<FormData>::reject(Thrown::make(kBodyUsedMessage));
    if (form) return Promise<FormData>::resolve(*form);
    return Promise<FormData>::resolve(
        parseFormDataBody(requestBodyBytes(*this), headers.get("content-type")));
}
FetchBodyStream Request::bodyStream() const {
    auto state = std::make_shared<detail::FetchBodyState>();
    state->buffer = requestBodyBytes(*this);
    state->complete = true;
    state->donePromise.fulfill();
    return FetchBodyStream(state);
}
Request Request::clone() const {
    Request out = *this;
    out.bodyUsed = false;
    if (form) out.form = std::make_shared<FormData>(*form);
    return out;
}

Response::Response(std::string body_) : body(std::move(body_)) { ok = status >= 200 && status < 300; }
Response::Response(std::string body_, double code, Headers h)
    : status(static_cast<std::uint16_t>(code)), headers(std::move(h)), body(std::move(body_)) {
    ok = status >= 200 && status < 300;
}

Response Response::json(const std::string& serialized, double status, const Headers& headers) {
    Response response(serialized, status, headers);
    if (!response.headers.has("content-type")) {
        response.headers.set("content-type", "application/json");
    }
    return response;
}
Response Response::error() {
    Response response;
    response.status = 0;
    response.ok = false;
    response.type = "error";
    response.body.clear();
    return response;
}
Response Response::redirect(const std::string& url, double status) {
    Response response;
    response.status = static_cast<std::uint16_t>(status);
    response.ok = response.status >= 200 && response.status < 300;
    response.headers.set("location", url);
    return response;
}

Promise<buffer::Blob> Response::blob() const {
    return Promise<buffer::Blob>::resolve(
        buffer::Blob(body, mimeOf(headers.get("content-type"))));
}
Promise<FormData> Response::formData() const {
    return Promise<FormData>::resolve(parseFormDataBody(body, headers.get("content-type")));
}
FetchBodyStream Response::bodyStream() const {
    auto state = std::make_shared<detail::FetchBodyState>();
    state->buffer = body;
    state->complete = true;
    state->donePromise.fulfill();
    return FetchBodyStream(state);
}

// --- fetch entry points ----------------------------------------------------------
FetchInit withFormData(FetchInit init, const FormData& form) {
    init.body = form.encode(kFormBoundary);
    init.hasBody = true;
    init.bodyKind = FetchInit::BodyKind::Form;
    mapSetHeader(init, "content-type",
                 "multipart/form-data; boundary=" + std::string(kFormBoundary));
    return init;
}

Promise<FetchResponse> fetch(const Request& request) {
    FetchInit init;
    init.method = request.method;
    init.body = request.body;
    init.hasBody = request.hasBody;
    init.headers = request.headers.toMap();
    init.signal = request.signal;
    init.form = request.form;
    init.redirect = request.redirect.empty() ? "follow" : request.redirect;
    init.mode = request.mode;
    init.credentials = request.credentials;
    init.cache = request.cache;
    init.referrer = request.referrer;
    init.integrity = request.integrity;
    init.keepalive = request.keepalive;
    return fetch(request.url, init);
}

Promise<FetchResponse> fetch(const std::string& url, const FetchInit& init) {
    FetchInit effective = init;
    if (effective.bodyKind == FetchInit::BodyKind::Stream && effective.duplex != "half") {
        return Promise<FetchResponse>::reject(Thrown::make(
            "std/network: streaming request body requires duplex: \"half\""));
    }
    switch (effective.bodyKind) {
        case FetchInit::BodyKind::Bytes:
            effective.hasBody = true;
            break;
        case FetchInit::BodyKind::BlobBody:
            if (effective.blobBody) {
                // No body copy here: buildRequest sizes Content-Length
                // from blobBody and the transport views its bytes in place
                // (the shared blobBody rides along in the op/chain init).
                effective.hasBody = true;
                if (!mapHasHeader(effective.headers, "content-type") &&
                    !effective.blobBody->type().empty()) {
                    mapSetHeader(effective, "content-type", effective.blobBody->type());
                }
            }
            break;
        case FetchInit::BodyKind::UrlSearch:
            effective.hasBody = true;
            if (!mapHasHeader(effective.headers, "content-type")) {
                mapSetHeader(effective, "content-type",
                             "application/x-www-form-urlencoded");
            }
            break;
        case FetchInit::BodyKind::Stream:
            effective.hasBody = false;
            break;
        default:
            break;
    }
    if (effective.form) {
        effective = withFormData(effective, *effective.form);
        effective.form.reset();
    }
    detail::UrlParts parts;
    const std::string error = detail::parseHttpUrl(url, parts);
    if (!error.empty()) {
        return Promise<FetchResponse>::reject(Thrown::make(error));
    }
    if (effective.signal.aborted()) {
        return Promise<FetchResponse>::reject(
            Thrown::make(detail::abortMessage(effective.signal)));
    }
    const double remaining = effective.signal.timeoutRemainingMs();
    if (remaining >= 0 && (effective.timeoutMs <= 0 || remaining < effective.timeoutMs)) {
        effective.timeoutMs = remaining;
    }
    ensureLoop();

    auto chain = std::make_shared<detail::FetchChain>();
    chain->signal = effective.signal;
    // Move the (already mutated) init into the chain instead of copying it a
    // second time, then hand beginFetch the chain's own copy: it only reads
    // the init synchronously (makeOp copies it into the op), and nothing
    // mutates baseInit during the call.
    chain->baseInit = std::move(effective);
    auto op = detail::beginFetch(parts, chain->baseInit, chain, url);
    chain->currentOp = op;
    return chain->outer;
}

}  // namespace cp3::runtime::network
