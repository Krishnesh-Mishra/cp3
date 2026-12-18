// =============================================================================
// src/std/network/runtime_server_internal.hpp - PRIVATE HTTP server state.
//
// OWNERSHIP: the std/network family (src/std/network/**). Shared by
// runtime_server.cpp (the single-loop server + dispatch) and
// runtime_server_scaled.cpp (D79 per-loop apps); not part of the generated-code
// contract.
//
// The uWS App is deliberately leaked (its lifetime is the process, like every
// uWS context in this runtime); the routes are kept alive by the wildcard
// handler capturing the shared ServerImpl.
// =============================================================================
#pragma once

#include <condition_variable>
#include <cstddef>
#include <map>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "App.h"
#include "HttpResponse.h"

#include "cp3/async/eventloop.hpp"
#include "cp3/async/promise.hpp"
#include "cp3/std/network/webserver/settings.hpp"

namespace cp3::runtime::network::detail {

using NativeRequest = uWS::HttpRequest;
using NativeResponse = uWS::HttpResponse<false>;   // plain App (the default)
// SSL response type for uWS::SSLApp (TLS): a DIFFERENT C++ type with the same
// member layout - code is templated on it, never virtual.
template <bool Ssl>
using NativeRes = uWS::HttpResponse<Ssl>;

/// Runs `f(res)` against the concrete uWS::HttpResponse stored behind `native`.
/// Both branches instantiate the same lambda body with the two sibling types
/// (HttpResponse<false> / <true>); there is no virtual dispatch, no extra call
/// on the hot path beyond one predictable branch per native call.
template <typename F>
decltype(auto) withNativeResponse(void* native, bool ssl, F&& f) {
    if (ssl) {
        return std::forward<F>(f)(static_cast<uWS::HttpResponse<true>*>(native));
    }
    return std::forward<F>(f)(static_cast<uWS::HttpResponse<false>*>(native));
}

struct ServerImpl {
    struct Route {
        std::string method;   // "*" = app.use (any method)
        std::string pattern;  // "*" = any path; else literal, `:name` segments
        std::function<Promise<void>(HttpRequest&, HttpResponse&, Next&)> handler;
    };

    uWS::App* app = nullptr;        // loop 0, plain HTTP (the listener on Windows)
    uWS::SSLApp* sslApp = nullptr;  // loop 0, TLS (mutually exclusive with `app`)
    bool ssl = false;               // createServer({ tls }) -> SSLApp path
    bool listening = false;
    bool closed = false;
    std::vector<Route> routes;

    // TLS material for the per-loop SSLApp instances (strings owned here; the
    // uWS contexts consume them synchronously at creation time).
    std::string sslKeyFile;
    std::string sslCertFile;
    std::string sslCaFile;
    std::string sslPassphrase;

    // --- D79 scale mode ------------------------------------------------------
    bool scaled = false;
    int loopCount = 1;  // including loop 0
    std::vector<uWS::App*> apps;
    std::vector<uWS::SSLApp*> sslApps;
    std::vector<std::thread> workers;
    std::vector<EventLoop*> loops;  // one per slot, filled by the slot thread
    std::thread::id mainThread;
    EventLoop* mainLoop = nullptr;

    // Startup barrier: children record failure, then readiness.
    std::mutex startupMutex;
    std::condition_variable startupCv;
    int readyCount = 0;
    bool startupFailed = false;
    std::string startupError;
    bool stopping = false;

    // POSIX port 0: loop 0 resolves the ephemeral port before any child
    // starts, then every loop binds the resolved port with SO_REUSEPORT.
    int requestedPort = 0;

    // Ledger L (appended): `app.onError(...)` handler, or null for the
    // default 500 response.
    ErrorFn errorHandler;
    // `createServer({ trustProxy })`: `req.protocol` then reads the
    // `x-forwarded-proto` header instead of the connection scheme.
    bool trustProxy = false;
    // webserver routing agent: `app.param(name, fn)` callbacks.
    std::vector<std::pair<std::string, ParamFn>> paramHandlers;
    // Regex-routing agent: app settings ("case sensitive routing", etc).
    std::map<std::string, bool> routingSettings;
    // Express unification: the per-server settings shim. Created lazily by
    // `settingsAppFor` (seeded with trustProxy); every request's dispatcher
    // constructs a RequestScope over it so res.render/res.locals/trust
    // proxy work on bare createServer() apps too.
    std::shared_ptr<::cp3::runtime::webserver::webserverApp> settingsApp;
    // Set by ConfiguredApp::install(): this server's dispatch is owned by a
    // ConfiguredApp (createServer({...}) config path), whose own
    // RequestScope over ITS settings app must win — the dispatcher must not
    // construct the shim scope above (it lacks the configured views/settings
    // and shadows the configured app during res.render).
    bool configuredApp = false;
    // Express discovery: bound port after a successful listen (0 = none).
    int boundPort = 0;
    // `app.on("listening"|"error", cb)` handlers.
    std::function<void()> listeningHandler;
    std::function<void(const std::string&)> listenErrorHandler;

    // --- graceful close ------------------------------------------------------
    // Guarded by closeMutex (scaled servers decrement from child loops).
    // `inflight` counts requests dispatched at headers time whose response
    // has not finished (or aborted) yet. `listenSocket` is the held
    // `us_listen_socket_t*` (single-loop servers) so a drain can close the
    // listener WITHOUT closing live connections (`us_listen_socket_close`).
    // `pendingBySocket`/`idleSockets` key tracked native response/socket
    // pointers for `closeIdleConnections()` (best effort: uWS exposes no
    // socket iteration, and an idle entry can outlive its socket — see
    // runtime_server.cpp).
    std::mutex closeMutex;
    int inflight = 0;
    bool drainingClose = false;     // close() began; listener stopped
    bool closeScheduled = false;    // drain completion timer scheduled
    bool closeCompleted = false;    // final release done (once)
    std::vector<std::function<void()>> closeCallbacks;
    void* listenSocket = nullptr;   // us_listen_socket_t* (single-loop)
    bool listenSocketClosed = false;
#if defined(_WIN32)
    std::function<void()> stopSharedListener;
#endif
    std::map<void*, int> pendingBySocket;
    std::set<void*> idleSockets;
    // Sockets already given TCP_NODELAY (ensureNoDelayOnce): guarded by
    // closeMutex, erased on abort (noteRequestFinished) and cleared on close
    // completion / closeIdleConnections(). Like idleSockets, an entry can
    // outlive an idle-closed socket (peer closed it between requests), so a
    // recycled pointer may skip the setsockopt - a scheduling hint only.
    std::set<void*> noDelaySockets;
};

enum class ResponseWrite { Data, Flush, Finish };

class ResponseBodyFilter {
public:
    virtual ~ResponseBodyFilter() = default;
    virtual bool prepare(HttpResponse& response, detail::ResponseImpl& impl,
                         std::optional<std::size_t> length) = 0;
    virtual std::string_view encode(std::string_view input, ResponseWrite operation) = 0;
};

/// The buffered response bound to one request.
struct ResponseImpl {
    void* native = nullptr;  // uWS::HttpResponse<false|true>* (see ServerImpl::ssl)
    bool ssl = false;        // response native handle is an SSL response
    double status = 200.0;
    bool headStarted = false;
    bool finished = false;
    bool headRequest = false;
    std::vector<std::pair<std::string, std::string>> headers;
    std::unique_ptr<ResponseBodyFilter> bodyFilter;
    std::string statusMessage;  // `res.statusMessage` ("" = default phrase)
    HttpRequest* request = nullptr;  // bound request (jsonp callback read)
    // Graceful-close accounting: invoked exactly once (aborted flag) when
    // the response finishes or the connection aborts first, via
    // notifyResponseFinished in runtime_server.cpp.
    std::function<void(bool aborted)> onFinished;
    bool finishNotified = false;
    // Optional-write retention (sendBuffered's non-chunked path): an owned
    // copy of the body kept while a backpressured tryEnd waits for
    // onWritable retries. Empty on the zero-copy fast path (first tryEnd
    // completes); released on completion or abort (bindNative(nullptr)).
    std::string retainedBody;
    std::size_t retainedOffset = 0;
    bool optionalWritePending = false;
    bool nativeAborted = false;
    // Weak self-reference (set at construction and bindNative) so the
    // onWritable retry can lock the impl for the callback's duration: the
    // tryEnd that completes the response markDone()s it, which can drop the
    // last strong owner (the socket's onAborted capture of the pending
    // request) while the callback is still running.
    std::weak_ptr<ResponseImpl> weakSelf;
};

/// SocketContextOptions for one SSLApp from the server's TLS material. The
/// char* members are consumed SYNCHRONOUSLY at uWS/uSockets context creation
/// (see libuSockets openssl.c), so building them from the stored strings is
/// safe. TLS floor is TLS1.2 inside uSockets; cert/key are PEM file paths.
inline uWS::SocketContextOptions sslAppOptions(const ServerImpl& impl) {
    uWS::SocketContextOptions options{};
    options.key_file_name = impl.sslKeyFile.c_str();
    options.cert_file_name = impl.sslCertFile.c_str();
    if (!impl.sslPassphrase.empty()) options.passphrase = impl.sslPassphrase.c_str();
    if (!impl.sslCaFile.empty()) options.ca_file_name = impl.sslCaFile.c_str();
    return options;
}

/// One request's route-chain cursor and async-handler bookkeeping.
struct RequestContext {
    ServerImpl* server = nullptr;
    HttpRequest request;
    HttpResponse response;
    std::size_t index = 0;
    std::size_t pending = 0;  // async handlers whose promise has not settled
    bool done = false;        // answered, 404, 500 or aborted
    // The settings RequestScope for this request (current app / trust
    // proxy / fresh res.locals), constructed by dispatch() and kept alive
    // in the PendingRequest across async continuations.
    std::shared_ptr<::cp3::runtime::webserver::RequestScope> scope;
};

/// One request in flight. Dispatch happens at headers time now (the body
/// streams into the request's FetchBodyState); pending handler continuations
/// keep this alive across async handlers, so a handler can outlive the native
/// callback that started it.
struct PendingRequest {
    std::shared_ptr<ServerImpl> server;
    RequestContext context;
    void* socketKey = nullptr;  // native response/socket pointer (idle tracking)
    bool aborted = false;
};

/// Runs the route chain at headers time (runtime_server_dispatch.cpp); the
/// body streams into the request state while the chain runs.
void dispatch(const std::shared_ptr<PendingRequest>& pending);

/// Graceful-close accounting (runtime_server.cpp): inflight increment at
/// dispatch, decrement (once) at response finish/abort, idle-socket tracking
/// for closeIdleConnections, and drain completion.
void noteRequestStarted(const std::shared_ptr<ServerImpl>& server, void* socketKey);
void noteRequestFinished(const std::shared_ptr<ServerImpl>& server, void* socketKey,
                         bool aborted);

/// The per-server settings shim (created lazily, seeded from trustProxy).
/// Defined in runtime_server.cpp.
::cp3::runtime::webserver::webserverApp& settingsAppFor(ServerImpl& impl);

/// Registers the single wildcard route on one loop's App. `serveRequest` is
/// loop-local: the connection and everything it dispatches stay on the thread
/// that owns `app`. Templated on the app flavor (plain uWS::App vs SSLApp);
/// the two instantiations are emitted by runtime_server.cpp (a distinct
/// C++ type per SSL-ness - no virtual dispatch on the request path).
template <bool Ssl>
void installWildcardRoute(const std::shared_ptr<ServerImpl>& impl,
                          uWS::TemplatedApp<Ssl>* app);

/// D79: starts the child loops and the loop 0 listener. Throws `Thrown` on a
/// startup/bind failure after stopping every loop that already started.
void scaledListen(const std::shared_ptr<ServerImpl>& impl, double port,
                  const std::function<void()>& callback);

/// D79: stops every loop, joins the children and releases the per-loop
/// pending-work retain. Safe to call from a child handler (the work is then
/// deferred to loop 0, which owns the joins).
void scaledClose(const std::shared_ptr<ServerImpl>& impl);

}  // namespace cp3::runtime::network::detail
