// large-response (cpp entry) -- minimal hand-rolled HTTP/1.1 over sockets,
// no libraries beyond the platform sockets API (Winsock2 on Windows, BSD
// sockets elsewhere).
//
// Build:  g++ -std=c++20 -O3 -o large-response.exe main.cpp -lws2_32   (Windows)
//         g++ -std=c++20 -O3 -o large-response main.cpp                (POSIX)
// Run:    large-response.exe [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /big      -> 200 application/octet-stream, Content-Length 1048576,
//                    body bytes b[i] = (i * 31 + 7) % 256 for i in 0..1048575
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. The 1 MiB body is generated once at startup. One
// detached thread per connection, HTTP/1.1 keep-alive: a connection stays
// open and serves requests until the client closes it or the peer errors;
// every send loops until the whole buffer is written.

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

#include <cstdint>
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

// The /big payload: b[i] = (i * 31 + 7) % 256 for i in 0..1048575, generated
// once at startup and shared read-only by every connection thread.
static const size_t kBodySize = 1048576;
static std::vector<uint8_t> g_body;

static bool sendAll(socket_t client, const void* data, size_t size) {
  const char* p = static_cast<const char*>(data);
  while (size > 0) {
    int n = send(client, p, (int)size, 0);
    if (n <= 0) return false;
    p += n;
    size -= (size_t)n;
  }
  return true;
}

static std::string pathOnly(const std::string& raw) {
  size_t q = raw.find('?');
  return q == std::string::npos ? raw : raw.substr(0, q);
}

static void respond(socket_t client) {
  std::string buffer;
  for (;;) {
    // Accumulate one request head (up to the blank line); the client's next
    // request arrives only after this response, so no pipelining exists here.
    size_t end = buffer.find("\r\n\r\n");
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
    std::string head = buffer.substr(0, end + 4);
    buffer.erase(0, end + 4);

    std::string method, rawPath;
    std::istringstream firstLine(head.substr(0, head.find("\r\n")));
    firstLine >> method >> rawPath;
    std::string path = pathOnly(rawPath);

    if (method == "GET" && path == "/healthz") {
      static const char* response =
          "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
          "Content-Length: 2\r\nConnection: keep-alive\r\n\r\nok";
      if (!sendAll(client, response, std::string(response).size())) {
        closeSocket(client);
        return;
      }
    } else if (method == "GET" && path == "/big") {
      static const char* header =
          "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n"
          "Content-Length: 1048576\r\nConnection: keep-alive\r\n\r\n";
      if (!sendAll(client, header, std::string(header).size()) ||
          !sendAll(client, g_body.data(), g_body.size())) {
        closeSocket(client);
        return;
      }
    } else {
      static const char* response =
          "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\n"
          "Content-Length: 9\r\nConnection: keep-alive\r\n\r\nnot found";
      if (!sendAll(client, response, std::string(response).size())) {
        closeSocket(client);
        return;
      }
    }
  }
}

int main(int argc, char** argv) {
  int port = argc > 1 ? std::atoi(argv[1]) : 8080;

  g_body.resize(kBodySize);
  for (size_t i = 0; i < kBodySize; ++i) {
    g_body[i] = (uint8_t)((i * 31 + 7) % 256);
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
