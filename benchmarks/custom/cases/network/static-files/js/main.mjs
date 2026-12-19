// static-files (js entry) -- node:http only. The file table is generated in
// memory at startup (the documented adaptation: generated content instead of
// disk files, so every language serves byte-identical bodies).
//
// Run: node main.mjs [port]        (default 8080)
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
// Binds 127.0.0.1 only. The raw request target is routed on (query removed),
// so a path containing ".." is a 404 here rather than being normalized onto
// a file.

import http from "node:http";

const port = Number(process.argv[2] ?? 8080);

// In-memory file table, built identically in every entry.
const HELLO = Buffer.from("hello from static\n", "utf8");
const DATA_BIN = Buffer.alloc(65536);
for (let i = 0; i < DATA_BIN.length; i++) {
  DATA_BIN[i] = (i * 31 + 7) % 256;
}
const OK = Buffer.from("ok", "utf8");
const NOT_FOUND = Buffer.from("not found", "utf8");

const server = http.createServer((req, res) => {
  // Consume any request body so a following request on this keep-alive
  // connection parses cleanly.
  req.on("data", () => {});
  req.on("error", () => {});
  req.on("end", () => {
    const path = (req.url ?? "").split("?")[0];

    let status = 404;
    let contentType = "text/plain";
    let body = NOT_FOUND;
    if (!path.includes("..") && req.method === "GET") {
      if (path === "/healthz") {
        status = 200;
        body = OK;
      } else if (path === "/static/hello.txt") {
        status = 200;
        body = HELLO;
      } else if (path === "/static/data.bin") {
        status = 200;
        contentType = "application/octet-stream";
        body = DATA_BIN;
      }
    }

    res.writeHead(status, {
      "Content-Type": contentType,
      "Content-Length": body.length,
    });
    res.end(body);
  });
});

server.listen(port, "127.0.0.1", () => {
  console.log(`listening on http://127.0.0.1:${port}`);
});
