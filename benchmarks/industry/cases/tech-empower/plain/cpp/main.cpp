// cp3 — TechEmpower FrameworkBenchmarks (plain) — C++ entry
//
// Routes (all GET, bind 127.0.0.1):
//   /plaintext               -> 200 text/plain "Hello, World!"
//   /json                    -> 200 application/json {"message":"Hello, World!"}
//   anything else            -> 404
//   non-GET on a known path  -> 405
//
// This is the PLAIN case: no database (no PostgreSQL, no Redis) and no
// external libraries -- a dependency-free HTTP server over raw sockets.
// The database-backed siblings live in ../postgres/ and ../cache/
// flavours of this case.
//
// Listen port: argv[1] if present (takes precedence, suite convention),
//              else PORT env var, else 8080.
//
// Environment variables:
//   PORT            listen port (default 8080; overridden by argv[1])
//
// Build (MinGW on Windows):
//   g++ -O2 -std=c++17 -pthread main.cpp -o app.exe -lws2_32
// Build (POSIX):
//   g++ -O2 -std=c++17 -pthread main.cpp -o app
// Run:
//   ./app [port]            (POSIX)
//   .\app.exe [port]        (Windows PowerShell; or $env:PORT=8080; .\app.exe)

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <cctype>
#include <string>
#include <thread>
#include <utility>

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <sys/types.h>
#  include <unistd.h>
#endif

namespace {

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

// ---------- HTTP helpers ----------

struct Response {
    int status = 200;
    std::string content_type = "text/plain";
    std::string body;
};

Response dispatch(const std::string& method, const std::string& target) {
    std::string path = target;
    std::size_t q = target.find('?');
    if (q != std::string::npos) {
        path = target.substr(0, q);
    }

    if (path != "/plaintext" && path != "/json") {
        return Response{404, "text/plain", ""};
    }
    if (method != "GET") {
        return Response{405, "text/plain", ""};
    }
    if (path == "/plaintext") {
        return Response{200, "text/plain", "Hello, World!"};
    }
    return Response{200, "application/json", "{\"message\":\"Hello, World!\"}"};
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

void handle_client(sock_t client) {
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
                resp = dispatch(method, target);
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
        std::thread([client] { handle_client(client); }).detach();
    }
}
