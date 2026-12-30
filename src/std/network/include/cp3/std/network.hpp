// =============================================================================
// cp3/std/network.hpp - `std/network` backing surface.
//
// OWNERSHIP: the std/network family (src/std/network/**). The header is the
// generated-code contract, so keep it additive like every cp3/std header, D14.
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT (docs/standard-library/04 §network)
// -----------------------------------------------------------------------------
//   fetch(url, options)            -> http:// only in beta one (TLS off, D70)
//   createServer(...)              -> uWebSockets-backed HTTP server
//   WebSocket / WebSocketServer    -> uSockets/uWS framing, same event loop
//   Named imports only:
//     import { fetch, createServer, WebSocket, WebSocketServer } from "std/network";
//
// Backend: libuv v1.53.0 + uWebSockets v20.80.0 (vendor/third_party/**, D70). The
// implementation TUs live in src/std/network/ and are compiled + linked
// only when a program imports "std/network"
// (src/std/network/native.hpp, D68).
//
// -----------------------------------------------------------------------------
// EVENT-LOOP MODEL
// -----------------------------------------------------------------------------
//   * One libuv loop per thread, created by the network module itself and
//     handed to uWS with `uWS::Loop::get(uvLoop)`, so uSockets borrows it
//     (cleanMe = false) instead of owning it and the runtime's EventLoop stays
//     authoritative: it drives libuv from its idle phase.
//   * A live fetch, a listening server and an open socket each retain the
//     runtime loop, so the program cannot exit while that work is pending -
//     the §14 "pending work" rule, unchanged.
//   * Handlers run on the runtime thread. A handler may be `async`: codegen
//     lowers the arrow to a coroutine lambda (src/std/network/codegen_methods.cpp)
//     and the dispatcher waits for its promise before it continues the chain
//     or answers 404, so `await req.text()` / `await req.json<T>()` are safe.
// =============================================================================
#pragma once

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "cp3/async/promise.hpp"
#include "cp3/core/error.hpp"
#include "cp3/core/runtime.hpp"
#include "cp3/std/buffer.hpp"  // TEMP-REVERT (rename agent pending, restored after WS verification)
#include "cp3/std/collections.hpp"
#include "cp3/std/json.hpp"
#include "cp3/std/network/tls.hpp"

// Forward declarations of the webserver settings family
// (cp3/std/network/webserver/settings.hpp, namespace cp3::runtime::webserver):
// HttpServer forwards its settings/locals/engine surface to one settings
// `webserverApp` shim held in ServerImpl, so `createServer()` apps speak the
// same settings dialect as `webserver()` apps. Complete types arrive with
// that header in generated code that uses the surface (and always in the
// runtime TUs).
namespace cp3::runtime::webserver {
class Locals;
class Settings;
class SettingValue;
class webserverApp;
using ViewEngineFn =
    std::function<std::string(const std::string&, const Locals&)>;
}  // namespace cp3::runtime::webserver

namespace cp3::runtime::network {

class HttpServer;

/// `Map<string, string>` (std/collections): the documented type of the
/// header/params/query fields (docs 04 §network).
using StringMap = collections::Map<std::string, std::string>;

namespace regex_routing {
struct PathSpec;
struct RoutingOptions;
}  // namespace regex_routing

/// Implementation state. Namespace scope (not nested in the public classes) so
/// the private TUs can name it without friendship; generated code never does.
namespace detail {
struct ResponseImpl;
struct ServerImpl;
struct WssImpl;
struct WsImpl;
}  // namespace detail

class Headers;
class FormData;
class AbortSignal;
class AbortController;
class FetchBodyStream;

// =============================================================================
// JSON scalar readers (shared by `res.json<T>()` / `req.json<T>()`)
// =============================================================================
namespace detail {

/// Parses `text` (whitespace around one JSON value allowed) and returns the
/// string / number / boolean it holds. A payload that is not a matching scalar
/// throws a `Thrown` carrying a message, so an `await` rejects like a JS parse
/// error would. Objects, arrays and `null` are out of scope (JSON.parse is a
/// later wave; see cp3/std/json.hpp).
std::string jsonString(const std::string& text);
double jsonNumber(const std::string& text);
bool jsonBool(const std::string& text);

}  // namespace detail

// =============================================================================
// fetch
// =============================================================================
/// `AbortSignal`: a shared-impl handle (copies share one impl, so an
/// `AbortController.abort()` is visible through every copy handed to
/// `fetch`). The default signal never aborts. `aborted()` also flips lazily
/// once a `timeout(ms)` deadline has passed, firing listeners exactly once.
class AbortSignal {
public:
    struct Impl {
        bool aborted = false;
        std::string reason;
        std::vector<std::function<void()>> listeners;
        double timeoutMs = 0;
        std::chrono::steady_clock::time_point deadline{};
        bool hasDeadline = false;
    };

    AbortSignal() : impl_(std::make_shared<Impl>()) {}
    explicit AbortSignal(std::shared_ptr<Impl> impl)
        : impl_(impl ? std::move(impl) : std::make_shared<Impl>()) {}
    // Compat with the pre-overhaul codegen, which wrapped the signal value
    // in a `std::make_shared<AbortSignal>(...)` for FetchInit/RequestInit.
    AbortSignal(std::shared_ptr<AbortSignal> other)
        : impl_(other && other->impl_ ? other->impl_ : std::make_shared<Impl>()) {}

    static AbortSignal timeout(double ms) {
        AbortSignal s;
        s.impl_->timeoutMs = ms;
        s.impl_->deadline =
            std::chrono::steady_clock::now() +
            std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                std::chrono::duration<double, std::milli>(ms));
        s.impl_->hasDeadline = true;
        return s;
    }

    static AbortSignal any(const Array<AbortSignal>& signals) {
        AbortSignal out;
        if (!signals) return out;
        for (const auto& sig : *signals) {
            if (sig.aborted()) {
                out.fireAbort(sig.reason());
                return out;
            }
            std::shared_ptr<Impl> outImpl = out.impl_;
            sig.addEventListener("abort", [outImpl, sig]() {
                if (outImpl->aborted) return;
                outImpl->aborted = true;
                outImpl->reason = sig.reason();
                auto ls = outImpl->listeners;
                outImpl->listeners.clear();
                for (auto& fn : ls) {
                    if (fn) fn();
                }
            });
        }
        return out;
    }

    bool aborted() const {
        if (!impl_) return false;
        if (impl_->aborted) return true;
        if (impl_->hasDeadline && std::chrono::steady_clock::now() >= impl_->deadline) {
            impl_->aborted = true;
            auto ls = impl_->listeners;
            impl_->listeners.clear();
            for (auto& fn : ls) {
                if (fn) fn();
            }
            return true;
        }
        return false;
    }

    std::string reason() const {
        (void)aborted();
        return impl_ ? impl_->reason : std::string();
    }

    void throwIfAborted() const {
        if (aborted()) {
            const std::string r = reason();
            throw Thrown::make("AbortError: " + (r.empty() ? std::string("aborted") : r));
        }
    }

    void addEventListener(const std::string& type, std::function<void()> cb) const {
        if (type != "abort" || !cb || !impl_) return;
        if (aborted()) return;  // the abort event already fired
        impl_->listeners.push_back(std::move(cb));
    }

    void setOnAbort(std::function<void()> cb) const { addEventListener("abort", std::move(cb)); }

    /// Internal (transport + AbortController): flip to aborted once and fire
    /// the registered listeners synchronously.
    void fireAbort(const std::string& reasonText) const {
        if (!impl_ || impl_->aborted) return;
        impl_->aborted = true;
        impl_->reason = reasonText;
        auto ls = impl_->listeners;
        impl_->listeners.clear();
        for (auto& fn : ls) {
            if (fn) fn();
        }
    }

    /// Internal: the timeout carried by `AbortSignal.timeout(ms)` (0 = none).
    double timeoutMs() const { return impl_ ? impl_->timeoutMs : 0.0; }
    bool hasTimeout() const { return impl_ && impl_->hasDeadline; }
    /// Internal: milliseconds until the timeout deadline (-1 when none set).
    double timeoutRemainingMs() const {
        if (!hasTimeout()) return -1.0;
        const double left = std::chrono::duration<double, std::milli>(
                                impl_->deadline - std::chrono::steady_clock::now())
                                .count();
        return left < 0.0 ? 0.0 : left;
    }

    std::shared_ptr<Impl> impl_;  // internal access for the fetch transport
};

/// `AbortController`: owns one signal; `abort(reason?)` flips it and fires
/// its listeners exactly once, which settles any in-flight fetch carrying it.
class AbortController {
public:
    AbortController() = default;
    AbortSignal signal() const { return signal_; }
    void abort(const std::string& reason = "") const { signal_.fireAbort(reason); }

private:
    AbortSignal signal_;
};

namespace detail {

/// Shared body state behind one `FetchResponse` (the transport appends
/// decoded segments here; readers and the body stream consume from it).
/// `mode`: 0 unused, 1 buffered (a reader claimed it), 2 streamed.
struct FetchBodyState {
    FetchBodyState();
    void appendSegment(const std::string& segment);
    // Zero-copy sibling: copies the view's bytes into the buffer (and clone
    // sinks) in the same call, so callers parsing a receive buffer can hand
    // over a view instead of materialising an owning string first. The view
    // must outlive the call only (it is not retained).
    void appendSegment(std::string_view segment);
    void finishComplete();
    void finishError(const std::string& message);

    std::string buffer;
    bool complete = false;
    std::string error;
    int mode = 0;  // 0 unused, 1 buffered, 2 streamed
    std::size_t delivered = 0;
    std::function<void(const std::string&)> onChunk;
    std::function<void(const buffer::Buffer&)> onChunkBuffer;
    std::function<void()> onDone;
    std::function<void(const std::string&)> onError;
    std::function<void(Thrown)> onErrorThrown;
    std::function<void()> cancelTransport;
    std::vector<std::shared_ptr<FetchBodyState>> cloneSinks;
    Promise<void> donePromise;
    bool cancelled = false;
    bool endFired = false;
    bool errorFired = false;
    std::string streamError;  // pending stream-mode error for a late listener
};

/// Claims a buffered reader: the first claim wins, later claims fail.
bool claimFetchBody(FetchBodyState& state);

}  // namespace detail

/// The streaming body handle (`res.body` at the language level): subscribe
/// with `on("data" | "end" | "error", cb)`, or `cancel()` the transfer.
class FetchBodyStream {
public:
    FetchBodyStream() = default;
    explicit FetchBodyStream(std::shared_ptr<detail::FetchBodyState> state)
        : state_(std::move(state)) {}
    void on(const std::string& event, std::function<void(const std::string&)> handler) const;
    void on(const std::string& event, std::function<void(const buffer::Buffer&)> handler) const;
    void on(const std::string& event, std::function<void()> handler) const;
    void on(const std::string& event, std::function<void(Thrown)> handler) const;
    void cancel() const;

private:
    std::shared_ptr<detail::FetchBodyState> state_;
};

/// The `fetch(url, init)` options an object literal can spell today. `method`,
/// `body` and `timeout` are carried. `timeoutMs` of 0 means "no timeout" (JS
/// omits it; a call that never answers keeps the loop alive, exactly like a
/// never-settled timer).
///
/// `headers` is the documented `Map<string, string>` (docs 04 §network); a null
/// handle (the option was omitted) writes no extra lines. buildRequest
/// (runtime_fetch.cpp) writes one `Name: value` line per entry, skipping the
/// framing-owned names (host/content-length/connection).
struct FetchInit {
    std::string method = "GET";
    std::string body;
    bool hasBody = false;
    double timeoutMs = 0.0;
    StringMap headers;
    // Ledger L (appended): `signal: AbortSignal.timeout(ms)` (fetch uses its
    // timeoutMs when no explicit timeout is set, or the smaller of the two)
    // and `body: FormData` (encoded by `withFormData`, see below).
    AbortSignal signal;
    std::shared_ptr<FormData> form;
    // FETCH overhaul (appended; positional constructions keep working):
    // redirect handling, body-kind routing and per-request TLS.
    std::string redirect = "follow";
    std::string duplex;
    std::string mode;
    std::string credentials;
    std::string cache;
    std::string referrer;
    std::string integrity;
    bool keepalive = false;
    enum class BodyKind { None, Text, Bytes, BlobBody, Form, UrlSearch, Stream };
    BodyKind bodyKind = BodyKind::None;
    // Buffer bodies land in the `body` string field (bytes); Blob/File here.
    std::shared_ptr<buffer::Blob> blobBody;
    struct FetchTlsOptions {
        bool rejectUnauthorized = true;
        std::string ca;
        std::string servername;
    };
    FetchTlsOptions tls;
    // Stream attach: codegen supplies a lambda invoking the source handle's
    // on("data", ...) / on("end", ...) / on("error", ...) adapted to these:
    // (data callback, end callback, error callback).
    std::function<void(std::function<void(const std::string&)>, std::function<void()>,
                       std::function<void(const std::string&)>)>
        streamAttach;
};

/// Case-insensitive header collection (Fetch `Headers`). Names are matched
/// case-insensitively; `get` returns "" for a missing name.
class Headers {
public:
    Headers() = default;
    explicit Headers(const StringMap& map);
    explicit Headers(std::vector<std::pair<std::string, std::string>> pairs);
    std::string get(const std::string& name) const;
    bool has(const std::string& name) const;
    void set(const std::string& name, const std::string& value);
    void append(const std::string& name, const std::string& value);
    void remove(const std::string& name);  // JS `delete`
    StringMap toMap() const;
    /// `[name, value]` pairs in order (duplicate names kept).
    Array<std::pair<std::string, std::string>> entries() const;
    /// Every `Set-Cookie` value, uncombined (one entry per cookie).
    Array<std::string> getSetCookie() const;
    /// Header names in first-seen order (duplicates combined).
    Array<std::string> keys() const;
    /// Header values in first-seen order (duplicates combined with ", ").
    Array<std::string> values() const;
    /// Calls `cb(value, name, headers)` for every entry, in order.
    template <class F>
    void forEach(F cb) const {
        for (const auto& [name, value] : entries_) cb(value, name, *this);
    }
    // Compat with the pre-overhaul Map-shaped lowering (`headers->get(...)`,
    // `.size`, `.clear()`): a Headers value answers both spellings.
    const Headers* operator->() const noexcept { return this; }
    std::size_t size() const { return entries_.size(); }
    void clear() { entries_.clear(); }
    /// Internal: assigns the raw pairs (the fetch transport's parseHead).
    void assignEntries(std::vector<std::pair<std::string, std::string>> pairs) {
        entries_ = std::move(pairs);
    }
    const std::vector<std::pair<std::string, std::string>>& rawEntries() const { return entries_; }

private:
    std::vector<std::pair<std::string, std::string>> entries_;
};

/// The `FetchResponse` a resolved `fetch` fulfils with (presented to cp3
/// code as `Response`). The promise settles once the response head arrives;
/// the body keeps streaming into shared state behind it, and the readers
/// wait for that state to complete (or reject when it fails).
class FetchResponse {
public:
    using BodyState = detail::FetchBodyState;

    FetchResponse();
    /// Compat: a fully buffered body presented as a header Map.
    FetchResponse(std::uint16_t statusCode, std::string statusText_,
                  std::string body, StringMap headers_);
    /// Internal: the transport's head-time delivery (shared body state).
    FetchResponse(std::uint16_t statusCode, std::string statusText_,
                  Headers headers_, std::shared_ptr<BodyState> state,
                  std::string url_, bool redirected_)
        : ok(statusCode >= 200 && statusCode < 300),
          status(statusCode),
          statusText(std::move(statusText_)),
          headers(std::move(headers_)),
          url(std::move(url_)),
          redirected(redirected_),
          bodyState_(state ? std::move(state) : std::make_shared<BodyState>()) {}

    /// `res.ok` / `res.status` / `res.statusText`.
    bool ok = false;
    /// The HTTP status code. Held exactly (the semantic width is `u16`); a
    /// TypeScript-mode read widens it to `number` at codegen.
    std::uint16_t status = 0;
    std::string statusText;
    /// `res.headers`: the response header block as a Fetch `Headers` object
    /// (duplicate names preserved; parseHead in runtime_fetch.cpp fills it).
    Headers headers;
    /// `res.url`: the final request URL (after redirects).
    std::string url;
    /// `res.redirected`: whether any redirect was followed.
    bool redirected = false;
    /// `res.type`: "default" for a network response, "error" for Response.error().
    std::string type = "default";

    /// `await res.text()`: waits for the body to complete.
    Promise<std::string> text() const;
    /// `await res.arrayBuffer()`: the buffered bytes as a std/data `Buffer`.
    Promise<buffer::Buffer> arrayBuffer() const;
    /// `await res.bytes()`: same bytes as `arrayBuffer()`.
    Promise<buffer::Buffer> bytes() const;
    /// `await res.blob()`: a Blob typed by the Content-Type header.
    Promise<buffer::Blob> blob() const;
    /// `await res.formData()`: parses multipart or urlencoded bodies.
    Promise<FormData> formData() const;
    /// `res.body` / `res.bodyStream()`: the streaming body handle.
    FetchBodyStream bodyStream() const;
    FetchBodyStream body() const { return bodyStream(); }
    /// `res.clone()`: an independent copy with its own unread body.
    FetchResponse clone() const;
    /// True once a reader (or the body stream) has claimed the body.
    bool bodyUsed() const { return bodyState_ && bodyState_->mode != 0; }

    /// `await res.json<T>()` (defined after `FormData` below).
    ///
    /// T = number | string | boolean parses through the scalar readers
    /// (runtime.cpp). A reified interface T (the `JSON.parse<T>` shapes) takes
    /// the builder overload below: the generated builder validates the body
    /// against T's shape and the promise fulfils with the struct.
    template <class T>
    Promise<T> json() const;
    /// The reified form (`res.json<User>()`).
    template <class T, class F>
    Promise<T> json(F build) const;

    /// Internal: the shared body state (fetch transport use only).
    const std::shared_ptr<BodyState>& bodyState() const { return bodyState_; }

private:
    std::shared_ptr<BodyState> bodyState_;
};

/// `fetch(url, init?)`; rejects when the URL is not `http://`, when DNS/TCP
/// fails, or when `init.timeoutMs` elapses.
Promise<FetchResponse> fetch(const std::string& url, const FetchInit& init = FetchInit());

/// `dns.lookup(hostname)`: resolves with the address (text form) of the
/// first result; rejects when the hostname cannot be resolved. Uses the
/// same libuv resolution the fetch client drives, off the calling thread's
/// loop, never a blocking `getaddrinfo`.
Promise<std::string> dnsResolve(const std::string& host);

/// `dns.lookupAll(hostname)`: resolves with ALL addresses (text forms) of
/// the AF_UNSPEC libuv resolution, deduplicated by address text in resolver
/// order (each entry appears once, at its first-result position; IPv4 and
/// IPv6 families may both be present); rejects when the hostname cannot be
/// resolved or yields no usable address. `dnsResolve` above is unchanged:
/// it still fulfils with the first address only.
Promise<::cp3::runtime::Array<std::string>> dnsResolveAll(const std::string& host);

// =============================================================================
// HTTP server (`createServer`)
// =============================================================================
class Next;

/// Parses a completed request body as `multipart/*` or
/// `application/x-www-form-urlencoded` into `out`. Returns false when the
/// content type is neither (or a multipart boundary is missing). Defined in
/// runtime_server.cpp (the server TU) so server-only programs link it.
namespace detail {
bool parseRequestFormData(const std::string& body,
                          const std::string& contentType, FormData& out);
}  // namespace detail

/// The `req` handed to route handlers and middleware.
class HttpRequest {
public:
    /// `req.method` (upper case, as received) and `req.path` (query string
    /// stripped; the server splits `?` off before dispatch).
    ///
    /// The three Map-shaped request fields (docs 04 §network); the server fills
    /// them in onRequest (runtime_server.cpp) from `req->getQuery()`, the
    /// header block and the matched `:name` route params.
    ///   params: Map<string, string>   route params, e.g. :id
    ///   query:  Map<string, string>   query string, e.g. ?key=value
    ///   headers: Map<string, string>
    ///
    /// STREAMING BODY: dispatch happens at headers time. The request body
    /// streams into a shared `detail::FetchBodyState` (the same state the
    /// fetch client uses, so `req.body` is that `FetchBodyStream`):
    /// `req.body.on("data"|"end"|"error", ...)` consumes chunks as they
    /// arrive, while the buffered readers (`text()`/`json<T>()`/`formData()`)
    /// claim the body (fetch mode rules: a claimed body cannot be streamed
    /// and a streamed body cannot be re-read buffered) and resolve when the
    /// body completes. Handlers that never read the body still work: the
    /// server keeps draining/discarding chunks after dispatch.
    std::string method;
    std::string path;
    StringMap params;
    StringMap query;
    StringMap headers;
    /// `req.cookies` (parsed from the `Cookie` header; empty when none).
    StringMap cookies;
    /// `req.signedCookies` (cookie agent): verified signed cookies; the
    /// codegen lowers the read to webserver::signedCookiesFor(req), so this
    /// field stays empty in the core runtime (parity storage only).
    StringMap signedCookies;
    /// `req.baseUrl` / `req.originalUrl` (router agent): maintained by the
    /// header-only Router's mountMiddleware ("" / full path at the top level).
    std::string baseUrl;
    std::string originalUrl;
    /// `req.ip`: the remote address as text (IPv4/IPv6, as the OS reports).
    std::string ip;
    /// `req.protocol`: the scheme text ("http" or "https"). The server fills
    /// it with the scheme the connection uses; when the server trusts the
    /// proxy (`createServer({ trustProxy: true })`), a non-empty
    /// `x-forwarded-proto` header decides instead.
    std::string protocol = "http";
    /// `req.route`: the matched route pattern string (e.g. "/users/:id"),
    /// set by the dispatcher when a route matches; "" before any match.
    std::string routePath;
    /// The raw query string as received (no leading '?'); the server fills
    /// it so `req.url` can reattach it verbatim.
    std::string queryString;
    /// `req.ips` backing store: the trust-proxy-resolved address chain
    /// (client first, socket peer last), filled by the settings family's
    /// `applyTrustProxy`; empty when no scope ran (then `ips` is `{ip}`).
    std::vector<std::string> proxyAddresses;
    /// The mount prefix of the sub-app whose route is running this handler
    /// (set by sub-app mounting; "" at the top level). `req.app.path()`
    /// reports it.
    std::string mountPath;
    /// `req.app`: the HttpServer handling this request (a value sharing the
    /// server's impl; its `path()` is this request's mount path). Without a
    /// bound server (a hand-built request) a fresh default server answers.
    HttpServer app() const;

    /// `await req.text()`: resolves with the buffered body once the request
    /// body completes (fetch claim rules: the first buffered reader wins;
    /// after the body stream has engaged the reader rejects).
    Promise<std::string> text() const {
        auto state = bodyStateHandle();
        if (!detail::claimFetchBody(*state)) {
            return Promise<std::string>::reject(
                Thrown::make("TypeError: Body is unusable: body already used"));
        }
        return state->donePromise.then([state]() { return state->buffer; });
    }

    /// `await req.json<T>()` for T = number | string | boolean; a reified
    /// interface T takes the builder overload below. Like `text()`, it waits
    /// for the body to complete first.
    template <class T>
    Promise<T> json() const {
        auto state = bodyStateHandle();
        if (!detail::claimFetchBody(*state)) {
            return Promise<T>::reject(
                Thrown::make("TypeError: Body is unusable: body already used"));
        }
        return state->donePromise.then([state]() -> T {
            if constexpr (std::is_same_v<T, std::string>) {
                return detail::jsonString(state->buffer);
            } else if constexpr (std::is_same_v<T, double>) {
                return detail::jsonNumber(state->buffer);
            } else if constexpr (std::is_same_v<T, bool>) {
                return detail::jsonBool(state->buffer);
            } else {
                static_assert(sizeof(T) == 0,
                              "std/network: json<T>() supports number, string and boolean");
            }
        });
    }

    /// The reified form (`req.json<User>()`); see FetchResponse::json(F).
    template <class T, class F>
    Promise<T> json(F build) const {
        auto state = bodyStateHandle();
        if (!detail::claimFetchBody(*state)) {
            return Promise<T>::reject(
                Thrown::make("TypeError: Body is unusable: body already used"));
        }
        return state->donePromise.then([state, build]() -> T {
            return ::cp3::runtime::json::parseRecord(state->buffer, build);
        });
    }

    /// `req.body` / `req.bodyStream()`: the streaming handle over the request
    /// body state (subscribe with `on("data"|"end"|"error", cb)`).
    FetchBodyStream body() const { return FetchBodyStream(bodyStateHandle()); }
    FetchBodyStream bodyStream() const { return body(); }

    /// `await req.formData()`: parses a multipart or urlencoded body (on
    /// demand from the completed body, or the `multipart()` middleware's
    /// cached parse when present). Rejects on an unsupported content type.
    Promise<FormData> formData() const;
    /// `req.file(name)`: the named file part as a std/data `File`
    /// (`lastModified` 0), from the cached parse or a synchronous parse of
    /// an already-completed body; empty when absent or not yet parsed (the
    /// cp3 surface unwraps this optional to a File sentinel — see sema).
    std::optional<buffer::File> file(const std::string& name) const;

    /// Internal: the shared body state (created lazily; a hand-built request
    /// with no server gets an immediately-complete empty body).
    std::shared_ptr<detail::FetchBodyState> bodyStateHandle() const;
    /// Internal: the server installs the streaming body state at headers time.
    void setBodyState(std::shared_ptr<detail::FetchBodyState> state) const {
        bodySlot_.state = std::move(state);
    }
    /// Unframed requests still receive an empty terminal chunk after dispatch.
    void expectEmptyBody() { bodySlot_.empty = BodySlot::Empty::Pending; }
    void finishEmptyBody(bool aborted) {
        bodySlot_.empty = aborted ? BodySlot::Empty::Aborted : BodySlot::Empty::Complete;
        if (auto state = bodySlot_.state) {
            if (aborted) state->finishError("request aborted");
            else state->finishComplete();
        }
    }
    /// Internal: awaits body completion WITHOUT claiming it (the body
    /// parsers' door: they parse the completed buffer, then downstream
    /// readers may still claim it).
    Promise<void> bodyDone() const { return bodyStateHandle()->donePromise; }
    /// Internal: true once the body state completed (or errored).
    bool bodyComplete() const {
        return bodySlot_.state ? bodySlot_.state->complete : bodySlot_.empty == BodySlot::Empty::Complete;
    }
    /// Internal: the body error text ("" when none).
    std::string bodyError() const {
        if (bodySlot_.state) return bodySlot_.state->error;
        return bodySlot_.empty == BodySlot::Empty::Aborted ? "request aborted" : "";
    }
    /// Internal: the buffered body text so far (parsers read it after
    /// `bodyDone()` fulfils; no claim).
    std::string bodyTextSnapshot() const {
        return bodySlot_.state ? bodySlot_.state->buffer : std::string();
    }
    /// Internal: replaces the buffered body (the body parsers store the
    /// canonical parsed JSON back through here after completion).
    void setBody(std::string body) {
        auto state = bodyStateHandle();
        state->buffer = std::move(body);
        if (!state->complete && state->error.empty()) state->finishComplete();
    }
    /// Internal: the parsed-FormData slot (the `multipart()` middleware and
    /// the first `formData()` parse). Defined in runtime_server.cpp.
    void setCachedFormData(FormData form) const;
    bool hasCachedFormData() const;
    FormData cachedFormData() const;
    /// Internal: registers an accumulation limit (`bodyLimit()` middleware /
    /// parsers); the server enforces it chunk-by-chunk in onData. The
    /// tightest limit registered wins.
    void setBodyLimit(double limit) const {
        if (limit < 0) return;
        if (bodyLimit_ < 0 || limit < bodyLimit_) bodyLimit_ = limit;
    }
    double bodyLimit() const { return bodyLimit_; }
    /// Ledger L (appended): buffered body size in bytes (bodyLimit middleware).
    std::size_t bodySize() const {
        return bodySlot_.state ? bodySlot_.state->buffer.size() : 0;
    }
    /// Internal: the server stores the query/header maps before dispatch.
    void setQuery(StringMap map) { query = std::move(map); }
    void setHeaders(StringMap map) { headers = std::move(map); }
    /// Internal: the parsed `Cookie` header and the remote address.
    void setCookies(StringMap map) { cookies = std::move(map); }
    void setRemoteAddress(std::string address) { ip = std::move(address); }
    /// Internal: the scheme text (`req.protocol`); the server resolves the
    /// trust-proxy header before storing it.
    void setProtocol(std::string scheme) { protocol = std::move(scheme); }
    /// Internal: the matched route's `:name` parameters (one Map per match, so
    /// a chain that runs through several routes never sees stale params).
    void setParams(StringMap map) { params = std::move(map); }
    /// Internal: bind the owning server's impl for `app()` (the raw pointer
    /// names the ServerImpl; the type-erased share keeps it alive).
    void setAppImpl(void* impl, std::shared_ptr<void> keepAlive) {
        appImpl_ = impl;
        appKeepAlive_ = std::move(keepAlive);
    }

private:
    struct BodySlot {
        mutable std::shared_ptr<detail::FetchBodyState> state;
        enum class Empty { None, Pending, Complete, Aborted };
        Empty empty = Empty::None;
        BodySlot() = default;
        BodySlot(BodySlot&&) = default;
        BodySlot& operator=(BodySlot&&) = default;
        // A copied request must share the original reader claim and end event.
        BodySlot(const BodySlot& other) { *this = other; }
        BodySlot& operator=(const BodySlot& other) {
            if (other.empty != Empty::None && !other.state) other.materialize();
            state = other.state;
            empty = other.empty;
            return *this;
        }
        void materialize() const;
    };
    BodySlot bodySlot_;
    mutable std::shared_ptr<FormData> formCache_;
    mutable double bodyLimit_ = -1.0;  // accumulation limit; <0 = none
    void* appImpl_ = nullptr;
    std::shared_ptr<void> appKeepAlive_;
};

/// The `res` handed to route handlers. `status`/`header` chain; `text`, `json`,
/// `send`, `write` and `end` are terminal (the first one wins).
struct CompressionOptions;

class HttpResponse {
public:
    HttpResponse();

    /// `res.status(code)`; chainable.
    HttpResponse& status(double code);
    /// `res.header(name, value)`; chainable, applies to the terminal write.
    HttpResponse& header(const std::string& name, const std::string& value);

    /// `res.text(data, status?)`.
    void text(const std::string& data, double status = 0.0);
    /// `res.json(data, status?)`: a scalar payload uses the dedicated
    /// overloads; an array/object literal lowers to the json dynamic value
    /// tree (`networkJsonValueText`, src/std/network/codegen_methods.cpp) and
    /// answers here.
    void json(double data, double status = 0.0);
    template <class T, std::enable_if_t<std::is_integral_v<T> &&
                                        !std::is_same_v<T, bool>, int> = 0>
    void json(T data, double status = 0.0) {
        sendJsonText(std::to_string(data), status);
    }
    void json(const std::string& data, double status = 0.0);
    void json(bool data, double status = 0.0);
    void json(const ::cp3::runtime::json::Value& data, double status = 0.0);
    /// `res.send(status?)`: whatever has been buffered, empty if nothing.
    /// A numeric payload keeps this pinned cp3 meaning (status + empty
    /// body; tests/areas/network/cases/http/http-round-trip.cp3 B12); `res.send(payload)` with a string/Buffer/
    /// object lowers to `sendText`/`sendBytes`/`sendJsonText` instead.
    void send(double status = 0.0);
    /// `res.send(string)`: text/html body (the Express payload arm); mirrors
    /// `text()`'s status handling, with the HTML content type.
    void sendText(const std::string& data, double status = 0.0);
    /// `res.send(Buffer)`: raw bytes as application/octet-stream.
    void sendBytes(const buffer::Buffer& data, double status = 0.0);
    /// `res.send(object|array)` / other scalars: pre-serialized JSON text
    /// answered as application/json (mirrors the `json()` overloads).
    void sendJsonText(const std::string& jsonText, double status = 0.0);
    /// `res.sendStatus(code)`: status `code` with the reason phrase as a
    /// text/plain body (Express semantics).
    void sendStatus(double code);
    /// `res.jsonp(payload, status?)` (codegen serializes the payload):
    /// wraps `jsonText` as `callback(<json>);` with a text/javascript
    /// content type when the bound request's query carries `callback`,
    /// and answers plain JSON otherwise.
    void jsonpText(const std::string& jsonText, double status = 0.0);
    /// `res.statusMessage`: the reason phrase written on the status line
    /// instead of the default for `status` ("" = default). Writable.
    std::string statusMessage;
    /// `res.redirect(url, status?)`: terminal; answers with the `Location`
    /// header and that status (302 by default).
    void redirect(const std::string& url, double status = 0.0);
    /// `res.cookie(name, value, options?)`: appends a `Set-Cookie` header
    /// and returns the response (chainable). `options` is rendered by
    /// codegen into the header value; the runtime just records it.
    HttpResponse& cookie(const std::string& setCookieValue);
    // --- webserver response helpers (webserver/response, paste §1) -------------
    HttpResponse& set(const std::string& name, const std::string& value);
    HttpResponse& set(const std::vector<std::pair<std::string, std::string>>& headers);
    HttpResponse& set(const StringMap& headers);
    HttpResponse& append(const std::string& name, const std::string& value);
    std::string get(const std::string& name) const;
    HttpResponse& type(const std::string& type);
    void format(const std::vector<std::pair<std::string, std::function<void()>>>& formats);
    void render(const std::string& view);
    void render(const std::string& view, const ::cp3::runtime::json::Value& locals);
    void download(const std::string& path, const std::string& filename = "");
    HttpResponse& attach(const std::string& filename);
    HttpResponse& links(const std::vector<std::pair<std::string, std::string>>& links);
    HttpResponse& location(const std::string& url);
    HttpResponse& vary(const std::string& field);
    HttpResponse& vary(const std::vector<std::string>& fields);
    bool headersSent() const;
    void varyImpl(const std::string& field);  // internal helper
    /// `res.sendFile(path)`: terminal; streams the file's bytes with a
    /// content type inferred from the extension; a missing file answers
    /// 404 with a short text body.
    void sendFile(const std::string& path);
    /// `res.write(chunk)`: chunked streaming; `string | Buffer` (docs 04
    /// §network), the Buffer arm writes the raw bytes.
    void write(const std::string& chunk);
    void write(const buffer::Buffer& chunk);
    /// Send pending compressed bytes without ending a streaming response.
    void flush();
    /// `res.end()`: terminates a chunked response.
    void end();

    /// Internal: the server binds the native response for this request.
    void bindNative(void* native, bool ssl = false, bool headRequest = false);
    /// Internal: bind the native response and abort listener for a proven
    /// response-only handler. No request or middleware can inspect its headers.
    void bindReply(void* native, bool ssl, bool headRequest);
    /// Internal: bind the request this response answers (jsonp reads the
    /// `callback` query parameter from it).
    void bindRequest(HttpRequest* request);
    /// Internal: the server registers a once-only finished hook (in-flight
    /// accounting for graceful close); invoked with `aborted=true` when the
    /// connection drops first, else when the terminal write completes.
    void bindAccounting(const std::shared_ptr<detail::ServerImpl>& server, void* socket);
    /// True once a terminal write happened (the chain stops on it).
    bool sent() const;

private:
    friend struct CompressionMiddleware;
    void writeChunk(std::string_view chunk);
    std::shared_ptr<detail::ResponseImpl> impl_;
};

/// The `next` handed to `app.use` middleware: calling it continues the chain.
class Next {
public:
    Next() = default;
    /// Internal: the server binds the continuation.
    explicit Next(std::function<void()> continuation) : cont_(std::move(continuation)) {}
    /// Starts the remaining middleware/route chain and returns a settled
    /// promise so an async middleware may write `await next()`.
    Promise<void> operator()() {
        if (cont_) cont_();
        return Promise<void>::resolve();
    }
    // webserver `next("route")` (middleware/errors agents): skip the current
    // route stack; the stock dispatcher treats it as a plain continuation.
    Promise<void> operator()(const std::string& /*token*/) {
        if (cont_) cont_();
        return Promise<void>::resolve();
    }
    void route() { if (cont_) cont_(); }
    // webserver `next(err)` (errors/middleware agents): thrown so the
    // dispatcher routes it to app.onError()/500 (see limitations).
    Promise<void> operator()(Thrown err) {
        throw err;
    }
    void error(Thrown err) { throw err; }

private:
    std::function<void()> cont_;
};

namespace detail {

/// The uniform internal handler: a route or middleware call that may settle
/// asynchronously. A synchronous callable is wrapped in an already-fulfilled
/// `Promise<void>`, so the dispatcher waits on both forms the same way.
using RouteFn = std::function<Promise<void>(HttpRequest&, HttpResponse&, Next&)>;

/// Invoke one user handler and turn its result into `Promise<void>`.
template <class F, class... Args>
Promise<void> callAsPromise(F& fn, Args&... args) {
    using Result = std::remove_cvref_t<std::invoke_result_t<F&, Args&...>>;
    if constexpr (std::is_void_v<Result>) {
        fn(args...);
        return Promise<void>::resolve();
    } else if constexpr (::cp3::runtime::detail::is_promise_v<Result>) {
        if constexpr (std::is_void_v<typename Result::value_type>) {
            return fn(args...);
        } else {
            // A `Promise<T>` handler is outside the documented
            // `void | Promise<void>` shape; waiting for it is the JS reading.
            return fn(args...).then([](auto&&) {});
        }
    } else {
        (void)fn(args...);
        return Promise<void>::resolve();
    }
}

/// A route handler `(req, res)` as the dispatcher's uniform callable.
template <class F>
RouteFn makeRoute(F fn) {
    return [fn = std::move(fn)](HttpRequest& req, HttpResponse& res,
                                Next&) mutable -> Promise<void> {
        return callAsPromise(fn, req, res);
    };
}

/// A middleware `(req, res, next)` as the dispatcher's uniform callable.
template <class F>
RouteFn makeMiddleware(F fn) {
    return [fn = std::move(fn)](HttpRequest& req, HttpResponse& res,
                                Next& next) mutable -> Promise<void> {
        return callAsPromise(fn, req, res, next);
    };
}

/// webserver routing agent: a handler list (array / variadic handlers).
using HandlerList = std::vector<RouteFn>;
/// Compose a HandlerList into one RouteFn: each handler's Next advances to
/// the following handler; the last handler's Next is the outer continuation.
inline RouteFn composeHandlerList(HandlerList handlers) {
    return [handlers = std::move(handlers)](HttpRequest& req, HttpResponse& res,
                                            Next& outer) mutable -> Promise<void> {
        auto state = std::make_shared<HandlerList>(std::move(handlers));
        auto runFrom = std::make_shared<std::function<Promise<void>(std::size_t)>>();
        *runFrom = [runFrom, state, &req, &res, &outer](std::size_t i) -> Promise<void> {
            if (res.sent()) return Promise<void>::resolve();
            if (i >= state->size()) { outer(); return Promise<void>::resolve(); }
            auto advanced = std::make_shared<bool>(false);
            auto nested = std::make_shared<Promise<void>>(Promise<void>::resolve());
            Next stepNext([runFrom, i, advanced, nested] {
                *advanced = true;
                *nested = (*runFrom)(i + 1);
            });
            Promise<void> promise = (*state)[i](req, res, stepNext);
            if (!promise.settled()) {
                return promise.then(
                    [advanced, nested]() -> Promise<void> {
                        if (*advanced) return *nested;
                        return Promise<void>::resolve();
                    },
                    [](Thrown err) -> Promise<void> { throw err; });
            }
            if (promise.rejected()) throw promise.reason();
            if (*advanced) return *nested;
            return Promise<void>::resolve();
        };
        return (*runFrom)(0);
    };
}

/// `app.param(name, fn)`: (req, res, next, value) callback.
using ParamFn = std::function<Promise<void>(HttpRequest&, HttpResponse&, Next&, std::string)>;

/// Ledger L: an error handler `(err, req, res)` as the dispatcher's uniform
/// callable, for `server.onError(...)`.
using ErrorFn = std::function<Promise<void>(Thrown, HttpRequest&, HttpResponse&)>;
template <class F>
ErrorFn makeErrorHandler(F fn) {
    return [fn = std::move(fn)](Thrown err, HttpRequest& req,
                                HttpResponse& res) mutable -> Promise<void> {
        // Errors agent: a 4-arg `(err, req, res, next)` handler is accepted;
        // its next is a no-op continuation (the error chain already ended).
        if constexpr (std::is_invocable_v<F&, Thrown, HttpRequest&, HttpResponse&, Next&>) {
            Next next;
            return callAsPromise(fn, err, req, res, next);
        } else {
            return callAsPromise(fn, err, req, res);
        }
    };
}

// Route-pattern matching shared by the server dispatcher
// (runtime_server_dispatch.cpp) and the inline Router below. Segment forms:
// literals, `:name`, `:name?` (optional; may be absent, backtracking), 
// `:name(regex)` (segment must fully match the regex subset below),
// `*name` / `*` wildcards (a trailing one swallows the remainder).
// `strict` keeps a trailing slash significant; otherwise one trailing empty
// segment is dropped (webserver's default). Literal comparison honors
// `caseSensitive`.

/// Anchored full-match for the segment-regex subset: literals, `.`, classes
/// `[...]` (ranges, negation, `\d\w\s\D\W\S` inside/outside), escapes,
/// groups `(...)` / `(?:...)`, alternation `|`, quantifiers `* + ? {n}
/// {n,} {n,m}` (greedy, backtracking). Bounded work; invalid patterns fail.
inline bool segmentRegexMatches(const std::string& pattern,
                                const std::string& text) {
    struct Node {
        enum Kind { Char, Any, Class, Group } kind = Char;
        char ch = 0;
        bool negated = false;
        std::vector<std::pair<unsigned char, unsigned char>> ranges;
        bool clsDigit = false, clsWord = false, clsSpace = false;
        std::vector<std::vector<Node>> alts;  // Group alternatives
        int lo = 1, hi = 1;                    // -1 hi = unbounded
    };
    struct Parser {
        const std::string& p;
        std::size_t i = 0;
        bool ok = true;
        std::vector<std::vector<Node>> parseAlts(bool inGroup) {
            std::vector<std::vector<Node>> alts;
            std::vector<Node> seq;
            auto flushAlt = [&]() {
                if (!seq.empty() || alts.empty()) alts.push_back(std::move(seq));
                seq.clear();
            };
            while (i < p.size() && ok) {
                char c = p[i];
                if (c == '|') { ++i; flushAlt(); continue; }
                if (c == ')') { if (inGroup) break; ok = false; break; }
                Node atom;
                if (c == '(') {
                    ++i;
                    if (i + 1 < p.size() && p[i] == '?' && p[i + 1] == ':') i += 2;
                    atom.kind = Node::Group;
                    atom.alts = parseAlts(true);
                    if (i < p.size() && p[i] == ')') ++i; else ok = false;
                } else if (c == '.') { ++i; atom.kind = Node::Any; }
                else if (c == '[') {
                    ++i; atom.kind = Node::Class;
                    if (i < p.size() && p[i] == '^') { atom.negated = true; ++i; }
                    bool first = true;
                    while (i < p.size() && (p[i] != ']' || first) && ok) {
                        first = false;
                        unsigned char lo = 0;
                        auto readChar = [&]() -> bool {
                            if (i >= p.size()) return false;
                            if (p[i] == '\\' && i + 1 < p.size()) {
                                char e = p[i + 1];
                                if (e == 'd' || e == 'w' || e == 's' ||
                                    e == 'D' || e == 'W' || e == 'S') {
                                    if (e == 'd' || e == 'D') atom.clsDigit = true;
                                    if (e == 'w' || e == 'W') atom.clsWord = true;
                                    if (e == 's' || e == 'S') atom.clsSpace = true;
                                    if (e == 'D' || e == 'W' || e == 'S')
                                        atom.negated = !atom.negated;
                                    i += 2;
                                    return false;  // class marker, no range end
                                }
                                lo = static_cast<unsigned char>(p[i + 1]);
                                i += 2;
                                return true;
                            }
                            lo = static_cast<unsigned char>(p[i]);
                            ++i;
                            return true;
                        };
                        if (!readChar()) continue;
                        if (i + 1 < p.size() && p[i] == '-' && p[i + 1] != ']') {
                            ++i;
                            unsigned char hi = lo;
                            // read hi (escapes allowed)
                            if (i < p.size() && p[i] == '\\' && i + 1 < p.size()) {
                                hi = static_cast<unsigned char>(p[i + 1]);
                                i += 2;
                            } else if (i < p.size()) {
                                hi = static_cast<unsigned char>(p[i]);
                                ++i;
                            }
                            atom.ranges.emplace_back(lo, hi);
                        } else {
                            atom.ranges.emplace_back(lo, lo);
                        }
                    }
                    if (i < p.size() && p[i] == ']') ++i; else ok = false;
                } else if (c == '\\') {
                    if (i + 1 >= p.size()) { ok = false; break; }
                    char e = p[i + 1];
                    i += 2;
                    if (e == 'd' || e == 'w' || e == 's' || e == 'D' ||
                        e == 'W' || e == 'S') {
                        atom.kind = Node::Class;
                        if (e == 'd' || e == 'D') atom.clsDigit = true;
                        if (e == 'w' || e == 'W') atom.clsWord = true;
                        if (e == 's' || e == 'S') atom.clsSpace = true;
                        if (e == 'D' || e == 'W' || e == 'S') atom.negated = true;
                    } else { atom.kind = Node::Char; atom.ch = e; }
                } else { ++i; atom.kind = Node::Char; atom.ch = c; }
                // quantifier
                if (i < p.size()) {
                    char q = p[i];
                    if (q == '*') { atom.lo = 0; atom.hi = -1; ++i; }
                    else if (q == '+') { atom.lo = 1; atom.hi = -1; ++i; }
                    else if (q == '?') { atom.lo = 0; atom.hi = 1; ++i; }
                    else if (q == '{') {
                        std::size_t j = i + 1;
                        int lo = 0; bool anyLo = false;
                        while (j < p.size() && p[j] >= '0' && p[j] <= '9') {
                            lo = lo * 10 + (p[j] - '0'); ++j; anyLo = true;
                        }
                        int hi = lo;
                        if (j < p.size() && p[j] == ',') {
                            ++j; hi = -1; int h = 0; bool anyHi = false;
                            while (j < p.size() && p[j] >= '0' && p[j] <= '9') {
                                h = h * 10 + (p[j] - '0'); ++j; anyHi = true;
                            }
                            if (anyHi) hi = h;
                        }
                        if (anyLo && j < p.size() && p[j] == '}') {
                            atom.lo = lo; atom.hi = hi; i = j + 1;
                        }
                    }
                    if (i < p.size() && p[i] == '?') ++i;  // lazy marker: same result set
                }
                seq.push_back(std::move(atom));
            }
            flushAlt();
            return alts;
        }
    };
    if (pattern.empty() || pattern.size() > 512 || text.size() > 4096)
        return false;
    Parser parser{pattern};
    const std::vector<std::vector<Node>> alts = parser.parseAlts(false);
    if (!parser.ok) return false;
    int budget = 200000;
    // Match `seq` from node index `ni` at text pos `ti`; `cont(pos)` decides
    // acceptance of the remainder. Returns true on first success.
    std::function<bool(const std::vector<Node>&, std::size_t, std::size_t,
                       const std::function<bool(std::size_t)>&)> matchSeq;
    std::function<bool(const Node&, std::size_t, std::size_t,
                       const std::function<bool(std::size_t)>&)> matchAtom;
    matchAtom = [&](const Node& node, std::size_t ti, std::size_t count,
                    const std::function<bool(std::size_t)>& cont) -> bool {
        if (--budget < 0) return false;
        auto oneStep = [&](std::size_t pos, bool& consumed) -> bool {
            consumed = false;
            if (pos >= text.size()) return false;
            unsigned char c = static_cast<unsigned char>(text[pos]);
            bool m = false;
            switch (node.kind) {
                case Node::Char: m = c == static_cast<unsigned char>(node.ch); break;
                case Node::Any: m = true; break;
                case Node::Class: {
                    auto inSet = [&](bool flag) {
                        return flag && ((c >= '0' && c <= '9') ||
                                        (c >= 'a' && c <= 'z') ||
                                        (c >= 'A' && c <= 'Z') || c == '_');
                    };
                    bool digit = c >= '0' && c <= '9';
                    bool word = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                digit || c == '_';
                    bool space = c == ' ' || c == '\t' || c == '\n' || c == '\r';
                    m = (node.clsDigit && digit) || (node.clsWord && word) ||
                        (node.clsSpace && space);
                    (void)inSet;
                    for (auto [lo, hi] : node.ranges)
                        if (c >= lo && c <= hi) m = true;
                    if (node.negated) m = !m;
                    break;
                }
                case Node::Group: m = false; break;  // handled below
            }
            if (m) consumed = true;
            return m;
        };
        if (node.kind == Node::Group) {
            // Try every repetition count, longest first when unbounded.
            std::vector<std::size_t> ends;
            std::function<bool(std::size_t, int)> collect =
                [&](std::size_t pos, int depth) -> bool {
                if (static_cast<int>(ends.size()) > 64) return false;
                for (const auto& alt : node.alts) {
                    matchSeq(alt, 0, pos, [&](std::size_t endPos) {
                        if (endPos == pos) return false;  // empty iteration
                        ends.push_back(endPos);
                        return true;
                    });
                }
                (void)depth;
                return true;
            };
            collect(ti, 0);
            // collect() above only gathered one-step ends; expand repeats.
            std::vector<std::size_t> allEnds;
            std::function<void(std::size_t, int)> expand =
                [&](std::size_t pos, int depth) {
                if (depth >= node.lo) allEnds.push_back(pos);
                if (node.hi >= 0 && depth >= node.hi) return;
                if (allEnds.size() > 4096) return;
                std::vector<std::size_t> next;
                for (const auto& alt : node.alts) {
                    matchSeq(alt, 0, pos, [&](std::size_t endPos) {
                        if (endPos != pos) next.push_back(endPos);
                        return false;  // gather all ends of this alt
                    });
                }
                for (std::size_t np : next) expand(np, depth + 1);
            };
            expand(ti, 0);
            std::sort(allEnds.begin(), allEnds.end(), std::greater<std::size_t>());
            allEnds.erase(std::unique(allEnds.begin(), allEnds.end()), allEnds.end());
            for (std::size_t endPos : allEnds)
                if (cont(endPos)) return true;
            return false;
        }
        // Greedy: consume as many as possible (up to hi), then backtrack.
        std::size_t pos = ti;
        int maxRep = node.hi < 0 ? static_cast<int>(text.size() - ti) : node.hi;
        std::vector<std::size_t> positions{ti};
        for (int r = 0; r < maxRep; ++r) {
            bool consumed = false;
            if (!oneStep(pos, consumed) || !consumed) break;
            ++pos;
            positions.push_back(pos);
        }
        for (int r = static_cast<int>(positions.size()) - 1; r >= node.lo; --r) {
            if (cont(positions[static_cast<std::size_t>(r)])) return true;
            if (--budget < 0) return false;
        }
        (void)count;
        return false;
    };
    matchSeq = [&](const std::vector<Node>& seq, std::size_t ni, std::size_t ti,
                   const std::function<bool(std::size_t)>& cont) -> bool {
        if (--budget < 0) return false;
        if (ni >= seq.size()) return cont(ti);
        return matchAtom(seq[ni], ti, 0, [&](std::size_t nextPos) {
            return matchSeq(seq, ni + 1, nextPos, cont);
        });
    };
    for (const auto& alt : alts) {
        if (matchSeq(alt, 0, 0, [&](std::size_t endPos) {
                return endPos == text.size();
            }))
            return true;
    }
    return false;
}

inline std::vector<std::string> splitPatternSegments(const std::string& s) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    for (;;) {
        const std::size_t slash = s.find('/', start);
        if (slash == std::string::npos) {
            parts.push_back(s.substr(start));
            break;
        }
        parts.push_back(s.substr(start, slash - start));
        start = slash + 1;
    }
    return parts;
}

/// Recursive segment matcher (see the segment-forms note above). Captures
/// append in pattern order; on failure `caps` may hold partial entries (the
/// caller discards them when this returns false).
inline bool matchRoutePatternRec(const std::vector<std::string>& pSegs,
                                 std::size_t pi,
                                 const std::vector<std::string>& sSegs,
                                 std::size_t si, bool caseSensitive,
                                 std::vector<std::pair<std::string, std::string>>& caps);

inline bool matchRoutePattern(const std::string& pattern,
                              const std::string& path, bool strict,
                              bool caseSensitive,
                              std::vector<std::pair<std::string, std::string>>& caps) {
    if (pattern == "*" || pattern == "/*") return true;
    // Only segment-leading ':' and '*' introduce captures. Strict literal
    // routes can compare the original strings, including trailing slashes.
    if (strict && caseSensitive && !pattern.starts_with(':') &&
        !pattern.starts_with('*') && pattern.find("/:") == std::string::npos &&
        pattern.find("/*") == std::string::npos) {
        return pattern == path;
    }
    auto pSegs = splitPatternSegments(pattern);
    auto sSegs = splitPatternSegments(path);
    if (!strict && pSegs.size() > 2 && pSegs.back().empty()) pSegs.pop_back();
    if (!strict && sSegs.size() > 2 && sSegs.back().empty()) sSegs.pop_back();
    return matchRoutePatternRec(pSegs, 0, sSegs, 0, caseSensitive, caps);
}

inline bool matchRoutePatternRec(const std::vector<std::string>& pSegs,
                                 std::size_t pi,
                                 const std::vector<std::string>& sSegs,
                                 std::size_t si, bool caseSensitive,
                                 std::vector<std::pair<std::string, std::string>>& caps) {
    if (pi >= pSegs.size()) return si >= sSegs.size();
    const std::string& seg = pSegs[pi];
    const bool last = pi + 1 == pSegs.size();
    auto literalEq = [&](const std::string& a, const std::string& b) {
        if (caseSensitive) return a == b;
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i) {
            char x = a[i], y = b[i];
            if (x >= 'A' && x <= 'Z') x = static_cast<char>(x - 'A' + 'a');
            if (y >= 'A' && y <= 'Z') y = static_cast<char>(y - 'A' + 'a');
            if (x != y) return false;
        }
        return true;
    };
    // Wildcard: `*` or `*name`.
    if (!seg.empty() && seg.front() == '*') {
        const std::string name = seg.size() > 1 ? seg.substr(1) : std::string("*");
        if (last) {
            if (si >= sSegs.size()) return false;
            std::string rest = sSegs[si];
            for (std::size_t k = si + 1; k < sSegs.size(); ++k) {
                rest += "/";
                rest += sSegs[k];
            }
            caps.emplace_back(name, rest);
            return true;
        }
        if (si >= sSegs.size()) return false;
        caps.emplace_back(name, sSegs[si]);
        return matchRoutePatternRec(pSegs, pi + 1, sSegs, si + 1, caseSensitive, caps);
    }
    // Parameter: `:name`, `:name?`, `:name(regex)`, `:name(regex)?`.
    if (!seg.empty() && seg.front() == ':') {
        std::string rest = seg.substr(1);
        std::string regex;
        bool optional = false;
        const std::size_t open = rest.find('(');
        std::string name;
        if (open != std::string::npos && !rest.empty() && rest.back() == ')') {
            name = rest.substr(0, open);
            regex = rest.substr(open + 1, rest.size() - open - 2);
        } else {
            name = rest;
            if (!name.empty() && name.back() == '?') {
                optional = true;
                name.pop_back();
            }
        }
        if (si < sSegs.size() &&
            (regex.empty() || segmentRegexMatches(regex, sSegs[si]))) {
            caps.emplace_back(name, sSegs[si]);
            if (matchRoutePatternRec(pSegs, pi + 1, sSegs, si + 1, caseSensitive, caps))
                return true;
            caps.pop_back();
            if (!optional) return false;
            // Optional and consuming failed: fall through to the absent arm.
            return matchRoutePatternRec(pSegs, pi + 1, sSegs, si, caseSensitive, caps);
        }
        if (optional)
            return matchRoutePatternRec(pSegs, pi + 1, sSegs, si, caseSensitive, caps);
        return false;
    }
    if (si >= sSegs.size()) return false;
    if (!literalEq(seg, sSegs[si])) return false;
    return matchRoutePatternRec(pSegs, pi + 1, sSegs, si + 1, caseSensitive, caps);
}

}  // namespace detail

/// `createServer()`. Routes and middleware run in registration order (webserver
/// semantics): a handler stops the chain by responding, `next()` continues it,
/// and a chain that ends without a response answers 404. A handler may be
/// `async`; the dispatcher waits for its promise before it continues the chain
/// or decides the 404.
class HttpServer;

/// webserver routing agent: `app.route(path).get(h).post(h)` chain. Defined
/// here (not via runtime_routing.hpp) so generated code needs only
/// network.hpp; verbs register directly on the owning HttpServer.
class HttpRouteChain {
public:
    HttpRouteChain(const HttpServer* server, std::string path)
        : server_(server), path_(std::move(path)) {}
    template <class F> HttpRouteChain& get(F h) { return add("GET", std::move(h)); }
    template <class F> HttpRouteChain& post(F h) { return add("POST", std::move(h)); }
    template <class F> HttpRouteChain& put(F h) { return add("PUT", std::move(h)); }
    template <class F> HttpRouteChain& del(F h) { return add("DELETE", std::move(h)); }
    template <class F> HttpRouteChain& patch(F h) { return add("PATCH", std::move(h)); }
    template <class F> HttpRouteChain& head(F h) { return add("HEAD", std::move(h)); }
    template <class F> HttpRouteChain& options(F h) { return add("OPTIONS", std::move(h)); }
    template <class F> HttpRouteChain& all(F h) { return add("*", std::move(h)); }
    HttpRouteChain& get(detail::HandlerList hs) { return addList("GET", std::move(hs)); }
    HttpRouteChain& post(detail::HandlerList hs) { return addList("POST", std::move(hs)); }
    HttpRouteChain& put(detail::HandlerList hs) { return addList("PUT", std::move(hs)); }
    HttpRouteChain& del(detail::HandlerList hs) { return addList("DELETE", std::move(hs)); }
    HttpRouteChain& patch(detail::HandlerList hs) { return addList("PATCH", std::move(hs)); }
    HttpRouteChain& head(detail::HandlerList hs) { return addList("HEAD", std::move(hs)); }
    HttpRouteChain& options(detail::HandlerList hs) { return addList("OPTIONS", std::move(hs)); }
    HttpRouteChain& all(detail::HandlerList hs) { return addList("*", std::move(hs)); }
private:
    template <class F>
    HttpRouteChain& add(const char* method, F handler);
    HttpRouteChain& addList(const char* method, detail::HandlerList hs);
    const HttpServer* server_;
    std::string path_;
    friend class HttpServer;
};

class HttpServer {
public:
    using RouteHandler = std::function<void(HttpRequest&, HttpResponse&)>;
    using Middleware = std::function<Promise<void>(HttpRequest&, HttpResponse&, Next)>;

    HttpServer();
    /// D79: `createServer({ threads: n })`. An integer n >= 1 starts n event
    /// loops, one per OS thread, each with its own uWS app instance and its own
    /// module-state copies (thread_local). `n == 1` is exactly the no-arg
    /// single-loop server; an invalid runtime value (0, negative, fractional,
    /// NaN) throws a `Thrown`. The no-argument construction path is unchanged.
    explicit HttpServer(double threads);

    /// Route registration accepts a sync handler (`void`) or an async one
    /// (`Promise<void>`); `detail::makeRoute` makes the return uniform.
    template <class F>
    void get(const std::string& path, F handler) const {
        addRouteImpl("GET", path, detail::makeRoute(std::move(handler)), false);
    }
    template <class F>
    void post(const std::string& path, F handler) const {
        addRouteImpl("POST", path, detail::makeRoute(std::move(handler)), false);
    }
    template <class F>
    void put(const std::string& path, F handler) const {
        addRouteImpl("PUT", path, detail::makeRoute(std::move(handler)), false);
    }
    /// `app.delete(...)`; codegen maps the cp3 `delete` onto this `del` member
    /// (`delete` is a C++ keyword). The docs' beta-one list is the four verbs
    /// get/post/put/delete; patch/head/options/any exist because the sema table
    /// already names them and a route that lowers must have a real member.
    template <class F>
    void del(const std::string& path, F handler) const {
        addRouteImpl("DELETE", path, detail::makeRoute(std::move(handler)), false);
    }
    template <class F>
    void patch(const std::string& path, F handler) const {
        addRouteImpl("PATCH", path, detail::makeRoute(std::move(handler)), false);
    }
    template <class F>
    void head(const std::string& path, F handler) const {
        addRouteImpl("HEAD", path, detail::makeRoute(std::move(handler)), false);
    }
    template <class F>
    void options(const std::string& path, F handler) const {
        addRouteImpl("OPTIONS", path, detail::makeRoute(std::move(handler)), false);
    }
    /// `app.any(path, handler)`: every method (the wildcard method row).
    template <class F>
    void any(const std::string& path, F handler) const {
        addRouteImpl("*", path, detail::makeRoute(std::move(handler)), false);
    }
    /// webserver `app.all(path, handler)` (routing agent): alias of any().
    template <class F>
    void all(const std::string& path, F handler) const { any(path, std::move(handler)); }
    // HandlerList (array / variadic) verb overloads (routing agent).
    void get(const std::string& path, detail::HandlerList hs) const { addRouteImpl("GET", path, detail::composeHandlerList(std::move(hs))); }
    void post(const std::string& path, detail::HandlerList hs) const { addRouteImpl("POST", path, detail::composeHandlerList(std::move(hs))); }
    void put(const std::string& path, detail::HandlerList hs) const { addRouteImpl("PUT", path, detail::composeHandlerList(std::move(hs))); }
    void del(const std::string& path, detail::HandlerList hs) const { addRouteImpl("DELETE", path, detail::composeHandlerList(std::move(hs))); }
    void patch(const std::string& path, detail::HandlerList hs) const { addRouteImpl("PATCH", path, detail::composeHandlerList(std::move(hs))); }
    void head(const std::string& path, detail::HandlerList hs) const { addRouteImpl("HEAD", path, detail::composeHandlerList(std::move(hs))); }
    void options(const std::string& path, detail::HandlerList hs) const { addRouteImpl("OPTIONS", path, detail::composeHandlerList(std::move(hs))); }
    void all(const std::string& path, detail::HandlerList hs) const { addRouteImpl("*", path, detail::composeHandlerList(std::move(hs))); }
    /// webserver `app.route(path)` (routing agent).
    HttpRouteChain route(const std::string& path) const { return HttpRouteChain(this, path); }
    /// webserver `app.param(name, fn)` (routing/router agents): stored on
    /// ServerImpl, run by the dispatcher before matching route handlers.
    template <class F>
    void param(const std::string& name, F handler) const {
        addParamImpl(name, [fn = std::move(handler)](HttpRequest& req, HttpResponse& res, Next& next, const std::string& value) mutable -> Promise<void> {
            using Result = std::remove_cvref_t<std::invoke_result_t<F&, HttpRequest&, HttpResponse&, Next&, const std::string&>>;
            if constexpr (std::is_void_v<Result>) { fn(req, res, next, value); return Promise<void>::resolve(); }
            else if constexpr (::cp3::runtime::detail::is_promise_v<Result>) { return fn(req, res, next, value); }
            else { (void)fn(req, res, next, value); return Promise<void>::resolve(); }
        });
    }
    /// Regex-routing agent: app settings ("case sensitive routing" /
    /// "strict routing" and any other key, stored verbatim).
    void setRoutingSetting(const std::string& key, bool value) const;
    bool getRoutingSetting(const std::string& key) const;
    /// Middleware agent: `app.use("/api", mw)` mount form.
    template <class F>
    void use(const std::string& mount, F middleware) const {
        detail::RouteFn inner = detail::makeMiddleware(std::move(middleware));
        addMiddlewareImpl([mount, inner](HttpRequest& req, HttpResponse& res, Next& next) mutable -> Promise<void> {
            if (mount.empty() || mount == "*" || mount == "/") return inner(req, res, next);
            const std::string& p = req.path;
            if (p != mount && p.rfind(mount + "/", 0) != 0) { next(); return Promise<void>::resolve(); }
            std::string saved = p;
            std::string savedBase = req.baseUrl;
            if (req.originalUrl.empty()) req.originalUrl = saved;
            req.baseUrl = savedBase + mount;
            req.path = p.size() <= mount.size() ? std::string("/") : p.substr(mount.size());
            const auto restore = [saved = std::move(saved), savedBase = std::move(savedBase), &req] {
                req.path = saved;
                req.baseUrl = savedBase;
            };
            auto continuation = std::make_shared<Next>([restore, next]() mutable {
                restore();
                next();
            });
            try {
                auto result = inner(req, res, *continuation);
                if (result.settled()) {
                    restore();
                    return result;
                }
                return result.then(
                    [restore, continuation]() { restore(); },
                    [restore, continuation](Thrown e) { restore(); throw e; });
            } catch (...) {
                restore();
                throw;
            }
        });
    }
    template <class F>
    void use(F middleware) const {
        addMiddlewareImpl(detail::makeMiddleware(std::move(middleware)));
    }
    /// webserver error middleware `app.use((err, req, res, next) => ...)`
    /// (errors/middleware agents): codegen lowers a 4-arg `use` handler to
    /// `onError` (the stock dispatcher has a single error-handler slot).
    template <class F>
    void useError(F handler) const {
        setErrorHandlerImpl(detail::makeErrorHandler(std::move(handler)));
    }
    /// Ledger L: `app.onError((err, req, res) => ...)`; invoked by the
    /// dispatcher when a handler throws/rejects and no response was sent yet.
    /// Without it the dispatcher answers 500 as before.
    template <class F>
    void onError(F handler) const {
        setErrorHandlerImpl(detail::makeErrorHandler(std::move(handler)));
    }
    /// `app.listen(port, callback?)`; the callback runs once the port is bound.
    void listen(double port, std::function<void()> callback = {}) const;
    /// `app.listen(port, host, callback?)`: binds `host` (the uWS host
    /// overload); port 0 binds an ephemeral port (see `addressPort()`).
    void listen(double port, const std::string& host,
                std::function<void()> callback = {}) const;
    /// `app.listen(port, host, backlog, callback?)`: the backlog is accepted
    /// for Express parity; the vendored uWS listen API has no backlog knob,
    /// so it does not change the kernel queue (documented deviation).
    void listen(double port, const std::string& host, double backlog,
                std::function<void()> callback = {}) const;
    /// `app.addressPort()`: the bound port (meaningful after a successful
    /// listen, including port 0); 0 before listen / on failure.
    double addressPort() const;
    /// `app.on("listening", cb)` / `app.on("error", cb)`: fired from the
    /// listen completion (success / bind failure with the error text).
    /// Without an error handler a bind failure keeps throwing, as before.
    void on(const std::string& event, std::function<void()> handler) const;
    void on(const std::string& event,
            std::function<void(const std::string&)> handler) const;
    /// `app.path()`: this app's mount path ("/" at the top level; the mount
    /// prefix for a mounted sub-app).
    std::string path() const { return mountpath; }
    /// The mount prefix this app was mounted at ("/" at the top level).
    mutable std::string mountpath = "/";
    /// Sub-app mounting: copies `sub`'s currently registered routes into
    /// this server with `prefix` prepended (mount-time snapshot; routes
    /// registered on `sub` afterwards are not picked up). `sub.mountpath`
    /// is set to `prefix`.
    void use(const std::string& prefix, const HttpServer& sub) const;
    void use(const HttpServer& sub) const { use("/", sub); }
    void mount(const std::string& prefix, const HttpServer& sub) const {
        use(prefix, sub);
    }
    /// `app.close()`: graceful close — stops accepting (the listen socket
    /// closes first), drains in-flight requests, then closes the rest. With
    /// no callback it drains silently; a second `close()` while draining
    /// force-closes immediately.
    void close() const;
    /// `app.close(callback)`: like `close()`, invoking `callback` once the
    /// drain finished (listener closed and no request in flight).
    void close(std::function<void()> callback) const;
    /// `app.closeIdleConnections()`: closes tracked keep-alive sockets with
    /// no in-flight request (best effort; see runtime_server.cpp).
    void closeIdleConnections() const;
    // --- settings unification (webserver settings family) -------------------
    // These forward to the per-server settings `webserverApp` shim in
    // ServerImpl, so a `createServer()` app answers the same settings surface
    // as a `webserver()` app (whose calls codegen routes here via `server()`).
    /// `app.locals` bag (settings family).
    ::cp3::runtime::webserver::Locals& settingsLocals() const;
    /// `app.settings` table (settings family).
    const ::cp3::runtime::webserver::Settings& settingsTable() const;
    /// `app.set(name, value)` (settings family; the routing keys
    /// "case sensitive routing"/"strict routing" also drive the dispatcher).
    HttpServer& setSetting(
        const std::string& name,
        ::cp3::runtime::webserver::SettingValue value) const;
    /// `app.get(name)` one-argument read (settings family).
    ::cp3::runtime::webserver::SettingValue getSetting(
        const std::string& name) const;
    /// `app.enable(name)` / `app.disable(name)` / `app.enabled(name)`.
    HttpServer& enable(const std::string& name) const;
    HttpServer& disable(const std::string& name) const;
    bool enabled(const std::string& name) const;
    /// `app.engine(ext, fn)` (settings family).
    HttpServer& setEngine(
        const std::string& ext,
        ::cp3::runtime::webserver::ViewEngineFn handler) const;
    /// `app.render(view, options?)` (settings family).
    std::string renderToString(
        const std::string& view,
        const ::cp3::runtime::webserver::Locals& options) const;
    /// `createServer({ trustProxy })`: when on, `req.protocol` reads the
    /// `x-forwarded-proto` header (the left-most hop) instead of always
    /// reporting the connection scheme.
    void setTrustProxy(bool on) const;
    /// INTERNAL (not generated): enable TLS for this server; `listen()` then
    /// creates a uWS SSLApp. `cert`/`key` are PEM file paths; `ca` is ignored
    /// in v0.2 (client-cert mTLS is not supported) and the passphrase only
    /// decrypts an encrypted `key`. `minProtocol` must be TLSv1.2 or TLSv1.3.
    void setTlsOptions(const tls::TlsOptions& options) const;
    /// INTERNAL (not generated): mark this server as owned by a
    /// ConfiguredApp (createServer({...})), so the dispatcher leaves
    /// RequestScope construction to the configured app's own dispatch.
    void markConfiguredApp() const;

    /// Codegen only. The handler has no request reads and synchronously
    /// terminates the response. Keep an ordinary route for fallback dispatch.
    template <class F>
    void addReplyRoute(const char* method, const std::string& path, F handler) const {
        addRouteImpl(method, path, detail::makeRoute(std::move(handler)), false, true);
    }

private:
    void addRouteImpl(const char* method, const std::string& path,
                      detail::RouteFn handler, bool needsNext = true, bool replyOnly = false) const;
    void addMiddlewareImpl(detail::RouteFn handler) const;
    void addParamImpl(const std::string& name, detail::ParamFn handler) const;
    void setErrorHandlerImpl(detail::ErrorFn handler) const;  // Ledger L
    friend void addRegexRoute(const HttpServer&, const char*, const regex_routing::PathSpec&, const regex_routing::RoutingOptions&, detail::RouteFn);
    friend void addRegexRouteWithOptions(const HttpServer&, const char*, const regex_routing::PathSpec&, const regex_routing::RoutingOptions&, detail::RouteFn);
    friend class HttpRouteChain;
    friend class HttpRequest;
    friend class WebSocketServer;
    void installHttpFallback(void* app, bool ssl, int port) const;
    std::shared_ptr<detail::ServerImpl> impl_;
};

// =============================================================================
// Per-loop module state (D79)
// =============================================================================
/// Generated `main` registers `cp3_init_module_state` here when the unit calls
/// `createServer({ threads })`. Each child loop invokes it after its event loop
/// exists and before its uWS App is constructed, replaying every module-scope
/// runtime initializer onto that thread's `thread_local` copy. Programs without
/// the option never call this, so their lowering is unchanged.
void setModuleInitHook(void (*hook)());

// =============================================================================
// WebSocket
// =============================================================================
/// Node `ws` perMessageDeflate options (per-message-deflate extension).
/// Server mapping to the vendored uWebSockets `CompressOptions` enum
/// (vendor/third_party/uWebSockets/include/PerMessageDeflate.h, an enum of
/// compressor/decompressor window bits - there is no CompressOptions struct
/// and no `SHARED_COMPRESSION`/`DEDICATED_COMPRESSION` spelling in this
/// version): `enabled` selects `SHARED_COMPRESSOR | SHARED_DECOMPRESSOR`
/// (`SHARED_COMPRESSOR` alone would leave the decompressor word 0) or, when
/// `clientNoContextTakeover || serverNoContextTakeover ||
/// concurrencyLimit > 0`, the dedicated pair
/// `DEDICATED_COMPRESSOR | DEDICATED_DECOMPRESSOR`. `serverMaxWindowBits`
/// (9..15, dedicated mode only) picks the dedicated compressor size
/// (`DEDICATED_COMPRESSOR_3KB` .. `_256KB`); 0/out-of-range keeps the 256KB
/// default. Compression is REAL zlib on the wire (raw deflate, RFC 7692):
/// this row does not define `UWS_NO_ZLIB`, uWS's DeflationStream/
/// InflationStream link the vendored `-lcp3z` archive (the same one fetch
/// gzip decoding uses), and the hand-rolled client inflates/deflates with
/// zlib directly. `threshold` is honored at both send sites (data payloads
/// smaller than it go out uncompressed, which RFC 6455 permits even when
/// negotiated); `level` has no uWS counterpart server-side (uWS always
/// deflates at `Z_DEFAULT_COMPRESSION`) but is honored by the client's
/// deflater, and the numeric `concurrencyLimit` only flips shared ->
/// dedicated; the rest is accepted and ignored. Client side: `enabled`
/// adds the `permessage-deflate` offer (with the no-context-takeover
/// parameters the flags name); outgoing data frames at/above `threshold`
/// are compressed once the server accepts the extension, and incoming
/// RSV1 frames are inflated (the inflate stream resets per message iff
/// the response carries `server_no_context_takeover`).
struct PerMessageDeflateOptions {
    bool enabled = false;
    int level = -1;
    std::size_t threshold = 1024;
    bool clientNoContextTakeover = false;
    bool serverNoContextTakeover = false;
    int serverMaxWindowBits = 0;
    int concurrencyLimit = 0;
};

/// Node `ws` client options (`new WebSocket(url, protocols, options)`).
/// `headers` are extra handshake lines (framing-owned names - Host,
/// Connection, Upgrade and any `Sec-WebSocket-*` - are skipped; CR/LF in a
/// name or value drops the line); `origin` sends one `Origin:` line;
/// `maxPayload > 0` replaces the client's 16 MiB inbound frame cap;
/// `handshakeTimeout > 0` (ms) fails the handshake with
/// `std/network: WebSocket handshake timed out` before `open`.
/// `skipUTF8Validation` is accepted for Node parity but is a no-op: the
/// client never validated UTF-8, and the uWS server always validates text
/// frames regardless of this flag.
struct WebSocketClientOptions {
    std::vector<std::pair<std::string, std::string>> headers;
    std::string origin;
    double maxPayload = 0;
    double handshakeTimeout = 0;
    PerMessageDeflateOptions perMessageDeflate;
    bool hasPerMessageDeflate = false;
    bool skipUTF8Validation = false;
};

/// The argument a server `verifyClient` callback receives.
struct WebSocketVerifyInfo {
    std::string origin;
    bool secure = false;
    HttpRequest req;
};

/// `Map<string, string>` -> handshake header pairs (`{}` for a null Map).
inline std::vector<std::pair<std::string, std::string>> headerPairs(
    const StringMap& map) {
    std::vector<std::pair<std::string, std::string>> pairs;
    if (!map) return pairs;
    if (const auto entries = map->entries()) {
        pairs.reserve(entries->size());
        for (const auto& entry : *entries) pairs.push_back(entry);
    }
    return pairs;
}

/// `Headers` -> handshake header pairs (duplicate names kept, in order).
inline std::vector<std::pair<std::string, std::string>> headerPairs(
    const Headers& headers) {
    return headers.rawEntries();
}

/// One class for both directions: `new WebSocket(url)` connects, while the
/// WebSocketServer connection listener receives an already-open instance.
class WebSocket {
public:
    /// Ready-state constants (the same values `readyState()` returns):
    /// CONNECTING before the handshake, OPEN once it completes, CLOSING
    /// after `close()` (or `terminate()` on a server socket) starts, and
    /// CLOSED once the close event has fired.
    static constexpr int CONNECTING = 0, OPEN = 1, CLOSING = 2, CLOSED = 3;

    /// `new WebSocket(url)` over `ws://` or `wss://` (TLS for the latter).
    explicit WebSocket(const std::string& url);
    /// `new WebSocket(url, protocols)`: `protocols` is the comma-joined
    /// `Sec-WebSocket-Protocol` value to offer ("" offers none). The
    /// negotiated subprotocol (if any) reads back through `protocol()`.
    WebSocket(const std::string& url, const std::string& protocols);
    /// `new WebSocket(url, protocols)`: the array form, joined with ", ".
    WebSocket(const std::string& url, const ::cp3::runtime::Array<std::string>& protocols);
    /// `new WebSocket(url, protocols, options)`: Node `ws` client options
    /// (handshake headers/origin, `maxPayload`, `handshakeTimeout`,
    /// `perMessageDeflate`, `skipUTF8Validation` - see
    /// `WebSocketClientOptions`).
    WebSocket(const std::string& url, const std::string& protocols,
              const WebSocketClientOptions& options);
    /// `new WebSocket(url, protocols, options)`: the array-form protocols
    /// with Node `ws` client options.
    WebSocket(const std::string& url, const ::cp3::runtime::Array<std::string>& protocols,
              const WebSocketClientOptions& options);

    /// `ws.readyState`: 0 CONNECTING, 1 OPEN, 2 CLOSING, 3 CLOSED.
    int readyState() const;
    /// `ws.url`: the URL the client was constructed with ("" on a
    /// server-accepted socket).
    const std::string& url() const;
    /// `ws.protocol`: the negotiated subprotocol ("" when none was agreed).
    const std::string& protocol() const;
    /// `ws.bufferedAmount`: bytes handed to `send`/`ping`/`pong` that the
    /// transport has not finished writing yet.
    double bufferedAmount() const;
    /// `ws.extensions`: the negotiated `Sec-WebSocket-Extensions` value
    /// (client side, "" when none was negotiated; always "" on a
    /// server-accepted socket).
    const std::string& extensions() const;

    /// Internal: adopts an accepted server-side connection (the WebSocketServer
    /// glue is the only caller).
    static WebSocket adopt(void* native);

    /// Internal: the WebSocketServer glue reaches the shared impl of an adopted
    /// handle through this; generated code never calls it.
    static std::shared_ptr<detail::WsImpl> sharedImpl(const WebSocket& socket) {
        return socket.impl_;
    }

    /// `ws.on(event, handler)`; shapes follow the documented events:
    ///   "open"    -> () => void
    ///   "message" -> (data: string | Buffer) => void
    ///   "ping"    -> (data: string | Buffer) => void
    ///   "pong"    -> (data: string | Buffer) => void
    ///   "close"   -> (code: number, reason: string) => void
    ///   "error"   -> (err: unknown) => void
    ///   "unexpected-response" -> (statusCode: number, statusText: string) => void
    ///     fires on a non-101 handshake answer, before "error"/"close"
    /// (One handler per event; a later registration replaces the earlier one.)
    /// A text frame reaches the string handler, a binary frame
    /// (uWS::OpCode::BINARY / client opcode 0x2) the Buffer handler; both share
    /// the "message" slot.
    void on(const std::string& event, std::function<void()> handler) const;
    void on(const std::string& event, std::function<void(std::string)> handler) const;
    void on(const std::string& event, std::function<void(const buffer::Buffer&)> handler) const;
    void on(const std::string& event, std::function<void(double, std::string)> handler) const;
    void on(const std::string& event, std::function<void(Thrown)> handler) const;

    /// `ws.send(data)` (docs 04 §network's `string | Buffer`): the string path
    /// sends a text frame, the Buffer path a binary frame.
    void send(const std::string& data) const;
    void send(const buffer::Buffer& data) const;
    /// `ws.ping(data?)` / `ws.pong(data?)`: a control frame; the payload is
    /// capped at 123 bytes (the RFC 6455 control-frame limit). Throws when
    /// the socket is not OPEN, like `send`.
    void ping(const std::string& data = "") const;
    void ping(const buffer::Buffer& data) const;
    void pong(const std::string& data = "") const;
    void pong(const buffer::Buffer& data) const;
    /// `ws.close(code?, reason?)`.
    void close(double code = 1000.0, const std::string& reason = "") const;
    /// `ws.terminate()`: drop the connection immediately, with no close
    /// handshake (the peer sees an abnormal closure, code 1006).
    void terminate() const;

private:
    WebSocket() = default;  // used by adopt() only
    std::shared_ptr<detail::WsImpl> impl_;
};

// =============================================================================
// WebSocketServer
// =============================================================================
/// `new WebSocketServer({ port, path?, tls?, host?, protocols?, maxPayload? })`.
/// With `tls` (a `TlsOptions` value from `tls({...})` or an inline literal)
/// the server serves TLS (PEM file `cert`/`key` required); without it, plain
/// ws://. `host` pins the listen address ("" = all interfaces),
/// `protocols` is the subprotocol allow-list negotiated against what the
/// client offered, and `maxPayload` caps one inbound message in bytes
/// (0 = the runtime default of 16 MiB).
class WebSocketServer {
public:
    WebSocketServer(double port, std::string path = "*", tls::TlsOptions tlsOptions = {},
                    std::string host = "", std::vector<std::string> protocols = {},
                    double maxPayload = 0,
                    PerMessageDeflateOptions perMessageDeflate = {},
                    std::function<bool(const WebSocketVerifyInfo&)> verifyClient = nullptr,
                    std::function<std::string(const std::vector<std::string>&,
                                              const HttpRequest&)> handleProtocols = nullptr,
                    double backlog = 0, bool clientTracking = true);

    /// `wss.on("connection", (ws, req?) => void)`.
    void on(const std::string& event, std::function<void(WebSocket&)> handler) const;
    void on(const std::string& event, std::function<void(WebSocket&, HttpRequest)> handler) const;
    /// `wss.on("listening", () => void)`: the listener is bound. Binding is
    /// synchronous in the constructor, so a handler registered afterwards
    /// fires immediately at registration (once).
    void on(const std::string& event, std::function<void()> handler) const;
    /// `wss.on("error", (message: string) => void)`: the listen failed. A
    /// handler registered after a failed bind receives the pending message
    /// immediately at registration (once); with no handler ever registered
    /// the failure instead throws from `port()`/`clients()` (the bind is
    /// synchronous, so no handler can exist during construction).
    void on(const std::string& event, std::function<void(const std::string&)> handler) const;
    /// `wss.clients()`: the live connections (the stored handles the
    /// connection listener received).
    ::cp3::runtime::Array<WebSocket> clients() const;
    /// `wss.port()`: the bound port (the configured port, resolved from 0
    /// once listening).
    double port() const;
    /// `wss.close()`.
    void close() const;

private:
    void mountHttpImpl(const HttpServer& routes,
                       void (HttpServer::*install)(void*, bool, int) const) const;
    std::shared_ptr<detail::WssImpl> impl_;

public:
    /// The inline bridge keeps HTTP dispatch out of WebSocket-only programs.
    void mountHttp(const HttpServer& routes) const {
        mountHttpImpl(routes, &HttpServer::installHttpFallback);
    }
};

// =============================================================================
// Ledger L: Headers / FormData / AbortSignal / Request / Response
// =============================================================================

/// One `FormData` field value: text, or a Blob/File part.
struct FormDataValue {
    bool isBlob = false;
    std::string text;
    buffer::Blob blob;
    std::string filename;
    std::string contentType;
};

/// Multipart form fields (Fetch `FormData`): text, raw-byte, Blob and File
/// parts, in insertion order.
class FormData {
public:
    struct Entry {
        std::string name;
        bool isBlob = false;
        std::string text;
        buffer::Blob blob;
        std::string filename;
        std::string contentType;
    };

    FormData() = default;
    void append(const std::string& name, const std::string& value) const;
    void append(const std::string& name, const buffer::Buffer& value) const;
    void append(const std::string& name, const buffer::Blob& value) const;
    void append(const std::string& name, const buffer::File& value) const;
    void append(const std::string& name, const buffer::Blob& value, const std::string& filename) const;
    void append(const std::string& name, const buffer::File& value, const std::string& filename) const;
    void append(const std::string& name, const buffer::Buffer& value, const std::string& filename) const;
    /// Text value, or blob bytes as a string; "" when missing.
    std::string get(const std::string& name) const;
    std::optional<FormDataValue> getValue(const std::string& name) const;
    std::vector<FormDataValue> getAll(const std::string& name) const;
    bool has(const std::string& name) const;
    void set(const std::string& name, const std::string& value) const;
    void set(const std::string& name, const buffer::Buffer& value) const;
    void set(const std::string& name, const buffer::Blob& value) const;
    void set(const std::string& name, const buffer::File& value) const;
    void set(const std::string& name, const buffer::Blob& value, const std::string& filename) const;
    void set(const std::string& name, const buffer::File& value, const std::string& filename) const;
    void set(const std::string& name, const buffer::Buffer& value, const std::string& filename) const;
    void remove(const std::string& name) const;  // JS `delete`
    Array<std::string> keys() const;
    std::vector<FormDataValue> values() const;
    template <class F>
    void forEach(F cb) const {
        for (const auto& e : entries_) cb(e.name, valueOf(e));
    }
    std::string encode(const std::string& boundary) const;
    const std::vector<Entry>& entries() const { return entries_; }
    /// Internal: appends one already-classified part (body parsers).
    void appendEntry(Entry entry) const { entries_.push_back(std::move(entry)); }

private:
    static FormDataValue valueOf(const Entry& entry);
    mutable std::vector<Entry> entries_;
};

/// Encodes `form` as multipart/form-data into `init.body`, sets its
/// Content-Type header and returns the init (fetch `body: FormData`).
FetchInit withFormData(FetchInit init, const FormData& form);

struct CorsOptions {
    std::string origin = "*";
    std::string methods = "GET,POST,PUT,PATCH,DELETE,OPTIONS";
    std::string headers;
    bool credentials = false;
    double maxAge = 0.0;
};

struct RequestInit {
    std::string method = "GET";
    std::string body;
    bool hasBody = false;
    StringMap headers;
    std::shared_ptr<Headers> headersObj;
    std::shared_ptr<FormData> form;
    AbortSignal signal;
    // FETCH overhaul (appended, stored on the Request):
    std::string mode;
    std::string credentials;
    std::string cache;
    std::string redirect;
    std::string referrer;
    std::string integrity;
    bool keepalive = false;
};

/// Fetch `Request`: `new Request(url, init?)`, usable as `fetch(request)`.
class Request {
public:
    Request() = default;
    explicit Request(std::string url);
    Request(std::string url, RequestInit init);
    std::string url;
    std::string method = "GET";
    Headers headers;
    std::string body;
    bool hasBody = false;
    std::shared_ptr<FormData> form;
    AbortSignal signal;
    // Stored Fetch options (carried into `fetch(request)`):
    std::string mode;
    std::string credentials;
    std::string cache;
    std::string redirect;
    std::string referrer;
    std::string integrity;
    bool keepalive = false;
    /// Set by the first body reader; later readers reject.
    mutable bool bodyUsed = false;

    Promise<std::string> text() const;
    Promise<buffer::Buffer> arrayBuffer() const;
    Promise<buffer::Buffer> bytes() const;
    Promise<buffer::Blob> blob() const;
    Promise<FormData> formData() const;
    /// `req.bodyStream()`: the in-memory body as a stream (the language-level
    /// `body` property lowers here; the `body` field above stays the bytes).
    FetchBodyStream bodyStream() const;
    /// An independent copy (own unread body, reset used flag).
    Request clone() const;

    template <class T>
    Promise<T> json() const;
    template <class T, class F>
    Promise<T> json(F build) const;
};

/// Fetch `Response`: `new Response(body?, init?)` for constructing a response
/// value (e.g. a fetch fallback); `fetch` itself returns FetchResponse, which
/// carries the same reader surface over its streaming body state.
class Response {
public:
    Response() = default;
    explicit Response(std::string body);
    Response(std::string body, double status, Headers headers);

    /// `Response.json(serialized, status?, headers?)`.
    static Response json(const std::string& serialized, double status, const Headers& headers);
    /// `Response.error()`: status 0, not ok, type "error", empty body.
    static Response error();
    /// `Response.redirect(url, status?)`: a redirect response (302 default).
    static Response redirect(const std::string& url, double status);

    bool ok = false;
    std::uint16_t status = 200;
    std::string statusText;
    Headers headers;
    std::string url;
    bool redirected = false;
    std::string type = "default";
    std::string body;
    Promise<std::string> text() const { return Promise<std::string>::resolve(body); }
    Promise<buffer::Buffer> arrayBuffer() const { return Promise<buffer::Buffer>::resolve(buffer::from(body)); }
    Promise<buffer::Buffer> bytes() const { return Promise<buffer::Buffer>::resolve(buffer::from(body)); }
    Promise<buffer::Blob> blob() const;
    Promise<FormData> formData() const;
    FetchBodyStream bodyStream() const;
    Response clone() const { return *this; }
    template <class T>
    Promise<T> json() const {
        if constexpr (std::is_same_v<T, std::string>) {
            return Promise<std::string>::resolve(detail::jsonString(body));
        } else if constexpr (std::is_same_v<T, double>) {
            return Promise<double>::resolve(detail::jsonNumber(body));
        } else if constexpr (std::is_same_v<T, bool>) {
            return Promise<bool>::resolve(detail::jsonBool(body));
        } else {
            static_assert(sizeof(T) == 0, "std/network: json<T>() supports number, string and boolean");
        }
    }
    template <class T, class F>
    Promise<T> json(F build) const {
        return Promise<T>::resolve(::cp3::runtime::json::parseRecord(body, build));
    }
};

// --- FetchResponse / Request json<T> (defined here: needs FormData complete)
template <class T>
Promise<T> FetchResponse::json() const {
    if (!bodyState_ || !detail::claimFetchBody(*bodyState_)) {
        return Promise<T>::reject(Thrown::make("TypeError: Body is unusable: body already used"));
    }
    auto state = bodyState_;
    return state->donePromise.then([state]() -> T {
        if constexpr (std::is_same_v<T, std::string>) {
            return detail::jsonString(state->buffer);
        } else if constexpr (std::is_same_v<T, double>) {
            return detail::jsonNumber(state->buffer);
        } else if constexpr (std::is_same_v<T, bool>) {
            return detail::jsonBool(state->buffer);
        } else {
            static_assert(sizeof(T) == 0,
                          "std/network: json<T>() supports number, string and boolean");
        }
    });
}

template <class T, class F>
Promise<T> FetchResponse::json(F build) const {
    if (!bodyState_ || !detail::claimFetchBody(*bodyState_)) {
        return Promise<T>::reject(Thrown::make("TypeError: Body is unusable: body already used"));
    }
    auto state = bodyState_;
    return state->donePromise.then([state, build]() -> T {
        return ::cp3::runtime::json::parseRecord(state->buffer, build);
    });
}

template <class T>
Promise<T> Request::json() const {
    if (bodyUsed) {
        return Promise<T>::reject(Thrown::make("TypeError: Body is unusable: body already used"));
    }
    bodyUsed = true;
    if constexpr (std::is_same_v<T, std::string>) {
        return Promise<std::string>::resolve(detail::jsonString(body));
    } else if constexpr (std::is_same_v<T, double>) {
        return Promise<double>::resolve(detail::jsonNumber(body));
    } else if constexpr (std::is_same_v<T, bool>) {
        return Promise<bool>::resolve(detail::jsonBool(body));
    } else {
        static_assert(sizeof(T) == 0, "std/network: json<T>() supports number, string and boolean");
    }
}

template <class T, class F>
Promise<T> Request::json(F build) const {
    if (bodyUsed) {
        return Promise<T>::reject(Thrown::make("TypeError: Body is unusable: body already used"));
    }
    bodyUsed = true;
    return Promise<T>::resolve(::cp3::runtime::json::parseRecord(body, build));
}

/// `fetch(request)`: the Request's url/method/headers/body/form/signal drive
/// the same transport as `fetch(url, init)`.
Promise<FetchResponse> fetch(const Request& request);

// =============================================================================
// Ledger L: webserver-style middleware factories (for `app.use(...)`)
// =============================================================================
using MiddlewareFn = detail::RouteFn;

struct CompressionOptions {
    std::size_t threshold = 1024;
    std::size_t chunkSize = 16384;
    int level = -1;
    int memLevel = 8;
    int strategy = 0;
    int windowBits = 15;
    std::string enforceEncoding = "identity";
    std::function<bool(HttpRequest&, HttpResponse&)> filter;
    std::vector<std::pair<int, std::uint32_t>> brotliParams;
};

std::size_t compressionThreshold(std::string_view value);
std::size_t compressionByteCount(double value);
int compressionInteger(double value);
std::uint32_t compressionBrotliValue(double value);
MiddlewareFn makeCompressionMiddleware(CompressionOptions options = {});

template <class F>
auto makeCompressionFilter(F filter) {
    return [filter = std::move(filter)](HttpRequest& req, HttpResponse& res) mutable -> bool {
        if constexpr (std::is_invocable_r_v<bool, F&, HttpRequest&, HttpResponse&>) {
            return filter(req, res);
        } else if constexpr (std::is_invocable_r_v<bool, F&, HttpRequest&>) {
            return filter(req);
        } else {
            return filter();
        }
    };
}
/// Serves regular files under `dir` for GET/HEAD requests whose path maps to
/// an existing file (traversal outside `dir` is refused); other requests
/// continue the chain with `next()`.
MiddlewareFn makeStaticMiddleware(std::string dir);
/// Sets CORS response headers; answers OPTIONS preflights without `next()`.
MiddlewareFn makeCorsMiddleware(CorsOptions options = CorsOptions());
/// Rejects with 413 when the buffered request body exceeds `limit` bytes.
MiddlewareFn makeBodyLimitMiddleware(double limit);

/// Regex-routing agent: PathSpec route registration (defined in
/// runtime_webserver_regex.cpp; PathSpec/RoutingOptions are defined by the
/// included regex_routing.hpp below).
void addRegexRoute(const HttpServer& server, const char* method,
                   const regex_routing::PathSpec& spec,
                   const regex_routing::RoutingOptions& options,
                   detail::RouteFn handler);
void addRegexRouteWithOptions(const HttpServer& server, const char* method,
                              const regex_routing::PathSpec& spec,
                              const regex_routing::RoutingOptions& options,
                              detail::RouteFn handler);

/// Merged `createServer({...})` configuration (the v0.2 config surface:
/// config/ + config-static/ + config-apps, one entry point). Every flag is
/// opt-in: an absent key leaves the plain `createServer()` behaviour.
struct CreateServerConfig {
    double threads = 0.0;            // 0 = single loop (D79 scaling)
    bool tls = false;                // enabled; cert/key REQUIRED (fails closed)
    tls::TlsOptions tlsOptions{};    // populated when `tls` carried an object
    bool tlsOptionsSet = false;      // true when the object form was passed
    bool hasCors = false;
    CorsOptions cors;
    bool hasStatic = false;
    std::string staticDir;
    bool hasBodyLimit = false;
    double bodyLimit = 0.0;          // bytes, 413 over the limit
    bool trustProxy = false;
    bool hasViews = false;
    std::string viewsDir;
    bool hasOnError = false;
    detail::ErrorFn onError;
    // Reserved schema keys (validated, not yet enforced): maxConnections,
    // idleTimeout, maxWriteBuffer, timeout, json, urlencoded, timeouts.
};
/// `tls({...})`: builds server TLS options for `createServer({ tls })`.
/// `cert`/`key` are PEM file paths; `ca` is ignored in v0.2; `passphrase`
/// decrypts an encrypted `key`; `minProtocol` is "TLSv1.2" (default) or
/// "TLSv1.3". Throws a TLSError for anything else or for an unknown key.
tls::TlsOptions makeTlsOptions(const std::string& cert, const std::string& key,
                               const std::string& ca = "",
                               const std::string& passphrase = "",
                               const std::string& minProtocol = "TLSv1.2");

/// `createServer(options)`: builds the server from the merged config. Middleware
/// is installed bodyLimit -> cors -> static (preflights and the 413 gate run
/// before static); `tls` enables an SSLApp server (PEM file cert/key required);
/// an empty or unloadable TLS material throws before any socket exists.
HttpServer createServerWithConfig(const CreateServerConfig& config);

/// View-layer config for res.render (webserver/response).
void setwebserverResponseViewDir(std::string dir);
void setwebserverResponseViewRenderer(
    std::function<std::string(const std::string& view, const std::string& localsJson)> renderer);

}  // namespace cp3::runtime::network

// HttpRouteChain verb definitions (need HttpServer's private addRouteImpl).
namespace cp3::runtime::network {
template <class F>
HttpRouteChain& HttpRouteChain::add(const char* method, F handler) {
    if (server_) server_->addRouteImpl(method, path_, detail::makeRoute(std::move(handler)), false);
    return *this;
}
inline HttpRouteChain& HttpRouteChain::addList(const char* method, detail::HandlerList hs) {
    if (server_) server_->addRouteImpl(method, path_, detail::composeHandlerList(std::move(hs)));
    return *this;
}
}  // namespace cp3::runtime::network

// =============================================================================
// webserver namespace (router / routing / errors / regex-routing agents)
// =============================================================================
namespace cp3::runtime::network::webserver {

struct RouterOptions {
    bool caseSensitive = false;
    bool strict = false;
    bool mergeParams = false;
};
class Router;
struct RouterLayer {
    std::string method;
    std::string pattern;
    detail::RouteFn handler;
    std::shared_ptr<std::vector<RouterLayer>> child;
};
using RouterStack = std::vector<RouterLayer>;
/// Chainable object returned by Router::route(path) (router agent).
class RouterRouteChain {
public:
    RouterRouteChain(std::shared_ptr<RouterStack> stack, std::string path)
        : stack_(std::move(stack)), path_(std::move(path)) {}
    template <class F> RouterRouteChain& get(F h) { return add("GET", detail::makeRoute(std::move(h))); }
    template <class F> RouterRouteChain& post(F h) { return add("POST", detail::makeRoute(std::move(h))); }
    template <class F> RouterRouteChain& put(F h) { return add("PUT", detail::makeRoute(std::move(h))); }
    template <class F> RouterRouteChain& del(F h) { return add("DELETE", detail::makeRoute(std::move(h))); }
    template <class F> RouterRouteChain& patch(F h) { return add("PATCH", detail::makeRoute(std::move(h))); }
    template <class F> RouterRouteChain& head(F h) { return add("HEAD", detail::makeRoute(std::move(h))); }
    template <class F> RouterRouteChain& options(F h) { return add("OPTIONS", detail::makeRoute(std::move(h))); }
    template <class F> RouterRouteChain& all(F h) { return add("*", detail::makeRoute(std::move(h))); }
    RouterRouteChain& get(detail::HandlerList hs) { return add("GET", detail::composeHandlerList(std::move(hs))); }
    RouterRouteChain& post(detail::HandlerList hs) { return add("POST", detail::composeHandlerList(std::move(hs))); }
    RouterRouteChain& put(detail::HandlerList hs) { return add("PUT", detail::composeHandlerList(std::move(hs))); }
    RouterRouteChain& del(detail::HandlerList hs) { return add("DELETE", detail::composeHandlerList(std::move(hs))); }
    RouterRouteChain& patch(detail::HandlerList hs) { return add("PATCH", detail::composeHandlerList(std::move(hs))); }
    RouterRouteChain& head(detail::HandlerList hs) { return add("HEAD", detail::composeHandlerList(std::move(hs))); }
    RouterRouteChain& options(detail::HandlerList hs) { return add("OPTIONS", detail::composeHandlerList(std::move(hs))); }
    RouterRouteChain& all(detail::HandlerList hs) { return add("*", detail::composeHandlerList(std::move(hs))); }
private:
    RouterRouteChain& add(const char* m, detail::RouteFn h) { stack_->push_back(RouterLayer{m, path_, std::move(h), nullptr}); return *this; }
    std::shared_ptr<RouterStack> stack_;
    std::string path_;
};

/// Minimal header-only Router (router/routing agents): own stack, mountable
/// via handler()/mountMiddleware(). Deliberately separate from
/// webserver/router/include/.../router.hpp (which generated code does not
/// include); see limitations in the wiring report.
class Router {
public:
    Router() = default;
    explicit Router(RouterOptions options) : options_(options) {}
    template <class F> void get(const std::string& p, F h) const { addRouteImpl("GET", p, detail::makeRoute(std::move(h))); }
    template <class F> void post(const std::string& p, F h) const { addRouteImpl("POST", p, detail::makeRoute(std::move(h))); }
    template <class F> void put(const std::string& p, F h) const { addRouteImpl("PUT", p, detail::makeRoute(std::move(h))); }
    template <class F> void del(const std::string& p, F h) const { addRouteImpl("DELETE", p, detail::makeRoute(std::move(h))); }
    template <class F> void patch(const std::string& p, F h) const { addRouteImpl("PATCH", p, detail::makeRoute(std::move(h))); }
    template <class F> void head(const std::string& p, F h) const { addRouteImpl("HEAD", p, detail::makeRoute(std::move(h))); }
    template <class F> void options(const std::string& p, F h) const { addRouteImpl("OPTIONS", p, detail::makeRoute(std::move(h))); }
    template <class F> void all(const std::string& p, F h) const { addRouteImpl("*", p, detail::makeRoute(std::move(h))); }
    void get(const std::string& p, detail::HandlerList hs) const { addRouteImpl("GET", p, detail::composeHandlerList(std::move(hs))); }
    void post(const std::string& p, detail::HandlerList hs) const { addRouteImpl("POST", p, detail::composeHandlerList(std::move(hs))); }
    void put(const std::string& p, detail::HandlerList hs) const { addRouteImpl("PUT", p, detail::composeHandlerList(std::move(hs))); }
    void del(const std::string& p, detail::HandlerList hs) const { addRouteImpl("DELETE", p, detail::composeHandlerList(std::move(hs))); }
    void patch(const std::string& p, detail::HandlerList hs) const { addRouteImpl("PATCH", p, detail::composeHandlerList(std::move(hs))); }
    void head(const std::string& p, detail::HandlerList hs) const { addRouteImpl("HEAD", p, detail::composeHandlerList(std::move(hs))); }
    void options(const std::string& p, detail::HandlerList hs) const { addRouteImpl("OPTIONS", p, detail::composeHandlerList(std::move(hs))); }
    void all(const std::string& p, detail::HandlerList hs) const { addRouteImpl("*", p, detail::composeHandlerList(std::move(hs))); }
    template <class F> void use(F mw) const { addMwImpl("*", detail::makeMiddleware(std::move(mw))); }
    template <class F> void use(const std::string& p, F mw) const { addMwImpl(p, detail::makeMiddleware(std::move(mw))); }
    void use(const std::string& p, const Router& sub) const { addMountImpl(p, sub.stack_); }
    void use(const Router& sub) const { addMountImpl("/", sub.stack_); }
    template <class F> void param(const std::string& name, F h) const {
        params_.emplace_back(name, [fn = std::move(h)](HttpRequest& req, HttpResponse& res, Next& next, const std::string& v) mutable -> Promise<void> {
            using Result = std::remove_cvref_t<std::invoke_result_t<F&, HttpRequest&, HttpResponse&, Next&, const std::string&>>;
            if constexpr (std::is_void_v<Result>) { fn(req, res, next, v); return Promise<void>::resolve(); }
            else if constexpr (::cp3::runtime::detail::is_promise_v<Result>) { return fn(req, res, next, v); }
            else { (void)fn(req, res, next, v); return Promise<void>::resolve(); }
        });
    }
    RouterRouteChain route(const std::string& p) const { return RouterRouteChain(stack_, p); }
    Promise<void> handle(HttpRequest& req, HttpResponse& res, Next& next) const { return dispatch(req, res, next); }
    detail::RouteFn handler() const {
        auto self = stack_; auto params = params_; auto opts = options_;
        return [self, params, opts](HttpRequest& req, HttpResponse& res, Next& next) mutable -> Promise<void> {
            return dispatchStack(*self, params, opts, req, res, next);
        };
    }
    detail::RouteFn mountMiddleware(const std::string& mount) const {
        auto self = stack_; auto params = params_; auto opts = options_;
        return [self, params, opts, mount](HttpRequest& req, HttpResponse& res, Next& next) mutable -> Promise<void> {
            if (!mount.empty() && mount != "/" && req.path != mount && req.path.rfind(mount + "/", 0) != 0) { next(); return Promise<void>::resolve(); }
            std::string saved = req.path;
            std::string savedBase = req.baseUrl;
            if (req.originalUrl.empty()) req.originalUrl = saved;
            if (!mount.empty() && mount != "/") req.baseUrl = savedBase + mount;
            req.path = req.path.size() <= mount.size() ? std::string("/") : req.path.substr(mount.size());
            Next restoreNext([&saved, &savedBase, &req, &next] { req.path = saved; req.baseUrl = savedBase; next(); });
            return dispatchStack(*self, params, opts, req, res, restoreNext).then([&saved, &savedBase, &req]() { req.path = saved; req.baseUrl = savedBase; return Promise<void>::resolve(); }, [&saved, &savedBase, &req](Thrown e) -> Promise<void> { req.path = saved; req.baseUrl = savedBase; throw e; });
        };
    }
    const RouterOptions& options() const { return options_; }
private:
    using Stack = RouterStack;
    using Layer = RouterLayer;
    void addRouteImpl(const char* m, const std::string& p, detail::RouteFn h) const { stack_->push_back(Layer{m, p, std::move(h), nullptr}); }
    void addMwImpl(const std::string& p, detail::RouteFn h) const { stack_->push_back(Layer{"*", p, std::move(h), nullptr}); }
    void addMountImpl(const std::string& p, std::shared_ptr<Stack> child) const { stack_->push_back(Layer{"*", p, nullptr, std::move(child)}); }
    static bool matchPattern(const std::string& pat, const std::string& path, bool strict, std::vector<std::pair<std::string,std::string>>* caps) {
        // Shared matcher (detail::matchRoutePattern): `:name?` optional
        // params, `*name` wildcards and `:name(regex)` segments included.
        std::vector<std::pair<std::string,std::string>> local;
        std::vector<std::pair<std::string,std::string>>& out = caps ? *caps : local;
        const std::size_t before = out.size();
        const bool ok = detail::matchRoutePattern(pat, path, strict,
                                                  options_caseSensitive_, out);
        if (!ok) out.resize(before);
        return ok;
    }
    static bool options_caseSensitive_;
    Promise<void> dispatch(HttpRequest& req, HttpResponse& res, Next& next) const { return dispatchStack(*stack_, params_, options_, req, res, next); }
    static Promise<void> dispatchStack(const Stack& stack, const std::vector<std::pair<std::string, detail::ParamFn>>& params, const RouterOptions& opts, HttpRequest& req, HttpResponse& res, Next& next) {
        (void)opts;
        for (const Layer& layer : stack) {
            if (layer.method != "*" && layer.method != req.method) continue;
            if (layer.child) {
                // nested mount: match prefix, strip, dispatch child
                const std::string& pat = layer.pattern;
                if (pat.empty() || pat == "/" || pat == "*") { /* fallthrough to child */ }
                else if (req.path != pat && req.path.rfind(pat + "/", 0) != 0) continue;
                std::string saved = req.path;
                if (!pat.empty() && pat != "/" && pat != "*") req.path = req.path.size() <= pat.size() ? std::string("/") : req.path.substr(pat.size());
                Next restoreNext([&saved, &req, &next] { req.path = saved; next(); });
                return dispatchStack(*layer.child, {}, opts, req, res, restoreNext);
            }
            std::vector<std::pair<std::string,std::string>> caps;
            if (!matchPattern(layer.pattern == "*" ? "*" : layer.pattern, req.path, opts.strict, &caps)) continue;
            if (layer.method != "*" || layer.pattern != "*") {
                req.routePath = layer.pattern;  // `req.route`
                StringMap merged = collections::makeMap<std::string, std::string>();
                for (auto& [n, v] : caps) merged->set(n, v);
                req.setParams(merged);
                // param callbacks for captured names, in capture order
                std::vector<detail::ParamFn> steps; std::vector<std::string> vals;
                for (auto& [n, v] : caps) for (auto& [pn, pf] : params) if (pn == n) { steps.push_back(pf); vals.push_back(v); }
                if (!steps.empty()) {
                    detail::HandlerList chain;
                    for (std::size_t i = 0; i < steps.size(); ++i) {
                        auto pf = steps[i]; std::string v = vals[i];
                        chain.push_back([pf, v](HttpRequest& r, HttpResponse& s, Next& n) mutable -> Promise<void> { return pf(r, s, n, v); });
                    }
                    chain.push_back([layer](HttpRequest& r, HttpResponse& s, Next& n) mutable -> Promise<void> { return layer.handler(r, s, n); });
                    return detail::composeHandlerList(chain)(req, res, next);
                }
            }
            return layer.handler(req, res, next);
        }
        next();
        return Promise<void>::resolve();
    }
    mutable std::shared_ptr<Stack> stack_ = std::make_shared<Stack>();
    mutable std::vector<std::pair<std::string, detail::ParamFn>> params_;
    RouterOptions options_;
};
inline bool Router::options_caseSensitive_ = false;
inline Router makeRouter() { return Router(); }
inline Router makeRouter(RouterOptions o) { return Router(o); }
inline Router makeRouter(bool mergeParams, bool strict) { RouterOptions o; o.mergeParams = mergeParams; o.strict = strict; return Router(o); }

/// webserverApp (routing agent): HttpServer + Router, lazy install on listen.
class webserverApp {
public:
    webserverApp() = default;
    explicit webserverApp(RouterOptions o) : options_(o) {}
    template <class F> void get(const std::string& p, F h) { router_.get(p, std::move(h)); }
    template <class F> void post(const std::string& p, F h) { router_.post(p, std::move(h)); }
    template <class F> void put(const std::string& p, F h) { router_.put(p, std::move(h)); }
    template <class F> void del(const std::string& p, F h) { router_.del(p, std::move(h)); }
    template <class F> void patch(const std::string& p, F h) { router_.patch(p, std::move(h)); }
    template <class F> void head(const std::string& p, F h) { router_.head(p, std::move(h)); }
    template <class F> void options(const std::string& p, F h) { router_.options(p, std::move(h)); }
    template <class F> void all(const std::string& p, F h) { router_.all(p, std::move(h)); }
    void get(const std::string& p, detail::HandlerList hs) { router_.get(p, std::move(hs)); }
    void post(const std::string& p, detail::HandlerList hs) { router_.post(p, std::move(hs)); }
    void put(const std::string& p, detail::HandlerList hs) { router_.put(p, std::move(hs)); }
    void del(const std::string& p, detail::HandlerList hs) { router_.del(p, std::move(hs)); }
    void patch(const std::string& p, detail::HandlerList hs) { router_.patch(p, std::move(hs)); }
    void head(const std::string& p, detail::HandlerList hs) { router_.head(p, std::move(hs)); }
    void options(const std::string& p, detail::HandlerList hs) { router_.options(p, std::move(hs)); }
    void all(const std::string& p, detail::HandlerList hs) { router_.all(p, std::move(hs)); }
    template <class F> void use(F mw) { router_.use(std::move(mw)); }
    void use(Router& child) { router_.use(child); }
    void use(const std::string& p, Router& child) { router_.use(p, child); }
    template <class F> void param(const std::string& n, F h) { router_.param(n, std::move(h)); }
    RouterRouteChain route(const std::string& p) { return router_.route(p); }
    HttpServer& server() { return server_; }
    Router& router() { return router_; }
    void listen(double port, std::function<void()> cb = {}) { install(); server_.listen(port, std::move(cb)); }
    void close() const { server_.close(); }
    template <class F> void onError(F h) const { server_.onError(std::move(h)); }
private:
    void install() { if (installed_) return; installed_ = true; server_.use(router_.handler()); }
    HttpServer server_;
    Router router_;
    RouterOptions options_;
    bool installed_ = false;
};
inline webserverApp makewebserverApp() { return webserverApp(); }
inline webserverApp makewebserverApp(RouterOptions o) { return webserverApp(o); }

namespace errors {
struct HttpError {
    int status = 500;
    bool expose = false;
    std::string message;
    std::string code;
    std::string stack;
    HttpError() = default;
    HttpError(int s, std::string m, bool e = false, std::string c = {}) : status(s), expose(e), message(std::move(m)), code(std::move(c)) {}
    int statusCode() const { return status; }
};
inline HttpError httpError(int status, std::string message, std::string code = {}) {
    return HttpError(status, std::move(message), status < 500, std::move(code));
}
}  // namespace errors

}  // namespace cp3::runtime::network::webserver

// Agent headers included at the bottom: they need the full network surface
// above and are safe to include here (pragma once; their own include of
// network.hpp is a no-op while this header is being processed).
#include "cp3/std/network/webserver_cookie.hpp"
#include "cp3/std/network/webserver/body_parse.hpp"
#include "regex_routing.hpp"
