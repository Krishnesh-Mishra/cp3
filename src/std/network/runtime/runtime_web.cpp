// =============================================================================
// src/std/network/runtime/runtime_web.cpp - Ledger L web surface.
//
// OWNERSHIP: the std/network family (src/std/network/**). Implements the
// appended cp3/std/network.hpp surface: the static/cors/bodyLimit middleware
// factories and createServerWithConfig. (Headers/FormData/AbortSignal/
// Request/Response/fetch live in runtime_fetch.cpp since the FETCH overhaul.)
// No new backend: static file bytes go through the existing
// HttpResponse::sendFile, fetch through the existing fetch(url, init).
// =============================================================================
#include "cp3/std/network.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace cp3::runtime::network {
namespace {

/// uWS consumes TLS material SYNCHRONOUSLY at context creation and only
/// supports FILE paths (never inline PEM), so cert/key must exist and carry
/// PEM markers - fail closed with a precise message before any socket exists.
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

}  // namespace

// --- Headers / FormData / Request / Response -----------------------------------
// Moved to runtime_fetch.cpp with the FETCH overhaul (the value types now
// share the fetch body-state/readers machinery); only the middleware
// factories and createServerWithConfig remain here.

// --- Middleware factories ------------------------------------------------------
MiddlewareFn makeStaticMiddleware(std::string dir) {
    return [dir = std::move(dir)](HttpRequest& req, HttpResponse& res, Next& next) mutable -> Promise<void> {
        if (req.method != "GET" && req.method != "HEAD") { next(); return Promise<void>::resolve(); }
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::path base = fs::weakly_canonical(fs::path(dir), ec);
        if (ec) { next(); return Promise<void>::resolve(); }
        // `req.path` is absolute (`/hello.txt`): joining it directly would
        // discard `base` (a rooted path replaces the accumulator). Strip the
        // leading slashes so the file resolves under the static directory.
        std::string relText = req.path;
        while (!relText.empty() &&
               (relText.front() == '/' || relText.front() == '\\')) {
            relText.erase(relText.begin());
        }
        fs::path candidate = fs::weakly_canonical(base / fs::path(relText), ec);
        if (ec) { next(); return Promise<void>::resolve(); }
        const std::string b = base.string(), c = candidate.string();
        const bool inside = c == b || (c.size() > b.size() && c.compare(0, b.size(), b) == 0 && (c[b.size()] == '/' || c[b.size()] == '\\'));
        if (!inside || !fs::is_regular_file(candidate, ec)) { next(); return Promise<void>::resolve(); }
        res.sendFile(candidate.string());
        return Promise<void>::resolve();
    };
}

MiddlewareFn makeCorsMiddleware(CorsOptions options) {
    return [options = std::move(options)](HttpRequest& req, HttpResponse& res, Next& next) mutable -> Promise<void> {
        res.header("Access-Control-Allow-Origin", options.origin);
        res.header("Access-Control-Allow-Methods", options.methods);
        if (!options.headers.empty()) res.header("Access-Control-Allow-Headers", options.headers);
        if (options.credentials) res.header("Access-Control-Allow-Credentials", "true");
        if (options.maxAge > 0) res.header("Access-Control-Max-Age", std::to_string(static_cast<long long>(options.maxAge)));
        if (req.method == "OPTIONS") { res.status(204).send(); return Promise<void>::resolve(); }
        next();
        return Promise<void>::resolve();
    };
}

MiddlewareFn makeBodyLimitMiddleware(double limit) {
    return [limit](HttpRequest& req, HttpResponse& res, Next& next) mutable -> Promise<void> {
        if (limit < 0) {
            next();
            return Promise<void>::resolve();
        }
        // Headers-time dispatch: register the accumulation gate (the server
        // refuses chunk-by-chunk in onData with a 413 + body-state error),
        // then await completion for the final size check. The dispatcher
        // waits on this promise, so the handler only runs under the limit.
        req.setBodyLimit(limit);
        return req.bodyDone().then(
            [&req, &res, next, limit]() mutable -> Promise<void> {
                if (static_cast<double>(req.bodySize()) > limit) {
                    res.status(413).text("payload too large");
                    return Promise<void>::resolve();
                }
                next();
                return Promise<void>::resolve();
            },
            [&res](Thrown) -> Promise<void> {
                // The accumulation gate already answered (or the client
                // aborted); a finished response ignores the second write.
                res.status(413).text("payload too large");
                return Promise<void>::resolve();
            });
    };
}

/// The `tls({...})` factory lives in the TLS TU (runtime_tls.cpp) so any
/// program that constructs TLS options (createServer/WebSocketServer with a
/// `tls` key) links exactly the TUs that implement TLS.

HttpServer createServerWithConfig(const CreateServerConfig& config) {
    // Fail closed BEFORE any HttpServer exists: a TLS request must never
    // produce a plaintext server (uWS cannot take inline PEM, only files).
    tls::TlsOptions tlsOptions;
    bool tlsEnabled = false;
    if (config.tls) {
        const tls::TlsOptions& opts = config.tlsOptionsSet ? config.tlsOptions : tls::TlsOptions{};
        if (opts.cert.empty() || opts.key.empty()) {
            throw Thrown::make(
                "[ERR_TLS_INVALID_OPTIONS] createServer({tls}) requires tls.cert and tls.key (PEM file paths)");
        }
        if (!opts.ca.empty()) {
            throw Thrown::make(
                "[ERR_TLS_INVALID_OPTIONS] tls.ca (client-cert mTLS) is not supported in v0.2");
        }
        readTlsPemFile(opts.cert, "cert", "-----BEGIN CERTIFICATE-----");
        readTlsPemFile(opts.key, "key", "PRIVATE KEY-----");
        tlsOptions = opts;
        tlsEnabled = true;
    }
    HttpServer server = config.threads > 0.0 ? HttpServer(config.threads)
                                             : HttpServer();
    // Configured path owns render state via the response-family view dir
    // (set below): the dispatcher must not construct the settings-shim
    // scope, whose default views/engine settings would shadow the fallback.
    server.markConfiguredApp();
    if (tlsEnabled) server.setTlsOptions(tlsOptions);
    if (config.hasBodyLimit) {
        server.use(makeBodyLimitMiddleware(config.bodyLimit));
    }
    if (config.hasCors) {
        server.use(makeCorsMiddleware(config.cors));
    }
    if (config.hasStatic) {
        server.use(makeStaticMiddleware(config.staticDir));
    }
    if (config.trustProxy) {
        server.setTrustProxy(true);
    }
    if (config.hasViews) {
        setwebserverResponseViewDir(config.viewsDir);
    }
    if (config.hasOnError && config.onError) {
        server.onError(config.onError);
    }
    return server;
}

}  // namespace cp3::runtime::network
