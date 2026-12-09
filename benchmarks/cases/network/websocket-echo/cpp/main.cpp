// websocket-echo (cpp entry) -- hand-rolled RFC 6455 over platform sockets
// (Winsock2 on Windows, BSD sockets elsewhere). No third-party libraries.
//
// Build:  g++ -std=c++20 -O2 -o websocket-echo.exe main.cpp -lws2_32   (Windows)
//         g++ -std=c++20 -O2 -o websocket-echo main.cpp                (POSIX)
// Run:    websocket-echo [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz (plain HTTP, no upgrade) -> 200 text/plain "ok"
//   GET /ws with Upgrade: websocket + Sec-WebSocket-Key
//       -> 101 Switching Protocols (Upgrade: websocket, Connection: Upgrade,
//          Sec-WebSocket-Accept: base64(sha1(key + GUID))), then echo frames
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. One detached thread per connection.
//
// NOTE on SHA-1/base64: the C++ standard library has no SHA-1 and no base64,
// so both are hand-written below with the standard algorithm
// constants/rounds (SHA-1: initial values 0x67452301..., round constants
// 0x5A827999 / 0x6ED9EBA1 / 0x8F1BBCDC / 0xCA62C1D6; base64: standard
// alphabet with padding). The handshake/framing logic is hand-written
// identically to the other entries.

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

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
static const char* kGuid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

static const uint8_t OP_CONT = 0x0;
static const uint8_t OP_TEXT = 0x1;
static const uint8_t OP_BINARY = 0x2;
static const uint8_t OP_CLOSE = 0x8;
static const uint8_t OP_PING = 0x9;
static const uint8_t OP_PONG = 0xA;

// --- hand-written SHA-1 (FIPS 180-1) ------------------------------------------

static std::vector<uint8_t> sha1(const uint8_t* data, size_t len) {
  uint32_t h[5] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};
  std::vector<uint8_t> padded(data, data + len);
  uint64_t bitLen = (uint64_t)len * 8;
  padded.push_back(0x80);
  while (padded.size() % 64 != 56) padded.push_back(0);
  for (int i = 7; i >= 0; --i) padded.push_back((uint8_t)(bitLen >> (i * 8)));

  for (size_t block = 0; block < padded.size(); block += 64) {
    uint32_t w[80];
    for (int i = 0; i < 16; ++i) {
      const uint8_t* p = &padded[block + i * 4];
      w[i] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
    }
    for (int i = 16; i < 80; ++i) {
      uint32_t x = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
      w[i] = (x << 1) | (x >> 31);
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; ++i) {
      uint32_t f, k;
      if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999u; }
      else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1u; }
      else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
      else { f = b ^ c ^ d; k = 0xCA62C1D6u; }
      uint32_t temp = ((a << 5) | (a >> 27)) + f + e + k + w[i];
      e = d; d = c; c = (b << 30) | (b >> 2); b = a; a = temp;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
  }

  std::vector<uint8_t> out(20);
  for (int i = 0; i < 5; ++i)
    for (int j = 0; j < 4; ++j) out[i * 4 + j] = (uint8_t)(h[i] >> ((3 - j) * 8));
  return out;
}

// --- hand-written base64 (standard alphabet, with padding) ---------------------

static std::string base64Encode(const std::vector<uint8_t>& data) {
  static const char* kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  for (size_t i = 0; i < data.size(); i += 3) {
    size_t rem = data.size() - i;
    uint32_t triple = (uint32_t)data[i] << 16;
    if (rem > 1) triple |= (uint32_t)data[i + 1] << 8;
    if (rem > 2) triple |= (uint32_t)data[i + 2];
    out.push_back(kAlphabet[(triple >> 18) & 63]);
    out.push_back(kAlphabet[(triple >> 12) & 63]);
    out.push_back(rem > 1 ? kAlphabet[(triple >> 6) & 63] : '=');
    out.push_back(rem > 2 ? kAlphabet[triple & 63] : '=');
  }
  return out;
}

static std::string computeAccept(const std::string& key) {
  std::string input = key + kGuid;
  std::vector<uint8_t> digest = sha1((const uint8_t*)input.data(), input.size());
  return base64Encode(digest);
}

// --- buffered connection -------------------------------------------------------

struct Conn {
  socket_t sock;
  std::string buf;
  size_t pos = 0;

  bool fill() {
    if (pos > 0) { buf.erase(0, pos); pos = 0; }
    char chunk[8192];
    int n = recv(sock, chunk, (int)sizeof(chunk), 0);
    if (n <= 0) return false;
    buf.append(chunk, (size_t)n);
    return true;
  }

  bool readExact(size_t count, std::string& out) {
    while (buf.size() - pos < count) {
      if (!fill()) return false;
    }
    out.assign(buf.data() + pos, count);
    pos += count;
    return true;
  }

  bool readUntil(const std::string& marker, std::string& out) {
    for (;;) {
      size_t at = buf.find(marker, pos);
      if (at != std::string::npos) {
        out.assign(buf.data() + pos, at + marker.size() - pos);
        pos = at + marker.size();
        return true;
      }
      if (buf.size() - pos > 65536) return false;
      if (!fill()) return false;
    }
  }

  bool writeAll(const char* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
      int n = send(sock, data + sent, (int)(len - sent), 0);
      if (n <= 0) return false;
      sent += (size_t)n;
    }
    return true;
  }
  bool writeAll(const std::string& s) { return writeAll(s.data(), s.size()); }
};

static bool sendFrame(Conn& conn, uint8_t opcode, const std::string& payload) {
  std::string head;
  head.push_back((char)(0x80 | opcode));
  size_t n = payload.size();
  if (n < 126) {
    head.push_back((char)n);
  } else if (n < 65536) {
    head.push_back((char)126);
    head.push_back((char)((n >> 8) & 0xFF));
    head.push_back((char)(n & 0xFF));
  } else {
    head.push_back((char)127);
    for (int shift = 56; shift >= 0; shift -= 8) head.push_back((char)(((uint64_t)n >> shift) & 0xFF));
  }
  return conn.writeAll(head) && conn.writeAll(payload);
}

static void echoLoop(Conn& conn) {
  uint8_t fragOpcode = 0;
  std::string fragPayload;
  for (;;) {
    std::string head;
    if (!conn.readExact(2, head)) return;
    uint8_t b0 = (uint8_t)head[0];
    uint8_t b1 = (uint8_t)head[1];
    bool fin = (b0 & 0x80) != 0;
    uint8_t opcode = b0 & 0x0F;
    bool masked = (b1 & 0x80) != 0;
    uint64_t length = b1 & 0x7F;
    if (length == 126) {
      std::string ext;
      if (!conn.readExact(2, ext)) return;
      length = ((uint64_t)(uint8_t)ext[0] << 8) | (uint8_t)ext[1];
    } else if (length == 127) {
      std::string ext;
      if (!conn.readExact(8, ext)) return;
      length = 0;
      for (char ch : ext) length = (length << 8) | (uint8_t)ch;
    }
    std::string key;
    if (masked && !conn.readExact(4, key)) return;
    std::string payload;
    if (!conn.readExact((size_t)length, payload)) return;
    if (masked) {
      for (size_t i = 0; i < payload.size(); ++i) payload[i] = (char)(payload[i] ^ key[i % 4]);
    }

    if (opcode == OP_CLOSE) {
      sendFrame(conn, OP_CLOSE, payload);
      return;
    } else if (opcode == OP_PING) {
      if (!sendFrame(conn, OP_PONG, payload)) return;
      continue;
    } else if (opcode == OP_PONG) {
      continue;
    } else if (opcode == OP_CONT) {
      fragPayload += payload;
      if (!fin) continue;
      opcode = fragOpcode;
      payload = fragPayload;
      fragPayload.clear();
    } else if (opcode == OP_TEXT || opcode == OP_BINARY) {
      if (!fin) {
        fragOpcode = opcode;
        fragPayload = payload;
        continue;
      }
    } else {
      return;
    }
    if (!sendFrame(conn, opcode, payload)) return;
  }
}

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

static void respond(Conn& conn, int status, const char* reason, const char* body) {
  std::string response = "HTTP/1.1 " + std::to_string(status) + " " + reason +
                         "\r\nContent-Type: text/plain\r\nContent-Length: " +
                         std::to_string(std::strlen(body)) +
                         "\r\nConnection: close\r\n\r\n" + body;
  conn.writeAll(response);
}

static void handle(socket_t client) {
  Conn conn;
  conn.sock = client;
  std::string head;
  if (conn.readUntil("\r\n\r\n", head)) {
    std::istringstream stream(head);
    std::string line;
    std::string method, path;
    bool first = true;
    std::string upgrade, wsKey;
    bool hasKey = false;
    while (std::getline(stream, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (first) {
        std::istringstream firstLine(line);
        firstLine >> method >> path;
        first = false;
      } else {
        size_t colon = line.find(':');
        if (colon != std::string::npos) {
          std::string name = toLower(trim(line.substr(0, colon)));
          std::string value = trim(line.substr(colon + 1));
          if (name == "upgrade") upgrade = value;
          else if (name == "sec-websocket-key") { wsKey = value; hasKey = true; }
        }
      }
    }
    bool isWs = method == "GET" && path == "/ws" && toLower(upgrade) == "websocket" && hasKey;
    if (method == "GET" && path == "/healthz" && !isWs) {
      respond(conn, 200, "OK", "ok");
    } else if (isWs) {
      std::string response = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
                             "Connection: Upgrade\r\nSec-WebSocket-Accept: " +
                             computeAccept(wsKey) + "\r\n\r\n";
      if (conn.writeAll(response)) echoLoop(conn);
    } else {
      respond(conn, 404, "Not Found", "not found");
    }
  }
  closeSocket(client);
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
    std::thread(handle, client).detach();
  }
}
