// http-client-concurrent (cpp entry) -- no libraries beyond the
// platform sockets API (Winsock2 on Windows, BSD sockets elsewhere),
// exactly as the existing cpp network entries do; C++ std has no
// sockets or HTTP client.
//
// Build:  g++ -std=c++20 -O3 -o http-client-concurrent.exe main.cpp -lws2_32
//         (Windows; POSIX needs no extra library)
// Run:    http-client-concurrent.exe <port>
//         (the runner-owned mock server's port)
//
// Workload (identical in every language, see ../README.md):
//   REQUESTS=5000 GET /item?i=N requests, in waves of 256 concurrent
//   (launch 256 std::thread workers, join all, next wave).  chk(N) =
//   (N*31+7) % 1000003; the expected body is exactly
//   "item-<N>-<chk(N)>".  A mismatch or any error counts as a failure.
//   fold = sum(chk(N) for successes) % 1000000007.
//
// Output (two lines on full success):
//   <success count>
//   fold=<fold>
//   and, only when there were failures, a third line: ERR <failures>
//
// Mechanism: hand-framed HTTP/1.1 GET over a fresh socket per request
// (Connection: close); the response head is parsed for status and
// Content-Length and exactly that many body bytes are read and
// compared byte-for-byte.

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
#include <cstring>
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
static void shutdownSocketLayer() { WSACleanup(); }
#else
using socket_t = int;
static void closeSocket(socket_t s) { close(s); }
static bool initSocketLayer() { return true; }
static void shutdownSocketLayer() {}
#endif

static const socket_t kInvalidSocket = (socket_t)(-1);

static const long long kRequests = 5000;
static const long long kWave = 256;
static const long long kChkMod = 1000003;
static const long long kFoldMod = 1000000007;

static long long chk(long long n) { return (n * 31 + 7) % kChkMod; }

static bool sendAll(socket_t sock, const std::string& data) {
  size_t sent = 0;
  while (sent < data.size()) {
    int n = send(sock, data.data() + sent, (int)(data.size() - sent), 0);
    if (n <= 0) return false;
    sent += (size_t)n;
  }
  return true;
}

// Returns chk(n) on an exact validated response, -1 on any failure.
static long long one(int port, long long n) {
  socket_t sock = socket(AF_INET, SOCK_STREAM, 0);
  if (sock == kInvalidSocket) return -1;
#ifdef _WIN32
  DWORD timeoutMs = 10000;
  setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeoutMs,
             (int)sizeof(timeoutMs));
  setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, (const char*)&timeoutMs,
             (int)sizeof(timeoutMs));
#else
  struct timeval tv;
  tv.tv_sec = 10;
  tv.tv_usec = 0;
  setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, (int)sizeof(tv));
  setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, (int)sizeof(tv));
#endif

  sockaddr_in address;
  std::memset(&address, 0, sizeof(address));
  address.sin_family = AF_INET;
  address.sin_port = htons((unsigned short)port);
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // 127.0.0.1
  if (connect(sock, (sockaddr*)&address, (int)sizeof(address)) != 0) {
    closeSocket(sock);
    return -1;
  }

  std::string request = "GET /item?i=" + std::to_string(n) +
                        " HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                        "Connection: close\r\n\r\n";
  if (!sendAll(sock, request)) {
    closeSocket(sock);
    return -1;
  }

  // Read until the head is complete, Content-Length is known, and
  // that many body bytes have arrived.
  std::string buffer;
  long long result = -1;
  for (;;) {
    size_t headEnd = buffer.find("\r\n\r\n");
    if (headEnd != std::string::npos) {
      std::string head = buffer.substr(0, headEnd);
      bool statusOk = head.rfind("HTTP/1.1 200", 0) == 0;
      long long contentLength = -1;
      size_t pos = head.find("\r\n");
      while (pos != std::string::npos) {
        size_t lineEnd = head.find("\r\n", pos + 2);
        std::string line = head.substr(
            pos + 2, lineEnd == std::string::npos ? std::string::npos
                                                  : lineEnd - (pos + 2));
        std::string lower = line;
        for (char& c : lower) c = (char)std::tolower((unsigned char)c);
        const std::string prefix = "content-length:";
        if (lower.rfind(prefix, 0) == 0) {
          contentLength = std::atoll(lower.c_str() + prefix.size());
        }
        if (lineEnd == std::string::npos) break;
        pos = lineEnd;
      }
      if (contentLength < 0) break;
      size_t have = headEnd + 4;
      if (buffer.size() >= have + (size_t)contentLength) {
        std::string body = buffer.substr(have, (size_t)contentLength);
        std::string expected = "item-" + std::to_string(n) + "-" +
                               std::to_string(chk(n));
        if (statusOk && body == expected) result = chk(n);
        break;
      }
    }
    char chunk[4096];
    int got = recv(sock, chunk, (int)sizeof(chunk), 0);
    if (got <= 0) break;
    buffer.append(chunk, (size_t)got);
    if (buffer.size() > 65536) break;
  }
  closeSocket(sock);
  return result;
}

int main(int argc, char** argv) {
  int port = argc > 1 ? std::atoi(argv[1]) : 8080;
  if (!initSocketLayer()) {
    std::fprintf(stderr, "socket layer init failed\n");
    return 1;
  }

  long long count = 0;
  long long errs = 0;
  long long fold = 0;
  for (long long start = 0; start < kRequests; start += kWave) {
    long long end = std::min(start + kWave, kRequests);
    long long waveSize = end - start;
    std::vector<long long> values((size_t)waveSize, -1);
    std::vector<std::thread> workers;
    workers.reserve((size_t)waveSize);
    for (long long n = start; n < end; ++n) {
      workers.emplace_back([&values, port, n, start]() {
        values[(size_t)(n - start)] = one(port, n);
      });
    }
    for (auto& worker : workers) worker.join();
    for (long long value : values) {
      if (value >= 0) {
        ++count;
        fold = (fold + value) % kFoldMod;
      } else {
        ++errs;
      }
    }
  }

  std::printf("%lld\n", count);
  std::printf("fold=%lld\n", fold);
  if (errs > 0) std::printf("ERR %lld\n", errs);
  std::fflush(stdout);
  shutdownSocketLayer();
  return 0;
}
