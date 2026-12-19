// static-files (cpp entry) -- minimal hand-rolled HTTP/1.1 over sockets, no
// libraries beyond the platform sockets API (Winsock2 on Windows, BSD sockets
// elsewhere). The file table is generated in memory at startup (the documented
// adaptation: generated content instead of disk files, so every language
// serves byte-identical bodies).
//
// Build:  g++ -std=c++20 -O3 -o static-files.exe main.cpp -lws2_32   (Windows)
//         g++ -std=c++20 -O3 -o static-files main.cpp                (POSIX)
// Run:    static-files.exe [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz          -> 200 text/plain "ok"
//   GET /static/hello.txt -> 200 text/plain "hello from static\n" (18 bytes)
//   GET /static/data.bin  -> 200 application/octet-stream, 65536 bytes,
//                            b[i] = (i * 31 + 7) % 256 for i in 0..65535
//   anything else (unknown path, unknown /static/ name, any path containing
//   "..", non-GET methods) -> 404 text/plain "not found". No directory
//   listing.
//
// Binds 127.0.0.1 only. One detached thread per connection, HTTP/1.1
// keep-alive: a connection stays open and serves requests until the client
// closes it or the peer errors. Request bodies (Content-Length) are consumed
// before responding so a following request on the same connection parses
// cleanly. Pipelined requests are not supported (the bench client never
// pipelines); anything already buffered past the headers is carried over to
// the next read.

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

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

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

// In-memory file table, built identically in every entry.
static const std::string kHello = "hello from static\n";
static std::vector<unsigned char> kDataBin;

static bool sendAll(socket_t client, const unsigned char* data, size_t size) {
  while (size > 0) {
    int n = send(client, (const char*)data, (int)std::min(size, (size_t)65536), 0);
    if (n <= 0) return false;
    data += n;
    size -= (size_t)n;
  }
  return true;
}

static std::string lowerCopy(const std::string& s) {
  std::string out = s;
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return (char)std::tolower(c); });
  return out;
}

static size_t contentLengthOf(const std::string& head) {
  std::string lower = lowerCopy(head);
  size_t at = lower.find("content-length:");
  if (at == std::string::npos) return 0;
  size_t i = at + 15;  // strlen("content-length:")
  while (i < head.size() && (head[i] == ' ' || head[i] == '\t')) ++i;
  long value = std::atol(head.c_str() + i);
  return value > 0 ? (size_t)value : 0;
}

static void respond(socket_t client) {
  std::string buffer;
  for (;;) {
    // Accumulate one request head plus its body (up to the blank line plus
    // Content-Length bytes); the client's next request arrives only after
    // this response, so no pipelining exists here.
    size_t end = std::string::npos;
    size_t bodyLength = 0;
    for (;;) {
      end = buffer.find("\r\n\r\n");
      if (end != std::string::npos) {
        bodyLength = contentLengthOf(buffer.substr(0, end + 4));
        if (buffer.size() >= end + 4 + bodyLength) break;
      }
      char chunk[4096];
      int n = recv(client, chunk, (int)sizeof(chunk), 0);
      if (n <= 0) {
        closeSocket(client);
        return;
      }
      buffer.append(chunk, (size_t)n);
      if (buffer.size() > (size_t)(1 << 20)) {
        closeSocket(client);
        return;
      }
    }
    std::string head = buffer.substr(0, end + 4);
    buffer.erase(0, end + 4 + bodyLength);

    std::string method, target;
    std::istringstream firstLine(head.substr(0, head.find("\r\n")));
    firstLine >> method >> target;
    std::string path = target.substr(0, target.find('?'));

    int status = 404;
    std::string reason = "Not Found";
    std::string contentType = "text/plain";
    const unsigned char* body = (const unsigned char*)"not found";
    size_t bodySize = 9;
    const bool traversal = path.find("..") != std::string::npos;
    if (!traversal && method == "GET" && path == "/healthz") {
      status = 200;
      reason = "OK";
      body = (const unsigned char*)"ok";
      bodySize = 2;
    } else if (!traversal && method == "GET" && path == "/static/hello.txt") {
      status = 200;
      reason = "OK";
      body = (const unsigned char*)kHello.data();
      bodySize = kHello.size();
    } else if (!traversal && method == "GET" && path == "/static/data.bin") {
      status = 200;
      reason = "OK";
      contentType = "application/octet-stream";
      body = kDataBin.data();
      bodySize = kDataBin.size();
    }

    std::string response = "HTTP/1.1 " + std::to_string(status) + " " + reason + "\r\n" +
                           "Content-Type: " + contentType + "\r\n" +
                           "Content-Length: " + std::to_string(bodySize) + "\r\n" +
                           "Connection: keep-alive\r\n\r\n";
    if (!sendAll(client, (const unsigned char*)response.data(), response.size()) ||
        !sendAll(client, body, bodySize)) {
      closeSocket(client);
      return;
    }
  }
}

int main(int argc, char** argv) {
  int port = argc > 1 ? std::atoi(argv[1]) : 8080;

  kDataBin.resize(65536);
  for (size_t i = 0; i < kDataBin.size(); ++i) {
    kDataBin[i] = (unsigned char)((i * 31 + 7) % 256);
  }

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
    std::thread(respond, client).detach();
  }
}
