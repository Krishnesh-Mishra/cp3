// latency-rss (cpp entry) -- hand-rolled HTTP/1.1 over sockets, stdlib only
// (Winsock2 on Windows, BSD sockets elsewhere). No framework, no packages.
//
// Build:  g++ -std=c++20 -O3 -o latency-rss-cpp.exe main.cpp -lws2_32   (Windows)
//         g++ -std=c++20 -O3 -o latency-rss-cpp main.cpp                (POSIX)
// Run:    latency-rss-cpp[.exe] [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /         -> 200 text/plain "health-server ok"
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. One detached thread per connection, HTTP/1.1
// keep-alive: a connection stays open and serves requests until the client
// closes it or the peer errors. Pipelined requests are not supported (the
// bench client never pipelines); bytes buffered past a request head are
// carried over to the next request on the same connection.
//
// Allocation discipline (this benchmark measures steady-state RSS over a
// long soak, so handlers must not retain per-request state): the three
// response byte strings are compile-time constants reused for every
// request; each connection reuses one fixed 8 KiB stack buffer for reads
// (no per-request heap allocation on the request or response path: the
// request line is matched in place, bodies up to Content-Length are
// skipped in the same buffer). Nothing grows with request count.

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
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

// The only three responses this server ever sends, prebuilt once.
static constexpr char kRespOk[] =
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: text/plain\r\n"
    "Content-Length: 2\r\n"
    "Connection: keep-alive\r\n"
    "\r\n"
    "ok";
static constexpr char kRespRoot[] =
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: text/plain\r\n"
    "Content-Length: 16\r\n"
    "Connection: keep-alive\r\n"
    "\r\n"
    "health-server ok";
static constexpr char kRespNotFound[] =
    "HTTP/1.1 404 Not Found\r\n"
    "Content-Type: text/plain\r\n"
    "Content-Length: 9\r\n"
    "Connection: keep-alive\r\n"
    "\r\n"
    "not found";

static bool sendAll(socket_t client, const char* data, size_t len) {
  while (len > 0) {
    int n = send(client, data, (int)len, 0);
    if (n <= 0) return false;
    data += n;
    len -= (size_t)n;
  }
  return true;
}

// Index of "\r\n\r\n" in buf[0..len), or -1. Requests are tiny; the linear
// scan touches only header bytes.
static long findHeadEnd(const char* buf, size_t len) {
  if (len < 4) return -1;
  for (size_t i = 0; i + 3 < len; ++i) {
    if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n') {
      return (long)(i + 4);
    }
  }
  return -1;
}

static bool rangeEq(const char* buf, size_t start, size_t len, const char* lit, size_t litLen) {
  return len == litLen && std::memcmp(buf + start, lit, len) == 0;
}

// Content-Length of the request in buf[0..headLen), matched
// case-insensitively at header-line starts; 0 when absent or unparsable.
// The bench client sends GETs with no body; this only keeps a stray body
// from desynchronising the next request on a keep-alive connection.
static size_t contentLengthOf(const char* buf, size_t headLen) {
  static constexpr char kName[] = "content-length:";
  constexpr size_t kNameLen = sizeof(kName) - 1;
  for (size_t i = 0; i + kNameLen <= headLen; ++i) {
    if (i != 0 && buf[i - 1] != '\n') continue;  // line starts only
    bool match = true;
    for (size_t j = 0; j < kNameLen; ++j) {
      char c = buf[i + j];
      if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
      if (c != kName[j]) { match = false; break; }
    }
    if (!match) continue;
    size_t p = i + kNameLen;
    while (p < headLen && (buf[p] == ' ' || buf[p] == '\t')) ++p;
    size_t value = 0;
    bool any = false;
    while (p < headLen && buf[p] >= '0' && buf[p] <= '9') {
      value = value * 10 + (size_t)(buf[p] - '0');
      any = true;
      ++p;
    }
    return any ? value : 0;
  }
  return 0;
}

static void serveConnection(socket_t client) {
  int one = 1;
  // Small one-shot responses must not wait on Nagle + delayed ACK.
  setsockopt(client, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, (int)sizeof(one));

  char buffer[8192];
  size_t len = 0;  // valid bytes in buffer[0..len), carried across requests

  for (;;) {
    long headEnd = findHeadEnd(buffer, len);
    while (headEnd < 0) {
      if (len == sizeof(buffer)) {  // header larger than the fixed buffer
        closeSocket(client);
        return;
      }
      int n = recv(client, buffer + len, (int)(sizeof(buffer) - len), 0);
      if (n <= 0) {
        closeSocket(client);
        return;
      }
      len += (size_t)n;
      headEnd = findHeadEnd(buffer, len);
    }

    const size_t bodyLen = contentLengthOf(buffer, (size_t)headEnd);
    const size_t total = (size_t)headEnd + bodyLen;
    if (total > sizeof(buffer)) {
      closeSocket(client);
      return;
    }
    while (len < total) {
      int n = recv(client, buffer + len, (int)(sizeof(buffer) - len), 0);
      if (n <= 0) {
        closeSocket(client);
        return;
      }
      len += (size_t)n;
    }

    // Request line: METHOD SP TARGET SP VERSION -- matched in place.
    size_t lineEnd = 0;
    while (lineEnd + 1 < (size_t)headEnd && !(buffer[lineEnd] == '\r' && buffer[lineEnd + 1] == '\n')) {
      ++lineEnd;
    }
    size_t sp1 = 0;
    while (sp1 < lineEnd && buffer[sp1] != ' ') ++sp1;
    size_t sp2 = sp1 + 1;
    while (sp2 < lineEnd && buffer[sp2] != ' ') ++sp2;

    const char* response = kRespNotFound;
    size_t responseLen = sizeof(kRespNotFound) - 1;
    if (sp2 < lineEnd || sp1 < lineEnd) {
      const bool isGet = rangeEq(buffer, 0, sp1, "GET", 3);
      const size_t targetStart = sp1 + 1;
      const size_t targetLen = sp2 > targetStart ? sp2 - targetStart : 0;
      if (isGet && rangeEq(buffer, targetStart, targetLen, "/healthz", 8)) {
        response = kRespOk;
        responseLen = sizeof(kRespOk) - 1;
      } else if (isGet && rangeEq(buffer, targetStart, targetLen, "/", 1)) {
        response = kRespRoot;
        responseLen = sizeof(kRespRoot) - 1;
      }
    }

    if (!sendAll(client, response, responseLen)) {
      closeSocket(client);
      return;
    }

    // Consume this request; anything past it (a pipelined next request)
    // shifts to the front of the same fixed buffer.
    if (total < len) std::memmove(buffer, buffer + total, len - total);
    len -= total;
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
  if (bind(server, (sockaddr*)&address, (int)sizeof(address)) != 0 || listen(server, 128) != 0) {
    std::fprintf(stderr, "bind/listen failed on port %d\n", port);
    return 1;
  }

  std::printf("listening on http://127.0.0.1:%d\n", port);
  std::fflush(stdout);

  for (;;) {
    socket_t client = accept(server, nullptr, nullptr);
    if (client == kInvalidSocket) continue;
    std::thread(serveConnection, client).detach();
  }
}
