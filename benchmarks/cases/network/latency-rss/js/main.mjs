// latency-rss (js entry) -- node:http only, zero dependencies.
//
// Run: node main.mjs [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /         -> 200 text/plain "health-server ok"
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. HTTP/1.1 keep-alive is node:http's default; the
// idle-connection timeout is disabled so the bench's persistent
// connections survive the whole soak untouched.
//
// Allocation discipline (this benchmark measures steady-state RSS over a
// long soak): the three bodies are module-level Buffers created once and
// handed to res.end() verbatim on every request -- no per-request string
// or Buffer construction, no logs, no caches, nothing retained between
// requests. Content-Length is set explicitly from constants.

import http from "node:http";

const port = Number(process.argv[2] ?? 8080);
if (!Number.isInteger(port) || port < 0 || port > 65535) {
  console.error(`invalid port: ${process.argv[2]}`);
  process.exit(2);
}

const BODY_OK = Buffer.from("ok");
const BODY_ROOT = Buffer.from("health-server ok");
const BODY_NOT_FOUND = Buffer.from("not found");

const server = http.createServer((req, res) => {
  // req.url is the raw request-target exactly as sent, so a query string
  // ("/healthz?x=1") does not match -- identical to the other entries.
  if (req.method === "GET" && req.url === "/healthz") {
    res.writeHead(200, { "Content-Type": "text/plain", "Content-Length": BODY_OK.length });
    res.end(BODY_OK);
  } else if (req.method === "GET" && req.url === "/") {
    res.writeHead(200, { "Content-Type": "text/plain", "Content-Length": BODY_ROOT.length });
    res.end(BODY_ROOT);
  } else {
    res.writeHead(404, { "Content-Type": "text/plain", "Content-Length": BODY_NOT_FOUND.length });
    res.end(BODY_NOT_FOUND);
  }
});

// Persistent bench connections must not be reaped mid-soak.
server.keepAliveTimeout = 0;
// One-shot tiny responses should not wait on Nagle + delayed ACK.
server.on("connection", (socket) => socket.setNoDelay(true));

server.listen(port, "127.0.0.1", () => {
  console.log(`listening on http://127.0.0.1:${port}`);
});
