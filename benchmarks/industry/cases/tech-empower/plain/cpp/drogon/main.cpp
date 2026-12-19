// cp3 -- TechEmpower FrameworkBenchmarks (plain) -- C++ Drogon entry
//
// Drogon framework variant of the C++ TechEmpower PLAIN entry; this file
// serves only the two database-free routes through Drogon's HTTP server:
//
// Routes (all GET, bind 127.0.0.1):
//   /plaintext               -> 200 text/plain "Hello, World!"
//   /json                    -> 200 application/json {"message":"Hello, World!"}
//   anything else            -> 404 (Drogon default handler below)
//
// No database is involved in this case (no PostgreSQL, no Redis), so
// there is no DbClient / ORM use here; the database-backed siblings live
// in ../postgres/ and ../cache/ flavours of this case.
//
// Listen port: argv[1] if present (takes precedence, suite convention),
//              else PORT env var, else 8080.
//
// Environment variables:
//   PORT            listen port (default 8080; overridden by argv[1])
//
// Build (Windows; verified with a vcpkg checkout at
// C:/Users/Krishnesh/dev/vcpkg after
//   vcpkg install drogon:x64-mingw-static --host-triplet x64-mingw-static
// — this machine has no MSVC, so CMake defaults to Ninja + MinGW g++):
//   cmake -S benchmarks/industry/cases/tech-empower/plain/cpp/drogon \
//         -B <build-dir> \
//         -DCMAKE_PREFIX_PATH=C:/Users/Krishnesh/dev/vcpkg/installed/x64-mingw-static
//   cmake --build <build-dir> --config Release
// Run:
//   <build-dir>/Release/tech-empower-plain-cpp-drogon.exe [port]

#include <drogon/drogon.h>

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <utility>

namespace {

using Callback = std::function<void(const drogon::HttpResponsePtr &)>;

// ---------- env / config ----------

std::string envOr(const char *name, const char *fallback) {
    const char *v = std::getenv(name);
    return (v != nullptr && v[0] != '\0') ? std::string(v) : std::string(fallback);
}

int parsePortValue(const std::string &s, int fallback) {
    try {
        std::size_t pos = 0;
        long v = std::stol(s, &pos);
        if (pos == 0 || v < 1 || v > 65535) return fallback;
        return static_cast<int>(v);
    } catch (...) {
        return fallback;
    }
}

// argv[1] (when present and valid) > PORT env > 8080.
int listenPort(int argc, char *argv[]) {
    if (argc > 1 && argv[1] != nullptr) {
        int p = parsePortValue(argv[1], -1);
        if (p != -1) return p;
    }
    return parsePortValue(envOr("PORT", "8080"), 8080);
}

// ---------- response helpers ----------

void sendText(Callback &&callback, drogon::HttpStatusCode status, const char *contentType,
              std::string body) {
    auto response = drogon::HttpResponse::newHttpResponse();
    response->setStatusCode(status);
    response->setContentTypeString(contentType);
    response->setBody(std::move(body));
    callback(response);
}

void notFound(const drogon::HttpRequestPtr &, Callback &&callback) {
    sendText(std::move(callback), drogon::k404NotFound, "text/plain", "not found");
}

// ---------- handlers ----------

void handlePlaintext(const drogon::HttpRequestPtr &request, Callback &&callback) {
    if (request->method() != drogon::Get) {
        notFound(request, std::move(callback));
        return;
    }
    sendText(std::move(callback), drogon::k200OK, "text/plain", "Hello, World!");
}

void handleJson(const drogon::HttpRequestPtr &request, Callback &&callback) {
    if (request->method() != drogon::Get) {
        notFound(request, std::move(callback));
        return;
    }
    sendText(std::move(callback), drogon::k200OK, "application/json",
             "{\"message\":\"Hello, World!\"}");
}

}  // namespace

int main(int argc, char *argv[]) {
    const int port = listenPort(argc, argv);

    auto &app = drogon::app();
    app.addListener("127.0.0.1", static_cast<uint16_t>(port))
            .setLogLevel(trantor::Logger::kWarn)
            .registerHandler(
                    "/plaintext",
                    [](const drogon::HttpRequestPtr &request, Callback &&callback) {
                        handlePlaintext(request, std::move(callback));
                    })
            .registerHandler(
                    "/json",
                    [](const drogon::HttpRequestPtr &request, Callback &&callback) {
                        handleJson(request, std::move(callback));
                    })
            .setDefaultHandler(notFound);

    std::printf("listening on http://127.0.0.1:%d\n", port);
    std::fflush(stdout);
    app.run();
    return 0;
}
