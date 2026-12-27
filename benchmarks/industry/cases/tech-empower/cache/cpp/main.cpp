// cp3 — TechEmpower FrameworkBenchmarks (postgres) — C++ entry
//
// Routes (all GET, bind 127.0.0.1):
//   /cached-queries?queries=N -> 200 application/json [world, ...]; each
//                               randomNumber comes from Redis (key
//                               "world:<id>") when cached, falling back
//                               to PostgreSQL on a miss (and then
//                               populating the cache); Redis errors are
//                               treated as misses. queries clamp:
//                               missing/invalid/<1 => 1, >500 => 500.
//   anything else            -> 404.
//
// Pooling: PostgreSQL connections are pooled (bounded pool of up to the worker count,
// created lazily; one checkout per DB-backed HTTP request, returned after
// use, discarded and replaced on error). Redis reuses up to the worker count.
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
//   CP3_REDIS_HOST  Redis host        (default 127.0.0.1)
//   CP3_REDIS_PORT  Redis port        (default 6379)
//
// Build (MinGW on Windows):
//   g++ -O2 -std=c++17 -pthread main.cpp -o app.exe -lws2_32
// Build (POSIX):
//   g++ -O2 -std=c++17 -pthread main.cpp -o app
// Run:
//   ./app [port]            (POSIX)
//   .\app.exe [port]        (Windows PowerShell; or $env:PORT=8080; .\app.exe)
//
// Deviation: NO libpq and no external libraries. PostgreSQL is spoken with a
// stdlib-only minimal wire-protocol client over a raw TCP socket, supporting
// only AuthenticationOk (trust) and cleartext password authentication.
// MD5/SCRAM/other auth methods throw a clear error; configure pg_hba.conf
// for trust or cleartext password auth. PostgreSQL connections come from a
// bounded pool (max worker count, blocking when exhausted - see PgPool below); Redis
// is reached with a minimal inline-command RESP client (GET/SET only).
// All SQL is static except internally generated
// integers (random ids/values, clamped counts) — never user strings.

#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <stdexcept>
#include <cctype>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
#else
#  include <arpa/inet.h>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <sys/types.h>
#  include <unistd.h>
#endif

namespace {
int connectionLimit() {
    const char* value = std::getenv("CP3_WORKERS");
    const int workers = value ? std::atoi(value) : 0;
    if (workers > 0) return workers;
    const auto cores = std::thread::hardware_concurrency();
    return cores ? static_cast<int>(cores) : 1;
}


#ifdef _WIN32
using sock_t = SOCKET;
const sock_t kInvalidSock = INVALID_SOCKET;
#else
using sock_t = int;
const sock_t kInvalidSock = -1;
#endif

[[noreturn]] void throw_errno(const std::string& what) {
#ifdef _WIN32
    throw std::runtime_error(what + ": Winsock error " + std::to_string(WSAGetLastError()));
#else
    throw std::runtime_error(what + ": " + std::strerror(errno));
#endif
}

void close_sock(sock_t& s) {
    if (s != kInvalidSock) {
#ifdef _WIN32
        closesocket(s);
#else
        close(s);
#endif
        s = kInvalidSock;
    }
}

void send_all_sock(sock_t s, const char* data, std::size_t len) {
    std::size_t sent = 0;
    while (sent < len) {
        int n = ::send(s, data + sent, static_cast<int>(len - sent), 0);
        if (n <= 0) throw_errno("send failed");
        sent += static_cast<std::size_t>(n);
    }
}

void send_all_sock(sock_t s, const std::string& data) {
    send_all_sock(s, data.data(), data.size());
}

void recv_exact_sock(sock_t s, char* buf, std::size_t len) {
    std::size_t got = 0;
    while (got < len) {
        int n = ::recv(s, buf + got, static_cast<int>(len - got), 0);
        if (n <= 0) {
            throw std::runtime_error("connection closed while reading from socket");
        }
        got += static_cast<std::size_t>(n);
    }
}

unsigned long current_pid() {
#ifdef _WIN32
    return static_cast<unsigned long>(GetCurrentProcessId());
#else
    return static_cast<unsigned long>(getpid());
#endif
}

// ---------- big-endian helpers (PostgreSQL wire protocol) ----------

void put_be32(std::string& out, std::int32_t v) {
    std::uint32_t u = static_cast<std::uint32_t>(v);
    out.push_back(static_cast<char>((u >> 24) & 0xffu));
    out.push_back(static_cast<char>((u >> 16) & 0xffu));
    out.push_back(static_cast<char>((u >> 8) & 0xffu));
    out.push_back(static_cast<char>(u & 0xffu));
}

std::int32_t get_be32(const std::string& s, std::size_t off) {
    if (off + 4 > s.size()) throw std::runtime_error("short PostgreSQL message");
    std::uint32_t u =
        (static_cast<std::uint32_t>(static_cast<unsigned char>(s[off])) << 24) |
        (static_cast<std::uint32_t>(static_cast<unsigned char>(s[off + 1])) << 16) |
        (static_cast<std::uint32_t>(static_cast<unsigned char>(s[off + 2])) << 8) |
        (static_cast<std::uint32_t>(static_cast<unsigned char>(s[off + 3])));
    return static_cast<std::int32_t>(u);
}

std::string format_pg_error(const std::string& payload) {
    std::string severity, code, message;
    std::size_t off = 0;
    while (off < payload.size()) {
        unsigned char field = static_cast<unsigned char>(payload[off++]);
        if (field == 0) break;
        if (off + 4 > payload.size()) break;
        std::int32_t flen = get_be32(payload, off);
        off += 4;
        if (flen < 0 || off + static_cast<std::size_t>(flen) > payload.size()) break;
        std::string val = payload.substr(off, static_cast<std::size_t>(flen));
        off += static_cast<std::size_t>(flen);
        if (field == 'S' || field == 'V') severity = val;
        else if (field == 'C') code = val;
        else if (field == 'M') message = val;
    }
    std::string out = "PostgreSQL error";
    if (!severity.empty()) out += " (" + severity + ")";
    if (!code.empty()) out += " [" + code + "]";
    out += ": ";
    out += message.empty() ? "unknown error" : message;
    return out;
}

// ---------- minimal PostgreSQL client (simple query protocol) ----------

struct PgConfig {
    std::string host;
    int port = 5432;
    std::string db;
    std::string user;
    std::string password;
};

class PgConnection {
  public:
    explicit PgConnection(const PgConfig& cfg) : cfg_(cfg) {
        try {
            sock_ = connect_tcp(cfg_.host, cfg_.port);
            send_startup();
            await_ready();
        } catch (...) {
            close_sock(sock_);
            throw;
        }
    }

    PgConnection(const PgConnection&) = delete;
    PgConnection& operator=(const PgConnection&) = delete;

    ~PgConnection() {
        if (sock_ != kInvalidSock) {
            try {
                std::string msg;
                msg.push_back('X');
                put_be32(msg, 4);
                send_all_sock(sock_, msg);
            } catch (...) {
                // Socket is going away anyway.
            }
            close_sock(sock_);
        }
    }

    // Simple Query: returns DataRows (each a list of column strings,
    // empty string for NULL). Throws with the server 'M' message on error.
    std::vector<std::vector<std::string>> query(const std::string& sql) {
        std::string msg;
        msg.push_back('Q');
        put_be32(msg, static_cast<std::int32_t>(4 + sql.size() + 1));
        msg += sql;
        msg.push_back('\0');
        send_all_sock(sock_, msg);

        std::vector<std::vector<std::string>> rows;
        for (;;) {
            PgMessage m = read_message();
            switch (m.type) {
                case 'D': rows.push_back(parse_data_row(m.payload)); break;
                case 'T':  // RowDescription
                case 'C':  // CommandComplete
                case 'N':  // NoticeResponse
                case 'S':  // ParameterStatus
                case 'K':  // BackendKeyData
                case 'I':  // EmptyQueryResponse
                case '2':  // BindComplete (not expected)
                case '1':  // ParseComplete (not expected)
                case '3':  // CloseComplete (not expected)
                    break;
                case 'E':
                    throw std::runtime_error(format_pg_error(m.payload));
                case 'Z':
                    return rows;
                default:
                    break;  // skip anything unexpected
            }
        }
    }

  private:
    struct PgMessage {
        char type = 0;
        std::string payload;  // length-field excluded, body only
    };

    static sock_t connect_tcp(const std::string& host, int port) {
        char port_str[16];
        std::snprintf(port_str, sizeof(port_str), "%d", port);

        addrinfo hints{};
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo* res = nullptr;
        int gai = getaddrinfo(host.c_str(), port_str, &hints, &res);
        if (gai != 0 || res == nullptr) {
            throw std::runtime_error("getaddrinfo failed for PostgreSQL host '" + host + "'");
        }
        sock_t s = kInvalidSock;
        for (addrinfo* rp = res; rp != nullptr; rp = rp->ai_next) {
            s = ::socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
            if (s == kInvalidSock) continue;
            if (::connect(s, rp->ai_addr, static_cast<int>(rp->ai_addrlen)) == 0) break;
            close_sock(s);
        }
        freeaddrinfo(res);
        if (s == kInvalidSock) {
            throw std::runtime_error("could not connect to PostgreSQL at " + host + ":" + port_str);
        }
        return s;
    }

    void send_startup() {
        std::string params;
        params += "user";
        params.push_back('\0');
        params += cfg_.user;
        params.push_back('\0');
        params += "database";
        params.push_back('\0');
        params += cfg_.db;
        params.push_back('\0');
        params.push_back('\0');

        std::string msg;
        put_be32(msg, static_cast<std::int32_t>(8 + params.size()));
        put_be32(msg, 196608);  // protocol 3.0
        msg += params;
        send_all_sock(sock_, msg);
    }

    void send_password_message() {
        std::string msg;
        msg.push_back('p');
        put_be32(msg, static_cast<std::int32_t>(4 + cfg_.password.size() + 1));
        msg += cfg_.password;
        msg.push_back('\0');
        send_all_sock(sock_, msg);
    }

    PgMessage read_message() {
        char type_buf[1];
        char len_buf[4];
        recv_exact_sock(sock_, type_buf, 1);
        recv_exact_sock(sock_, len_buf, 4);
        std::string len_str(len_buf, 4);
        std::int32_t len = get_be32(len_str, 0);
        if (len < 4) throw std::runtime_error("invalid PostgreSQL message length");
        std::string payload(static_cast<std::size_t>(len - 4), '\0');
        if (!payload.empty()) recv_exact_sock(sock_, &payload[0], payload.size());
        return PgMessage{type_buf[0], std::move(payload)};
    }

    void await_ready() {
        for (;;) {
            PgMessage m = read_message();
            switch (m.type) {
                case 'R': {
                    std::int32_t code = get_be32(m.payload, 0);
                    if (code == 0) {
                        // AuthenticationOk — keep reading until 'Z'.
                    } else if (code == 3) {
                        send_password_message();
                    } else {
                        throw std::runtime_error(
                            "unsupported PostgreSQL authentication method " +
                            std::to_string(code) +
                            ": only AuthenticationOk (trust) and cleartext password "
                            "authentication are supported by this minimal "
                            "wire-protocol client (no libpq, no MD5/SCRAM); "
                            "configure pg_hba.conf for trust or cleartext");
                    }
                    break;
                }
                case 'S':  // ParameterStatus
                case 'K':  // BackendKeyData
                case 'N':  // NoticeResponse
                    break;
                case 'E':
                    throw std::runtime_error(format_pg_error(m.payload));
                case 'Z':
                    return;
                default:
                    break;  // skip anything unexpected
            }
        }
    }

    static std::vector<std::string> parse_data_row(const std::string& payload) {
        // DataRow field count is Int16 (not Int32) per the wire protocol.
        if (payload.size() < 2) throw std::runtime_error("invalid DataRow column count");
        std::int32_t ncols = (static_cast<unsigned char>(payload[0]) << 8) |
                             static_cast<unsigned char>(payload[1]);
        std::size_t off = 2;
        std::vector<std::string> cols;
        cols.reserve(static_cast<std::size_t>(ncols));
        for (std::int32_t i = 0; i < ncols; ++i) {
            std::int32_t clen = get_be32(payload, off);
            off += 4;
            if (clen == -1) {
                cols.emplace_back();
            } else {
                if (clen < 0 || off + static_cast<std::size_t>(clen) > payload.size()) {
                    throw std::runtime_error("invalid DataRow column length");
                }
                cols.push_back(payload.substr(off, static_cast<std::size_t>(clen)));
                off += static_cast<std::size_t>(clen);
            }
        }
        return cols;
    }

    PgConfig cfg_;
    sock_t sock_ = kInvalidSock;
};

// ---------- PostgreSQL connection pool (max worker count, lazy, blocking) ----------
//
// PgConnection reads exactly-sized messages straight off its socket (no
// buffered reader state), so a pooled connection is just the object itself.
// checkout() blocks on the condition variable when all connections are
// in use; checkin() returns a healthy connection for reuse, discard()
// closes a failed one and frees a slot (the next checkout reconnects).

class PgPool {
  public:
    const int kMaxConnections = connectionLimit();

    explicit PgPool(PgConfig cfg) : cfg_(std::move(cfg)) {}

    std::unique_ptr<PgConnection> checkout() {
        {
            std::unique_lock<std::mutex> lk(mutex_);
            for (;;) {
                if (!idle_.empty()) {
                    std::unique_ptr<PgConnection> conn = std::move(idle_.back());
                    idle_.pop_back();
                    return conn;
                }
                if (created_ < kMaxConnections) {
                    ++created_;
                    break;
                }
                cv_.wait(lk);
            }
        }
        try {
            return std::make_unique<PgConnection>(cfg_);
        } catch (...) {
            {
                std::lock_guard<std::mutex> lk(mutex_);
                --created_;
            }
            cv_.notify_one();
            throw;
        }
    }

    void checkin(std::unique_ptr<PgConnection> conn) {
        if (!conn) {
            discard(std::move(conn));
            return;
        }
        {
            std::lock_guard<std::mutex> lk(mutex_);
            idle_.push_back(std::move(conn));
        }
        cv_.notify_one();
    }

    void discard(std::unique_ptr<PgConnection> conn) {
        conn.reset();  // ~PgConnection sends Terminate and closes the socket.
        {
            std::lock_guard<std::mutex> lk(mutex_);
            --created_;
        }
        cv_.notify_one();
    }

  private:
    PgConfig cfg_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::vector<std::unique_ptr<PgConnection>> idle_;
    int created_ = 0;
};

// ---------- minimal Redis client (inline commands, exclusive checkout) -------
//
// Speaks just enough RESP over a raw TCP socket for /cached-queries:
//   GET world:<id>        -> "$<len>\r\n<data>\r\n" or "$-1\r\n" (nil)
//   SET world:<id> <n>    -> "+OK\r\n" (simple string)
// Redis accepts these inline commands because keys/values contain no spaces.
// Any IO/protocol error throws; callers treat that as a cache miss.

struct RedisConfig {
    std::string host;
    int port = 6379;
};

class RedisConnection {
  public:
    RedisConnection(const RedisConfig& cfg) {
        sock_ = connect_tcp(cfg.host, cfg.port);
    }

    RedisConnection(const RedisConnection&) = delete;
    RedisConnection& operator=(const RedisConnection&) = delete;

    ~RedisConnection() { close_sock(sock_); }

    // Returns the cached integer, or nullopt on a miss / nil reply.
    std::optional<int> get_int(const std::string& key) {
        send_all_sock(sock_, "GET " + key + "\r\n");
        std::string line = read_line();
        if (line == "$-1") return std::nullopt;
        if (line.empty() || line[0] != '$') {
            throw std::runtime_error("unexpected Redis GET reply: " + line);
        }
        int len = parse_reply_int(line.substr(1));
        if (len < 0) {
            throw std::runtime_error("invalid Redis bulk length: " + line);
        }
        std::string data = read_exact(static_cast<std::size_t>(len) + 2);
        std::string value = data.substr(0, static_cast<std::size_t>(len));
        try {
            std::size_t pos = 0;
            int v = std::stoi(value, &pos);
            if (pos != value.size()) return std::nullopt;
            return v;
        } catch (...) {
            return std::nullopt;
        }
    }

    void set(const std::string& key, int value) {
        send_all_sock(sock_, "SET " + key + " " + std::to_string(value) + "\r\n");
        (void)read_line();  // "+OK" reply; contents intentionally ignored.
    }

  private:
    static int parse_reply_int(const std::string& s) {
        std::size_t pos = 0;
        int v = std::stoi(s, &pos);
        if (pos != s.size()) throw std::runtime_error("invalid Redis integer: " + s);
        return v;
    }

    static sock_t connect_tcp(const std::string& host, int port) {
        char port_str[16];
        std::snprintf(port_str, sizeof(port_str), "%d", port);

        addrinfo hints{};
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo* res = nullptr;
        int gai = getaddrinfo(host.c_str(), port_str, &hints, &res);
        if (gai != 0 || res == nullptr) {
            throw std::runtime_error("getaddrinfo failed for Redis host '" + host + "'");
        }
        sock_t s = kInvalidSock;
        for (addrinfo* rp = res; rp != nullptr; rp = rp->ai_next) {
            s = ::socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
            if (s == kInvalidSock) continue;
            if (::connect(s, rp->ai_addr, static_cast<int>(rp->ai_addrlen)) == 0) break;
            close_sock(s);
        }
        freeaddrinfo(res);
        if (s == kInvalidSock) {
            throw std::runtime_error("could not connect to Redis at " + host + ":" + port_str);
        }
#ifdef _WIN32
        DWORD timeout = 5000;
#else
        timeval timeout{5, 0};
#endif
        for (int option : {SO_RCVTIMEO, SO_SNDTIMEO}) {
            setsockopt(s, SOL_SOCKET, option, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
        }
        return s;
    }

    void fill_buffer() {
        char buf[4096];
        int n = ::recv(sock_, buf, static_cast<int>(sizeof(buf)), 0);
        if (n <= 0) throw std::runtime_error("Redis connection closed");
        buffer_.append(buf, static_cast<std::size_t>(n));
    }

    std::string read_line() {
        for (;;) {
            std::size_t end = buffer_.find("\r\n");
            if (end != std::string::npos) {
                std::string line = buffer_.substr(0, end);
                buffer_.erase(0, end + 2);
                return line;
            }
            fill_buffer();
        }
    }

    std::string read_exact(std::size_t len) {
        while (buffer_.size() < len) fill_buffer();
        std::string out = buffer_.substr(0, len);
        buffer_.erase(0, len);
        return out;
    }

    sock_t sock_ = kInvalidSock;
    std::string buffer_;
};

// ---------- env / config ----------

std::string env_or(const char* name, const char* fallback) {
    const char* v = std::getenv(name);
    return (v != nullptr && v[0] != '\0') ? std::string(v) : std::string(fallback);
}

int parse_port_value(const std::string& s, int fallback) {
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
int listen_port(int argc, char* argv[]) {
    if (argc > 1 && argv[1] != nullptr) {
        int p = parse_port_value(argv[1], -1);
        if (p != -1) return p;
    }
    return parse_port_value(env_or("PORT", "8080"), 8080);
}

PgConfig pg_config_from_env() {
    PgConfig cfg;
    cfg.host = env_or("CP3_PG_HOST", "127.0.0.1");
    cfg.port = parse_port_value(env_or("CP3_PG_PORT", "5432"), 5432);
    cfg.db = env_or("CP3_PG_DB", "helloworld");
    cfg.user = env_or("CP3_PG_USER", "postgres");
    cfg.password = env_or("CP3_PG_PASSWORD", "postgres");
    return cfg;
}

RedisConfig redis_config_from_env() {
    RedisConfig cfg;
    cfg.host = env_or("CP3_REDIS_HOST", "127.0.0.1");
    cfg.port = parse_port_value(env_or("CP3_REDIS_PORT", "6379"), 6379);
    return cfg;
}

// ---------- random ----------

int random_int(int lo, int hi) {  // inclusive both ends
    thread_local std::mt19937 rng([] {
        std::random_device rd;
        unsigned long long now = static_cast<unsigned long long>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count());
        unsigned long long s = static_cast<unsigned long long>(rd());
        s ^= (static_cast<unsigned long long>(rd()) << 32);
        s ^= now ^ (now >> 32);
        s ^= static_cast<unsigned long long>(current_pid()) * 2654435761ULL;
        s ^= static_cast<unsigned long long>(
            std::hash<std::thread::id>{}(std::this_thread::get_id()));
        unsigned seed = static_cast<unsigned>(s ^ (s >> 32));
        return seed == 0 ? 1u : seed;
    }());
    std::uniform_int_distribution<int> dist(lo, hi);
    return dist(rng);
}

// ---------- query-string helpers ----------

bool get_query_param(const std::string& query, const std::string& key, std::string& out) {
    std::size_t start = 0;
    while (start <= query.size()) {
        std::size_t amp = query.find('&', start);
        if (amp == std::string::npos) amp = query.size();
        std::string pair = query.substr(start, amp - start);
        std::size_t eq = pair.find('=');
        std::string k = (eq == std::string::npos) ? pair : pair.substr(0, eq);
        if (k == key) {
            out = (eq == std::string::npos) ? std::string() : pair.substr(eq + 1);
            return true;
        }
        if (amp == query.size()) break;
        start = amp + 1;
    }
    return false;
}

// missing/invalid/<1 => 1, >500 => 500
int clamped_queries_param(const std::string& query) {
    std::string raw;
    if (!get_query_param(query, "queries", raw) || raw.empty()) return 1;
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

// ---------- HTTP helpers ----------

struct Response {
    int status = 200;
    std::string content_type = "text/plain";
    std::string body;
};

int parse_db_int(const std::string& s) {
    if (s.empty()) throw std::runtime_error("empty integer value from PostgreSQL");
    std::size_t pos = 0;
    int v = std::stoi(s, &pos);
    if (pos != s.size()) throw std::runtime_error("invalid integer value from PostgreSQL: " + s);
    return v;
}

std::string world_json(int id, int random_number) {
    return "{\"id\":" + std::to_string(id) +
           ",\"randomNumber\":" + std::to_string(random_number) + "}";
}

Response dispatch(const std::string& method, const std::string& target, PgPool& pool,
                  const RedisConfig& redis_cfg) {
    if (method != "GET") {
        return Response{405, "text/plain", ""};
    }

    std::string path = target;
    std::string query;
    std::size_t q = target.find('?');
    if (q != std::string::npos) {
        path = target.substr(0, q);
        query = target.substr(q + 1);
    }

    if (path == "/cached-queries") {
        int n = clamped_queries_param(query);
        auto pg = pool.checkout();
        static std::mutex redis_mutex;
        static std::vector<std::unique_ptr<RedisConnection>> idle;
        std::unique_ptr<RedisConnection> redis;
        {
            std::lock_guard<std::mutex> guard(redis_mutex);
            if (!idle.empty()) {
                redis = std::move(idle.back());
                idle.pop_back();
            }
        }
        if (!redis) {
            try {
                redis = std::make_unique<RedisConnection>(redis_cfg);
            } catch (...) {
                // Fall back to PostgreSQL on connection failure.
            }
        }
        try {
            std::string body = "[";
            for (int i = 0; i < n; ++i) {
                int id = random_int(1, 10000);
                std::optional<int> cached;
                if (redis) {
                    try {
                        cached = redis->get_int("world:" + std::to_string(id));
                    } catch (...) {
                        redis.reset();
                        cached = std::nullopt;
                    }
                }
                int random_number = 0;
                if (cached.has_value()) {
                    random_number = *cached;
                } else {
                    std::string sql = "SELECT randomnumber FROM world WHERE id = " +
                                      std::to_string(id) + ";";
                    auto rows = pg->query(sql);
                    if (rows.empty() || rows[0].empty()) {
                        throw std::runtime_error("world row not found for id=" +
                                                 std::to_string(id));
                    }
                    random_number = parse_db_int(rows[0][0]);
                    if (redis) {
                        try {
                            redis->set("world:" + std::to_string(id), random_number);
                        } catch (...) {
                            redis.reset();
                        }
                    }
                }
                if (i > 0) body += ",";
                body += world_json(id, random_number);
            }
            body += "]";
            if (redis) {
                std::lock_guard<std::mutex> guard(redis_mutex);
                if (idle.size() < static_cast<std::size_t>(connectionLimit())) idle.push_back(std::move(redis));
            }
            pool.checkin(std::move(pg));
            return Response{200, "application/json", body};
        } catch (...) {
            pool.discard(std::move(pg));
            throw;
        }
    }
    return Response{404, "text/plain", ""};
}

const char* status_text(int status) {
    switch (status) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 500: return "Internal Server Error";
        default: return "OK";
    }
}

void send_response(sock_t s, const Response& resp, bool keep_alive) {
    std::string head = "HTTP/1.1 " + std::to_string(resp.status) + " " + status_text(resp.status) +
                       "\r\nContent-Type: " + resp.content_type +
                       "\r\nContent-Length: " + std::to_string(resp.body.size()) +
                       "\r\nConnection: " + (keep_alive ? "keep-alive" : "close") + "\r\n\r\n";
    send_all_sock(s, head);
    if (!resp.body.empty()) send_all_sock(s, resp.body);
}

bool parse_request_line(const std::string& header, std::string& method, std::string& target) {
    std::size_t line_end = header.find('\n');
    std::string line = (line_end == std::string::npos) ? header : header.substr(0, line_end);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::size_t sp1 = line.find(' ');
    if (sp1 == std::string::npos) return false;
    std::size_t sp2 = line.find(' ', sp1 + 1);
    if (sp2 == std::string::npos) return false;
    method = line.substr(0, sp1);
    target = line.substr(sp1 + 1, sp2 - sp1 - 1);
    return !method.empty() && !target.empty();
}

bool keep_http_connection(const std::string& header) {
    const std::size_t first_line = header.find("\r\n");
    if (first_line == std::string::npos || first_line < 9 ||
        header.compare(first_line - 9, 9, " HTTP/1.1") != 0) return false;
    for (std::size_t pos = first_line + 2; pos < header.size();) {
        const std::size_t end = header.find("\r\n", pos);
        if (end == std::string::npos || end == pos) break;
        std::string line = header.substr(pos, end - pos);
        for (char& c : line) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        const std::size_t colon = line.find(':');
        const auto name = line.substr(0, colon);
        if (name == "transfer-encoding") return false;
        if (colon != std::string::npos) {
            const std::size_t value_start = line.find_first_not_of(" \t", colon + 1);
            const std::size_t value_end = line.find_last_not_of(" \t");
            const auto value = value_start == std::string::npos ? "" :
                               line.substr(value_start, value_end - value_start + 1);
            if (name == "content-length" && value != "0") return false;
            if (name == "connection") {
                std::size_t start = 0;
                while (start < value.size()) {
                    const auto comma = value.find(',', start);
                    auto token = value.substr(start, comma == std::string::npos ? comma : comma - start);
                    token.erase(0, token.find_first_not_of(" \t"));
                    token.erase(token.find_last_not_of(" \t") + 1);
                    if (token == "close") return false;
                    if (comma == std::string::npos) break;
                    start = comma + 1;
                }
            }
        }
        pos = end + 2;
    }
    return true;
}

void handle_client(sock_t client, PgPool& pool, const RedisConfig& redis_cfg) {
#ifdef _WIN32
    DWORD receive_timeout = 30000;
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO,
               reinterpret_cast<const char*>(&receive_timeout), sizeof(receive_timeout));
#else
    timeval receive_timeout{30, 0};
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &receive_timeout, sizeof(receive_timeout));
#endif
    try {
        std::string pending;
        char buf[4096];
        for (;;) {
            std::size_t end = pending.find("\r\n\r\n");
            while (end == std::string::npos && pending.size() < 16384) {
                int n = ::recv(client, buf, static_cast<int>(sizeof(buf)), 0);
                if (n <= 0) break;
                pending.append(buf, static_cast<std::size_t>(n));
                end = pending.find("\r\n\r\n");
            }
            if (end == std::string::npos || end >= 16384) break;
            std::string header = pending.substr(0, end + 4);
            pending.erase(0, end + 4);
            std::string method, target;
            if (!parse_request_line(header, method, target)) {
                send_response(client, Response{400, "text/plain", ""}, false);
                break;
            }
            const bool keep_alive = keep_http_connection(header);
            Response resp;
            try {
                resp = dispatch(method, target, pool, redis_cfg);
            } catch (const std::exception& e) {
                std::cerr << "handler error: " << e.what() << '\n';
                resp = Response{500, "text/plain", ""};
            } catch (...) {
                resp = Response{500, "text/plain", ""};
            }
            send_response(client, resp, keep_alive);
            if (!keep_alive) break;
        }
    } catch (...) {
        // A closed or failed client socket cannot receive another response.
    }
    close_sock(client);
}

}  // namespace

int main(int argc, char* argv[]) {
#ifdef _WIN32
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::cerr << "WSAStartup failed\n";
        return 1;
    }
#else
    std::signal(SIGPIPE, SIG_IGN);
#endif

    const int port = listen_port(argc, argv);
    PgPool pool(pg_config_from_env());
    const RedisConfig redis_cfg = redis_config_from_env();

    sock_t server = ::socket(AF_INET, SOCK_STREAM, 0);
    if (server == kInvalidSock) {
        std::cerr << "socket creation failed\n";
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

#ifdef _WIN32
    char reuse = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#else
    int reuse = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#endif

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<unsigned short>(port));
    addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    if (::bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::cerr << "bind to 127.0.0.1:" << port << " failed\n";
        close_sock(server);
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }
    if (::listen(server, 128) != 0) {
        std::cerr << "listen failed\n";
        close_sock(server);
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    std::cerr << "listening on 127.0.0.1:" << port << '\n';
    for (;;) {
        sock_t client = ::accept(server, nullptr, nullptr);
        if (client == kInvalidSock) continue;
        std::thread([&pool, &redis_cfg, client] { handle_client(client, pool, redis_cfg); }).detach();
    }
}
