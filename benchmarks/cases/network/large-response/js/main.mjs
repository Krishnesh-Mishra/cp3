// large-response (js entry) -- node:http only, zero dependencies.
//
// Run: node main.mjs [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /big      -> 200 application/octet-stream, Content-Length 1048576,
//                    body bytes b[i] = (i * 31 + 7) % 256 for i in 0..1048575
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. The 1 MiB body is generated once at startup.

import http from "node:http";

const port = Number(process.argv[2] ?? 8080);

const BODY_SIZE = 1048576;
const body = Buffer.alloc(BODY_SIZE);
for (let i = 0; i < BODY_SIZE; i++) {
  body[i] = (i * 31 + 7) % 256;
}

const server = http.createServer((req, res) => {
  const path = (req.url ?? "").split("?")[0];
  if (req.method === "GET" && path === "/healthz") {
    res.writeHead(200, { "Content-Type": "text/plain", "Content-Length": 2 });
    res.end("ok");
  } else if (req.method === "GET" && path === "/big") {
    res.writeHead(200, {
      "Content-Type": "application/octet-stream",
      "Content-Length": BODY_SIZE,
    });
    res.end(body);
  } else {
    res.writeHead(404, { "Content-Type": "text/plain", "Content-Length": 9 });
    res.end("not found");
  }
});

server.listen(port, "127.0.0.1", () => {
  console.log(`listening on http://127.0.0.1:${port}`);
});
