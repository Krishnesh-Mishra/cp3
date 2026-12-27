// cp3 -- TechEmpower FrameworkBenchmarks (postgres) -- C++ Drogon entry
//
// Drogon framework variant of the C++ TechEmpower entry. The stdlib-only
// entry remains cpp/main.cpp; this file is the Drogon counterpart serving
// the identical route contract through Drogon's HTTP server and ORM
// (libpq-backed PostgreSQL DbClient).
//
// Routes (all GET, bind 127.0.0.1):
//   /db                      -> 200 application/json {"id":<id>,"randomNumber":<n>}
//                               for a random world id in 1..10000
//   /queries?queries=N       -> N separate random world SELECTs, JSON array
//   /fortunes                -> HTML table of fortune rows (+1 added row),
//                               sorted by message, HTML-escaped
//   /updates?queries=N       -> N times: SELECT a random world row, set a new
//                               random randomNumber (1..10000), UPDATE it;
//                               JSON array of the updated objects
//   queries clamp: missing/invalid/<1 => 1, >500 => 500.
//   Database errors -> 500 with an empty body; the server keeps running.
//
// Listen port: argv[1] if present (takes precedence, suite convention),
//              else PORT env var, else 8080.
//
// Environment variables:
//   PORT            listen port (default 8080; overridden by argv[1])
//   CP3_PG_HOST     PostgreSQL host   (default 127.0.0.1)
//   CP3_PG_PORT     PostgreSQL port   (default 5432)
//   CP3_PG_DB       PostgreSQL db     (default helloworld)
//   CP3_PG_USER     PostgreSQL user   (default postgres)
//   CP3_PG_PASSWORD PostgreSQL passwd (default postgres)
//   (assembled into a libpq conninfo string for DbClient::newPgClient)
//
// Build (Windows; verified with a vcpkg checkout at
// C:/Users/Krishnesh/dev/vcpkg after
//   vcpkg install drogon[postgres]:x64-mingw-static --host-triplet x64-mingw-static
// — this machine has no MSVC, so CMake defaults to Ninja + MinGW g++):
//   cmake -S benchmarks/industry/cases/tech-empower/postgres/cpp/drogon \
//         -B benchmarks/.cache/build/tech-empower-cpp-drogon \
//         -DCMAKE_PREFIX_PATH=C:/Users/Krishnesh/dev/vcpkg/installed/x64-mingw-static
//   cmake --build benchmarks/.cache/build/tech-empower-cpp-drogon --config Release
// (The runner passes exactly that prefix. On an MSVC machine use
// `vcpkg install drogon[postgres]:x64-windows` and the x64-windows prefix
// with -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
// -DVCPKG_TARGET_TRIPLET=x64-windows instead.)
// Run:
//   benchmarks/.cache/build/tech-empower-cpp-drogon/Release/tech-empower-cpp-drogon.exe [port]
//
// Deviation: this is the Drogon framework variant (Drogon HTTP server +
// Drogon ORM over libpq, one pooled DbClient with one connection per worker); the
// dependency-free stdlib entry remains cpp/main.cpp. Queries within one
// request are issued sequentially (the next SELECT/UPDATE is sent from the
// previous query's callback), matching the stdlib entry's one-connection
// behaviour; all SQL uses bound parameters ($1, $2) for generated integers.
#include <drogon/drogon.h>
#include <drogon/orm/DbClient.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {
int connectionLimit() {
    const char* value = std::getenv("CP3_WORKERS");
    const int workers = value ? std::atoi(value) : 0;
    if (workers > 0) return workers;
    const auto cores = std::thread::hardware_concurrency();
    return cores ? static_cast<int>(cores) : 1;
}


using Callback = std::function<void(const drogon::HttpResponsePtr &)>;

drogon::orm::DbClientPtr g_dbClient;

// Spare strong references to g_dbClient, sized in main() right after the
// client is created. This works around a refcount race in this toolchain's
// libstdc++ (WinLibs/MinGW libstdc++-6.dll, configured without
// _GLIBCXX_ATOMIC_WORD_BUILTINS): shared_ptr decrements there go through
// the DLL's __exchange_and_add, which is a global mutex plus a plain
// load/store, while Drogon's DbClientImpl increments the same count word
// with a lock-free CAS in weak_ptr::lock() (called from its per-query idle
// callback on the DB loop threads). Mixing mutex-guarded and lock-free RMW
// on one word loses updates under concurrency (measured drift of about one
// lost increment per ~2000 query completions); with only the global
// reference held, the count eventually reaches zero and the DbClient is
// destroyed mid-run (all DB loop threads exit, later routes hang/refuse).
// Holding spare copies absorbs the drift for the process lifetime. This is
// only a mitigation for the toolchain bug; remove once libstdc++ is built
// with atomic-word builtins so decrements are also lock-free atomics.
std::vector<drogon::orm::DbClientPtr> g_dbClientSpareRefs;

constexpr const char *kSelectWorldSql = "SELECT id, randomnumber FROM world WHERE id = $1";
constexpr const char *kUpdateWorldSql = "UPDATE world SET randomnumber = $1 WHERE id = $2";
constexpr const char *kSelectFortunesSql = "SELECT id, message FROM fortune";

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

// Quote one libpq conninfo value when it contains whitespace, a quote or a
// backslash (single-quoted form, with \' and \\ escapes).
std::string connInfoValue(const std::string &value) {
    if (value.find_first_of(" '\\") == std::string::npos) return value;
    std::string out = "'";
    for (char c : value) {
        if (c == '\\' || c == '\'') out.push_back('\\');
        out.push_back(c);
    }
    out.push_back('\'');
    return out;
}

std::string pgConnInfo() {
    const std::string host = envOr("CP3_PG_HOST", "127.0.0.1");
    const int port = parsePortValue(envOr("CP3_PG_PORT", "5432"), 5432);
    const std::string db = envOr("CP3_PG_DB", "helloworld");
    const std::string user = envOr("CP3_PG_USER", "postgres");
    const std::string password = envOr("CP3_PG_PASSWORD", "postgres");
    return "host=" + connInfoValue(host) + " port=" + std::to_string(port) +
           " dbname=" + connInfoValue(db) + " user=" + connInfoValue(user) +
           " password=" + connInfoValue(password);
}

// ---------- random ----------

int randomInt(int lo, int hi) {  // inclusive both ends
    thread_local std::mt19937 rng([] {
        std::random_device rd;
        unsigned long long now = static_cast<unsigned long long>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count());
        unsigned long long s = static_cast<unsigned long long>(rd());
        s ^= (static_cast<unsigned long long>(rd()) << 32);
        s ^= now ^ (now >> 32);
        s ^= static_cast<unsigned long long>(
            std::hash<std::thread::id>{}(std::this_thread::get_id()));
        unsigned seed = static_cast<unsigned>(s ^ (s >> 32));
        return seed == 0 ? 1u : seed;
    }());
    std::uniform_int_distribution<int> dist(lo, hi);
    return dist(rng);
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

// Exactly-once response sink shared by the async DB callbacks of one request:
// the first respond()/fail500() wins, later ones are dropped.
struct Responder {
    explicit Responder(Callback &&cb) : callback(std::move(cb)) {}

    void respond(drogon::HttpStatusCode status, const char *contentType, std::string body) {
        Callback cb;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (finished) return;
            finished = true;
            cb = std::move(callback);
        }
        sendText(std::move(cb), status, contentType, std::move(body));
    }

    void fail500() { respond(drogon::k500InternalServerError, "text/plain", ""); }

    Callback callback;
    bool finished = false;
    std::mutex mutex;
};

// Accumulator for /queries and /updates: one world JSON
// object is appended per completed item; the array is flushed when `total`
// items are done.
struct WorldListState {
    std::shared_ptr<Responder> responder;
    int total = 1;
    int done = 0;
    bool failed = false;
    std::string body = "[";
    std::mutex mutex;

    // Append one world; returns true while more items remain to fetch.
    bool append(int id, int randomNumber) {
        std::lock_guard<std::mutex> lock(mutex);
        if (failed) return false;
        if (done > 0) body += ",";
        body += "{\"id\":" + std::to_string(id) +
                ",\"randomNumber\":" + std::to_string(randomNumber) + "}";
        ++done;
        return done < total;
    }

    void finish() {
        std::string out;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (failed) return;
            out = body + "]";
        }
        responder->respond(drogon::k200OK, "application/json", std::move(out));
    }

    void fail() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            failed = true;
        }
        responder->fail500();
    }
};

std::string htmlEscape(const std::string &s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#x27;"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

// missing/invalid/<1 => 1, >500 => 500 (same clamping as the stdlib entry)
int clampedQueries(const drogon::HttpRequestPtr &request) {
    const std::string raw = request->getParameter("queries");
    if (raw.empty()) return 1;
    try {
        std::size_t pos = 0;
        long long v = std::stoll(raw, &pos);
        if (pos != raw.size()) return 1;
        if (v < 1) return 1;
        if (v > 500) return 500;
        return static_cast<int>(v);
    } catch (...) {
        return 1;
    }
}

// ---------- /queries and /updates chains (sequential per request) ----------

void nextQueryWorld(const std::shared_ptr<WorldListState> &state) {
    if (!g_dbClient) {
        state->fail();
        return;
    }
    const int id = randomInt(1, 10000);
    g_dbClient->execSqlAsync(
            kSelectWorldSql,
            [state](const drogon::orm::Result &result) {
                int rid = 0;
                int randomNumber = 0;
                try {
                    if (result.size() == 0) throw std::runtime_error("world row not found");
                    rid = result[0][0].as<int>();
                    randomNumber = result[0][1].as<int>();
                } catch (...) {
                    state->fail();
                    return;
                }
                if (state->append(rid, randomNumber)) {
                    nextQueryWorld(state);
                } else {
                    state->finish();
                }
            },
            [state](const std::exception_ptr &) { state->fail(); },
            id);
}

void nextUpdateWorld(const std::shared_ptr<WorldListState> &state) {
    if (!g_dbClient) {
        state->fail();
        return;
    }
    const int id = randomInt(1, 10000);
    g_dbClient->execSqlAsync(
            kSelectWorldSql,
            [state](const drogon::orm::Result &result) {
                int rid = 0;
                try {
                    if (result.size() == 0) throw std::runtime_error("world row not found");
                    rid = result[0][0].as<int>();
                } catch (...) {
                    state->fail();
                    return;
                }
                const int newNumber = randomInt(1, 10000);
                g_dbClient->execSqlAsync(
                        kUpdateWorldSql,
                        [state, rid, newNumber](const drogon::orm::Result &) {
                            if (state->append(rid, newNumber)) {
                                nextUpdateWorld(state);
                            } else {
                                state->finish();
                            }
                        },
                        [state](const std::exception_ptr &) { state->fail(); },
                        newNumber, rid);
            },
            [state](const std::exception_ptr &) { state->fail(); },
            id);
}

// ---------- handlers ----------

void handleDb(const drogon::HttpRequestPtr &request, Callback &&callback) {
    if (request->method() != drogon::Get) {
        notFound(request, std::move(callback));
        return;
    }
    auto responder = std::make_shared<Responder>(std::move(callback));
    if (!g_dbClient) {
        responder->fail500();
        return;
    }
    const int id = randomInt(1, 10000);
    g_dbClient->execSqlAsync(
            kSelectWorldSql,
            [responder](const drogon::orm::Result &result) {
                try {
                    if (result.size() == 0) throw std::runtime_error("world row not found");
                    const int rid = result[0][0].as<int>();
                    const int randomNumber = result[0][1].as<int>();
                    responder->respond(drogon::k200OK, "application/json",
                                       "{\"id\":" + std::to_string(rid) +
                                               ",\"randomNumber\":" +
                                               std::to_string(randomNumber) + "}");
                } catch (...) {
                    responder->fail500();
                }
            },
            [responder](const std::exception_ptr &) { responder->fail500(); },
            id);
}

void handleQueries(const drogon::HttpRequestPtr &request, Callback &&callback) {
    if (request->method() != drogon::Get) {
        notFound(request, std::move(callback));
        return;
    }
    auto state = std::make_shared<WorldListState>();
    state->responder = std::make_shared<Responder>(std::move(callback));
    state->total = clampedQueries(request);
    nextQueryWorld(state);
}

void handleUpdates(const drogon::HttpRequestPtr &request, Callback &&callback) {
    if (request->method() != drogon::Get) {
        notFound(request, std::move(callback));
        return;
    }
    auto state = std::make_shared<WorldListState>();
    state->responder = std::make_shared<Responder>(std::move(callback));
    state->total = clampedQueries(request);
    nextUpdateWorld(state);
}

void handleFortunes(const drogon::HttpRequestPtr &request, Callback &&callback) {
    if (request->method() != drogon::Get) {
        notFound(request, std::move(callback));
        return;
    }
    auto responder = std::make_shared<Responder>(std::move(callback));
    if (!g_dbClient) {
        responder->fail500();
        return;
    }
    g_dbClient->execSqlAsync(
            kSelectFortunesSql,
            [responder](const drogon::orm::Result &result) {
                struct Fortune {
                    int id;
                    std::string message;
                };
                std::vector<Fortune> fortunes;
                try {
                    fortunes.reserve(result.size() + 1);
                    for (std::size_t i = 0; i < result.size(); ++i) {
                        fortunes.push_back(Fortune{result[i][0].as<int>(),
                                                   result[i][1].as<std::string>()});
                    }
                } catch (...) {
                    responder->fail500();
                    return;
                }
                fortunes.push_back(Fortune{0, "Additional fortune added at request time."});
                std::sort(fortunes.begin(), fortunes.end(),
                          [](const Fortune &a, const Fortune &b) {
                              return a.message < b.message;
                          });

                std::string body =
                        "<!DOCTYPE html><html><head><title>Fortunes</title></head><body><table>"
                        "<tr><th>id</th><th>message</th></tr>";
                for (const auto &f : fortunes) {
                    body += "<tr><td>" + std::to_string(f.id) + "</td><td>" +
                            htmlEscape(f.message) + "</td></tr>";
                }
                body += "</table></body></html>";
                responder->respond(drogon::k200OK, "text/html; charset=utf-8", std::move(body));
            },
            [responder](const std::exception_ptr &) { responder->fail500(); });
}

}  // namespace

int main(int argc, char *argv[]) {
    const int port = listenPort(argc, argv);

#ifdef _WIN32
    WSADATA wsaData{};
    (void)WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif

    g_dbClient = drogon::orm::DbClient::newPgClient(pgConnInfo(), connectionLimit());
    // Absorb the libstdc++ refcount drift described at g_dbClientSpareRefs
    // (32768 copies cover tens of millions of query completions at the
    // measured drift rate, far beyond one benchmark run).
    g_dbClientSpareRefs.assign(32768, g_dbClient);

    auto &app = drogon::app();
    app.addListener("127.0.0.1", static_cast<uint16_t>(port))
            .setLogLevel(trantor::Logger::kWarn)
            .registerHandler(
                    "/db",
                    [](const drogon::HttpRequestPtr &request, Callback &&callback) {
                        handleDb(request, std::move(callback));
                    })
            .registerHandler(
                    "/queries",
                    [](const drogon::HttpRequestPtr &request, Callback &&callback) {
                        handleQueries(request, std::move(callback));
                    })
            .registerHandler(
                    "/fortunes",
                    [](const drogon::HttpRequestPtr &request, Callback &&callback) {
                        handleFortunes(request, std::move(callback));
                    })
            .registerHandler(
                    "/updates",
                    [](const drogon::HttpRequestPtr &request, Callback &&callback) {
                        handleUpdates(request, std::move(callback));
                    })
            .setDefaultHandler(notFound);

    std::printf("listening on http://127.0.0.1:%d\n", port);
    std::fflush(stdout);
    app.run();
    return 0;
}
