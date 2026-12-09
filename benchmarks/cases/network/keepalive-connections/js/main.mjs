// keepalive-connections (js entry) -- node:http only, standard library.
//
// Run: node main.mjs [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /count    -> 200 text/plain "<currently open client connections>"
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. node:http serves every connection on the event
// loop and loops over sequential keep-alive requests until the client
// closes. The shared counter is incremented on the server "connection"
// event and decremented on the socket "close" event; a /count response
// therefore includes its own connection. keepAliveTimeout is disabled
// (0) so an idle keep-alive connection stays open until the client
// closes it, matching the hand-rolled entries' loop-until-close.

import http from "node:http";

const port = Number(process.argv[2] ?? 8080);

let openConnections = 0;

const server = http.createServer(async (req, res) => {
  // Consume any request body so the connection can serve the next
  // sequential request cleanly.
  for await (const _chunk of req) {
    // discard
  }

  const path = (req.url ?? "").split("?")[0];
  let status = 404;
  let body = "not found";
  if (req.method === "GET" && path === "/healthz") {
    status = 200;
    body = "ok";
  } else if (req.method === "GET" && path === "/count") {
    status = 200;
    body = String(openConnections);
  }

  res.writeHead(status, {
    "Content-Type": "text/plain",
    "Content-Length": Buffer.byteLength(body),
  });
  res.end(body);
});

server.keepAliveTimeout = 0;

server.on("connection", (socket) => {
  openConnections += 1;
  socket.on("close", () => {
    openConnections -= 1;
  });
});

server.listen(port, "127.0.0.1", () => {
  console.log(`listening on http://127.0.0.1:${port}`);
});
