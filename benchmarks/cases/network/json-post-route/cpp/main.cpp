// json-post-route (cpp entry) -- minimal hand-rolled HTTP/1.1 over sockets,
// no libraries beyond the platform sockets API (Winsock2 on Windows, BSD
// sockets elsewhere).
//
// Build:  g++ -std=c++20 -O2 -o json-post-route.exe main.cpp -lws2_32   (Windows)
//         g++ -std=c++20 -O2 -o json-post-route main.cpp                (POSIX)
// Run:    json-post-route.exe [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz -> 200 text/plain "ok"
//   POST /echo {"name":"<s>","score":<int>,"ok":<bool>}
//     -> 200 application/json {"name":"<s>","score":<score+1>,"ok":<bool>}
//     -> 400 text/plain "bad request" (missing / wrong-typed field)
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. One detached thread per connection, HTTP/1.1
// keep-alive: a connection stays open and serves requests until the client
// closes it or the peer errors. Request bodies are read fully per
// Content-Length before responding; anything already buffered past one
// request is carried over to the next. The JSON body is scanned by hand
// (no JSON library): "name" is a string without escapes, "score" an
// integer, "ok" true/false.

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

struct Parsed {
  std::string name;
  long long score = 0;
  bool ok = false;
  bool valid = false;
};

static void skipSpaces(const std::string& body, size_t& i) {
  while (i < body.size() && (body[i] == ' ' || body[i] == '\t' || body[i] == '\r' || body[i] == '\n')) {
    ++i;
  }
}

static bool parseString(const std::string& body, size_t& i, std::string& out) {
  if (i >= body.size() || body[i] != '"') return false;
  ++i;
  size_t start = i;
  while (i < body.size() && body[i] != '"') {
    if (body[i] == '\\') return false;
    ++i;
  }
  if (i >= body.size()) return false;
  out = body.substr(start, i - start);
  ++i;
  return true;
}

static bool parseInt(const std::string& body, size_t& i, long long& out) {
  long long sign = 1;
  if (i < body.size() && body[i] == '-') {
    sign = -1;
    ++i;
  }
  long long value = 0;
  size_t digits = 0;
  while (i < body.size() && body[i] >= '0' && body[i] <= '9') {
    value = value * 10 + (body[i] - '0');
    ++digits;
    ++i;
  }
  if (digits == 0) return false;
  out = sign * value;
  return true;
}

static bool parseBool(const std::string& body, size_t& i, bool& out) {
  if (body.compare(i, 4, "true") == 0) {
    out = true;
    i += 4;
    return true;
  }
  if (body.compare(i, 5, "false") == 0) {
    out = false;
    i += 5;
    return true;
  }
  return false;
}

static bool skipValue(const std::string& body, size_t& i) {
  if (i < body.size() && body[i] == '"') {
    std::string unused;
    return parseString(body, i, unused);
  }
  if (body.compare(i, 4, "true") == 0) {
    i += 4;
    return true;
  }
  if (body.compare(i, 5, "false") == 0) {
    i += 5;
    return true;
  }
  if (body.compare(i, 4, "null") == 0) {
    i += 4;
    return true;
  }
  size_t n = 0;
  while (i < body.size() && std::string("-0123456789.eE+").find(body[i]) != std::string::npos) {
    ++i;
    ++n;
  }
  return n > 0;
}

static Parsed parseBody(const std::string& body) {
  Parsed result;
  bool seenName = false;
  bool seenScore = false;
  bool seenOk = false;
  size_t i = 0;
  skipSpaces(body, i);
  if (i >= body.size() || body[i] != '{') return result;
  ++i;
  skipSpaces(body, i);
  if (i < body.size() && body[i] == '}') {
    ++i;
    skipSpaces(body, i);
    return result; // {} (or trailing junk) -- fields are missing, invalid
  }
  for (;;) {
    skipSpaces(body, i);
    std::string key;
    if (!parseString(body, i, key)) return result;
    skipSpaces(body, i);
    if (i >= body.size() || body[i] != ':') return result;
    ++i;
    skipSpaces(body, i);
    if (key == "name") {
      if (!parseString(body, i, result.name)) return result;
      seenName = true;
    } else if (key == "score") {
      if (!parseInt(body, i, result.score)) return result;
      seenScore = true;
    } else if (key == "ok") {
      if (!parseBool(body, i, result.ok)) return result;
      seenOk = true;
    } else {
      if (!skipValue(body, i)) return result;
    }
    skipSpaces(body, i);
    if (i < body.size() && body[i] == ',') {
      ++i;
      continue;
    }
    if (i < body.size() && body[i] == '}') {
      ++i;
      break;
    }
    return result;
  }
  skipSpaces(body, i);
  if (i != body.size()) return result;
  result.valid = seenName && seenScore && seenOk;
  return result;
}

static bool respond(socket_t client, int status, const std::string& reason,
                    const std::string& contentType, const std::string& body) {
  std::string response = "HTTP/1.1 " + std::to_string(status) + " " + reason + "\r\n" +
                         "Content-Type: " + contentType + "\r\n" +
                         "Content-Length: " + std::to_string(body.size()) + "\r\n" +
                         "Connection: keep-alive\r\n\r\n" + body;
  return send(client, response.data(), (int)response.size(), 0) > 0;
}

static void serveConnection(socket_t client) {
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
    std::string head = buffer.substr(0, end);
    size_t bodyStart = end + 4;

    // Request bodies are read fully per Content-Length before responding.
    size_t contentLength = 0;
    {
      std::istringstream lines(head);
      std::string line;
      std::getline(lines, line);  // request line
      while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string lower = line;
        for (char& c : lower) c = (char)std::tolower((unsigned char)c);
        const std::string prefix = "content-length:";
        if (lower.rfind(prefix, 0) == 0) {
          contentLength = (size_t)std::strtoull(lower.c_str() + prefix.size(), nullptr, 10);
        }
      }
    }
    while (buffer.size() < bodyStart + contentLength) {
      char chunk[4096];
      int n = recv(client, chunk, (int)sizeof(chunk), 0);
      if (n <= 0) {
        closeSocket(client);
        return;
      }
      buffer.append(chunk, (size_t)n);
      if (buffer.size() > 65536 + contentLength) {
        closeSocket(client);
        return;
      }
    }
    std::string body = buffer.substr(bodyStart, contentLength);
    buffer.erase(0, bodyStart + contentLength);

    std::string method, rawPath;
    std::istringstream firstLine(head.substr(0, head.find("\r\n")));
    firstLine >> method >> rawPath;
    std::string path = rawPath.substr(0, rawPath.find('?'));

    bool sent = false;
    if (method == "GET" && path == "/healthz") {
      sent = respond(client, 200, "OK", "text/plain", "ok");
    } else if (method == "POST" && path == "/echo") {
      Parsed parsed = parseBody(body);
      if (parsed.valid) {
        std::string out = "{\"name\":\"" + parsed.name + "\",\"score\":" +
                          std::to_string(parsed.score + 1) + ",\"ok\":" +
                          (parsed.ok ? "true" : "false") + "}";
        sent = respond(client, 200, "OK", "application/json", out);
      } else {
        sent = respond(client, 400, "Bad Request", "text/plain", "bad request");
      }
    } else {
      sent = respond(client, 404, "Not Found", "text/plain", "not found");
    }
    if (!sent) {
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
