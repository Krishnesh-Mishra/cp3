// cp3 -- TechEmpower FrameworkBenchmarks (postgres) -- C++ Drogon entry
//
// Drogon framework variant of the C++ TechEmpower entry. The stdlib-only
// entry remains cpp/main.cpp; this file is the Drogon counterpart serving
// the identical route contract through Drogon's HTTP server and ORM
// (libpq-backed PostgreSQL DbClient).
//
// Routes (all GET, bind 127.0.0.1):
//   /cached-queries?queries=N -> 200 application/json [world, ...]; each
//                               randomNumber comes from Redis (key
//                               "world:<id>") when cached, falling back
//                               to PostgreSQL on a miss (then populating
//                               the cache); Redis errors are treated as
//                               misses, never request failures.
//   queries clamp: missing/invalid/<1 => 1, >500 => 500.
//   Database errors -> 500 with an empty body; the server keeps running.
//   Anything else -> 404.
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
//   CP3_REDIS_HOST  Redis host          (default 127.0.0.1)
//   CP3_REDIS_PORT  Redis port          (default 6379)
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
// Redis: this Drogon install was built without hiredis (vcpkg features
// core,orm,postgres), so drogon::nosql::RedisClient is only the skipped
// stub ("Redis is not supported by drogon") and no hiredis headers/libs
// exist to link -- /cached-queries therefore uses the minimal blocking
// RESP client below (pooled connections, sequential commands), not a fresh
// PG connection: PostgreSQL still comes from the DbClient pool.

// Socket headers first: on Windows winsock2.h must precede any windows.h
// pulled in by Drogon's headers (for the blocking Redis client below).
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

#include <drogon/drogon.h>
#include <drogon/orm/DbClient.h>

#include <chrono>
#include <condition_variable>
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

// Redis endpoint for /cached-queries (set from the environment in main()).
std::string g_redisHost = "127.0.0.1";
int g_redisPort = 6379;

constexpr const char *kSelectWorldSql = "SELECT id, randomnumber FROM world WHERE id = $1";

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

// ---------- minimal blocking Redis client (RESP inline GET/SET) ----------
//
// Why not drogon::nosql::RedisClient: the installed Drogon 1.9.14 was built
// without hiredis (features core,orm,postgres) -- libdrogon.a contains only
// RedisClientSkipped (logging "Redis is not supported by drogon, please
// install the hiredis library first") and the prefix has no hiredis
// headers/libs, so the async RedisClient API cannot be used without
// reinstalling vcpkg (out of scope for this entry).
//
// Tradeoff of this fallback: commands are executed with plain blocking
// Winsock/POSIX socket calls from whichever thread runs the handler or the
// previous DB callback. A call stalls that Drogon IO/DB thread until the
// reply arrives (sub-millisecond against a local Redis; bounded by the 2s
// socket timeouts otherwise). Drogon has multiple IO threads and the
// entries' /cached-queries chain is sequential by contract, so this is
// tolerable here and keeps the chain simple and exactly-once; a Trantor
// TcpClient async version (or rebuilding Drogon with the redis feature)
// would remove the stall at the cost of a much larger callback state
// machine mixing Redis and DB completions.
//
// One pooled instance checked out exclusively for each request,
// connected lazily on first use and used strictly sequentially by the
// chain, so no locking is needed. Every failure marks the client broken
// and is reported as a cache miss (getInt) / false (setInt) -- Redis
// errors never fail the HTTP request.

#ifdef _WIN32
using SocketHandle = SOCKET;
constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
#else
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;
#endif

void closeSocketHandle(SocketHandle socket) {
    if (socket == kInvalidSocket) return;
#ifdef _WIN32
    closesocket(socket);
#else
    ::close(socket);
#endif
}

bool parseIntStrict(const std::string &text, int &out) {
    try {
        std::size_t pos = 0;
        const long value = std::stol(text, &pos);
        if (pos != text.size()) return false;
        out = static_cast<int>(value);
        return true;
    } catch (...) {
        return false;
    }
}

class BlockingRedisClient {
  public:
    BlockingRedisClient(std::string host, int port)
            : host_(std::move(host)), port_(port) {}
    bool healthy() const { return !broken_; }
    ~BlockingRedisClient() { closeSocketHandle(socket_); }

    BlockingRedisClient(const BlockingRedisClient &) = delete;
    BlockingRedisClient &operator=(const BlockingRedisClient &) = delete;

    // GET key; on a hit stores the integer value and returns true. A nil
    // reply, a non-integer value, or any transport/protocol error returns
    // false (a miss); transport/protocol errors also break the client.
    bool getInt(const std::string &key, int &value) {
        if (broken_ || !ensureConnected()) return false;
        if (!sendAll("GET " + key + "\r\n")) return breakClient();
        std::string line;
        if (!recvLine(line)) return breakClient();
        if (line == "$-1") return false;  // nil: miss, client still healthy
        if (line.empty() || line[0] != '$') return breakClient();
        int length = 0;
        if (!parseIntStrict(line.substr(1), length) || length < 0) {
            return breakClient();
        }
        std::string raw;
        if (!recvExact(static_cast<std::size_t>(length) + 2, raw)) {
            return breakClient();
        }
        if (raw.size() >= 2) raw.resize(raw.size() - 2);  // trailing CRLF
        return parseIntStrict(raw, value);
    }

    // SET key value; true only on a "+…" reply. Errors break the client.
    bool setInt(const std::string &key, int value) {
        if (broken_ || !ensureConnected()) return false;
        if (!sendAll("SET " + key + " " + std::to_string(value) + "\r\n")) {
            return breakClient();
        }
        std::string line;
        if (!recvLine(line)) return breakClient();
        if (!line.empty() && line[0] == '+') return true;  // "+OK"
        return breakClient();
    }

  private:
    bool breakClient() {
        broken_ = true;
        return false;
    }

    bool ensureConnected() {
        if (broken_) return false;
        if (socket_ != kInvalidSocket) return true;
        addrinfo hints{};
        hints.ai_family = AF_INET;  // IPv4 only, like the other entries
        hints.ai_socktype = SOCK_STREAM;
        addrinfo *result = nullptr;
        const std::string portText = std::to_string(port_);
        if (getaddrinfo(host_.c_str(), portText.c_str(), &hints, &result) != 0 ||
            result == nullptr) {
            broken_ = true;
            return false;
        }
        for (addrinfo *ai = result; ai != nullptr; ai = ai->ai_next) {
            socket_ = ::socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
            if (socket_ == kInvalidSocket) continue;
            if (::connect(socket_, ai->ai_addr, static_cast<int>(ai->ai_addrlen)) == 0) {
                break;
            }
            closeSocketHandle(socket_);
            socket_ = kInvalidSocket;
        }
        freeaddrinfo(result);
        if (socket_ == kInvalidSocket) {
            broken_ = true;
            return false;
        }
#ifdef _WIN32
        DWORD timeoutMs = 2000;
        setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO,
                   reinterpret_cast<const char *>(&timeoutMs), sizeof(timeoutMs));
        setsockopt(socket_, SOL_SOCKET, SO_SNDTIMEO,
                   reinterpret_cast<const char *>(&timeoutMs), sizeof(timeoutMs));
#else
        timeval timeout{};
        timeout.tv_sec = 2;
        setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        setsockopt(socket_, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
#endif
        return true;
    }

    bool sendAll(const std::string &data) {
        std::size_t sent = 0;
        while (sent < data.size()) {
            const int n = ::send(socket_, data.data() + sent,
                                 static_cast<int>(data.size() - sent), 0);
            if (n <= 0) return false;
            sent += static_cast<std::size_t>(n);
        }
        return true;
    }

    bool fillBuffer() {
        char chunk[4096];
        const int n = ::recv(socket_, chunk, sizeof(chunk), 0);
        if (n <= 0) return false;
        buffer_.append(chunk, static_cast<std::size_t>(n));
        return true;
    }

    bool recvLine(std::string &line) {
        for (;;) {
            const std::size_t end = buffer_.find("\r\n");
            if (end != std::string::npos) {
                line = buffer_.substr(0, end);
                buffer_.erase(0, end + 2);
                return true;
            }
            if (!fillBuffer()) return false;
        }
    }

    bool recvExact(std::size_t count, std::string &out) {
        while (buffer_.size() < count) {
            if (!fillBuffer()) return false;
        }
        out = buffer_.substr(0, count);
        buffer_.erase(0, count);
        return true;
    }

    std::string host_;
    int port_;
    SocketHandle socket_ = kInvalidSocket;
    std::string buffer_;
    bool broken_ = false;
};

// Accumulator for /cached-queries: one world JSON
// object is appended per completed item; the array is flushed when `total`
// items are done.
std::mutex redisMutex;
std::condition_variable redisAvailable;
int redisBorrowed = 0;
std::vector<std::shared_ptr<BlockingRedisClient>> idleRedis;

struct WorldListState {
    std::shared_ptr<Responder> responder;
    // This request's blocking Redis connection, used sequentially by the chain.
    std::shared_ptr<BlockingRedisClient> redisClient;
    bool borrowed = false;
    int total = 1;
    int done = 0;
    bool failed = false;
    std::string body = "[";
    std::mutex mutex;

    ~WorldListState() {
        if (!borrowed) return;
        std::lock_guard<std::mutex> guard(redisMutex);
        if (redisClient && redisClient->healthy()) idleRedis.push_back(std::move(redisClient));
        else redisClient.reset();
        --redisBorrowed;
        redisAvailable.notify_one();
    }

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

// Sequential /cached-queries chain: blocking Redis GET -> (miss only) the
// pooled DbClient SELECT -> blocking Redis SET -> next item. Redis errors
// are misses (the client reports false and stays broken); only a missing
// DbClient/body-less row or a failed SELECT fails the request (500 via the
// state's responder).
void nextCachedWorld(const std::shared_ptr<WorldListState> &state) {
    const int id = randomInt(1, 10000);
    const std::string key = "world:" + std::to_string(id);
    int cached = 0;
    if (state->redisClient && state->redisClient->getInt(key, cached)) {
        if (state->append(id, cached)) {
            nextCachedWorld(state);
        } else {
            state->finish();
        }
        return;
    }
    if (!g_dbClient) {
        state->fail();
        return;
    }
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
                if (state->redisClient) {
                    // Best-effort cache fill; a Redis error is not a
                    // request error (mirrors the other entries).
                    state->redisClient->setInt(
                            "world:" + std::to_string(rid), randomNumber);
                }
                if (state->append(rid, randomNumber)) {
                    nextCachedWorld(state);
                } else {
                    state->finish();
                }
            },
            [state](const std::exception_ptr &) { state->fail(); },
            id);
}

// ---------- handlers ----------

void handleCachedQueries(const drogon::HttpRequestPtr &request, Callback &&callback) {
    if (request->method() != drogon::Get) {
        notFound(request, std::move(callback));
        return;
    }
    auto state = std::make_shared<WorldListState>();
    state->responder = std::make_shared<Responder>(std::move(callback));
    state->total = clampedQueries(request);
    {
        std::unique_lock<std::mutex> guard(redisMutex);
        redisAvailable.wait(guard, [] { return redisBorrowed < connectionLimit(); });
        ++redisBorrowed;
        state->borrowed = true;
        if (!idleRedis.empty()) {
            state->redisClient = std::move(idleRedis.back());
            idleRedis.pop_back();
        }
    }
    if (!state->redisClient) {
        state->redisClient = std::make_shared<BlockingRedisClient>(g_redisHost, g_redisPort);
    }
    nextCachedWorld(state);
}

}  // namespace

int main(int argc, char *argv[]) {
    const int port = listenPort(argc, argv);

#ifdef _WIN32
    WSADATA wsaData{};
    (void)WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif

    g_redisHost = envOr("CP3_REDIS_HOST", "127.0.0.1");
    g_redisPort = parsePortValue(envOr("CP3_REDIS_PORT", "6379"), 6379);

    g_dbClient = drogon::orm::DbClient::newPgClient(pgConnInfo(), connectionLimit());

    auto &app = drogon::app();
    app.addListener("127.0.0.1", static_cast<uint16_t>(port))
            // A blocking Redis call stalls its I/O thread. Match the other
            // Cache servers' ability to serve multiple requests concurrently.
            .setThreadNum(connectionLimit())
            .setLogLevel(trantor::Logger::kWarn)
            .registerHandler(
                    "/cached-queries",
                    [](const drogon::HttpRequestPtr &request, Callback &&callback) {
                        handleCachedQueries(request, std::move(callback));
                    })
            .setDefaultHandler(notFound);

    std::printf("listening on http://127.0.0.1:%d\n", port);
    std::fflush(stdout);
    app.run();
    return 0;
}
