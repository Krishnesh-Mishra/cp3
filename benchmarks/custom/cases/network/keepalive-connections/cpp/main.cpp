// keepalive-connections (cpp entry) -- minimal hand-rolled HTTP/1.1 over
// sockets, no libraries beyond the platform sockets API (Winsock2 on
// Windows, BSD sockets elsewhere). Standard library only.
//
// Build:  g++ -std=c++20 -O2 -pthread -o keepalive-connections.exe main.cpp -lws2_32   (Windows)
//         g++ -std=c++20 -O2 -pthread -o keepalive-connections main.cpp                (POSIX)
// Run:    keepalive-connections.exe [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /count    -> 200 text/plain "<currently open client connections>"
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. One detached thread per accepted connection; the
// shared atomic counter is incremented on accept and decremented when the
// connection thread finishes (client close or socket error). Each thread
// loops reading sequential requests on its connection (HTTP/1.1
// keep-alive) until the client closes it, sends Connection: close, or the
// peer errors. Request bodies (per Content-Length) are consumed before the
// next request on the connection is parsed. Query strings are stripped
// from the request target before routing.

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <thread>

#ifdef _WIN32
using socket_t = SOCKET;
static void closeSocket(socket_t s) { closesocket(s); }
static bool initSocketLayer() {
  WSADATA wsa;
  return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
}
#else
using socket_t = int;
static void closeSocket(socket_t s) { close(s); }
static bool initSocketLayer() { return true; }
#endif

static const socket_t kInvalidSocket = (socket_t)(-1);

static std::atomic<long long> g_openConnections{0};

static std::string toLower(std::string s) {
  for (char& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}
static std::string trim(const std::string& s) {
  size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return "";
  size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

// Decrements the shared counter exactly once, however the connection ends.
struct ConnGuard {
  ~ConnGuard() { g_openConnections.fetch_sub(1, std::memory_order_relaxed); }
};

static void serveConnection(socket_t client) {
  ConnGuard guard;
  std::string buffer;
  for (;;) {
    // Accumulate one full request (head + Content-Length body).
    size_t end = buffer.find("\r\n\r\n");
    long long contentLength = 0;
    while (end == std::string::npos) {
      char chunk[4096];
      int n = recv(client, chunk, (int)sizeof(chunk), 0);
      if (n <= 0) {
        closeSocket(client);
        return;
      }
      buffer.append(chunk, (size_t)n);
      end = buffer.find("\r\n\r\n");
      if (buffer.size() > 65536) {
        closeSocket(client);
        return;
      }
    }
    // Parse headers once the head is complete (body may still be arriving).
    std::string head = buffer.substr(0, end);
    std::string method, target, version;
    {
      std::istringstream firstLine(head.substr(0, head.find("\r\n")));
      firstLine >> method >> target >> version;
    }
    std::string connectionHeader;
    {
      std::istringstream lines(head);
      std::string line;
      std::getline(lines, line);  // request line
      while (std::getline(lines, line)) {
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string name = toLower(trim(line.substr(0, colon)));
        std::string value = trim(line.substr(colon + 1));
        if (name == "content-length") {
          contentLength = std::atoll(value.c_str());
          if (contentLength < 0) contentLength = 0;
        } else if (name == "connection") {
          connectionHeader = toLower(value);
        }
      }
    }
    size_t total = end + 4 + (size_t)contentLength;
    while (buffer.size() < total) {
      char chunk[4096];
      int n = recv(client, chunk, (int)sizeof(chunk), 0);
      if (n <= 0) {
        closeSocket(client);
        return;
      }
      buffer.append(chunk, (size_t)n);
      if (buffer.size() > 65536 + (size_t)contentLength) {
        closeSocket(client);
        return;
      }
    }
    buffer.erase(0, total);

    std::string path = target;
    size_t q = path.find('?');
    if (q != std::string::npos) path = path.substr(0, q);

    bool keepAlive;
    if (version == "HTTP/1.0") {
      keepAlive = connectionHeader.find("keep-alive") != std::string::npos;
    } else {
      keepAlive = connectionHeader.find("close") == std::string::npos;
    }

    int status = 404;
    std::string reason = "Not Found";
    std::string body = "not found";
    if (method == "GET" && path == "/healthz") {
      status = 200;
      reason = "OK";
      body = "ok";
    } else if (method == "GET" && path == "/count") {
      status = 200;
      reason = "OK";
      body = std::to_string(g_openConnections.load(std::memory_order_relaxed));
    }

    std::string response = "HTTP/1.1 " + std::to_string(status) + " " + reason + "\r\n" +
                           "Content-Type: text/plain\r\n" +
                           "Content-Length: " + std::to_string(body.size()) + "\r\n" +
                           "Connection: " + (keepAlive ? "keep-alive" : "close") + "\r\n\r\n" + body;
    if (send(client, response.data(), (int)response.size(), 0) <= 0) {
      closeSocket(client);
      return;
    }
    if (!keepAlive) {
      closeSocket(client);
      return;
    }
  }
}

int main(int argc, char** argv) {
  int port = argc > 1 ? std::atoi(argv[1]) : 8080;

  if (!initSocketLayer()) {
    std::fprintf(stderr, "socket layer init failed\n");
    return 1;
  }

  socket_t server = socket(AF_INET, SOCK_STREAM, 0);
  if (server == kInvalidSocket) {
    std::fprintf(stderr, "socket() failed\n");
    return 1;
  }
  int reuse = 1;
  setsockopt(server, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, (int)sizeof(reuse));

  sockaddr_in address;
  address.sin_family = AF_INET;
  address.sin_port = htons((unsigned short)port);
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // 127.0.0.1
  if (bind(server, (sockaddr*)&address, (int)sizeof(address)) != 0 || listen(server, 4096) != 0) {
    std::fprintf(stderr, "bind/listen failed on port %d\n", port);
    return 1;
  }

  std::printf("listening on http://127.0.0.1:%d\n", port);
  std::fflush(stdout);

  for (;;) {
    socket_t client = accept(server, nullptr, nullptr);
    if (client == kInvalidSocket) continue;
    g_openConnections.fetch_add(1, std::memory_order_relaxed);
    std::thread(serveConnection, client).detach();
  }
}
