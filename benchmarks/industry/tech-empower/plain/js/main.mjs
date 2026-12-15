/*
 * TechEmpower FrameworkBenchmarks - Plain - Node.js (JavaScript) entry
 *
 * Routes (all GET, bound to 127.0.0.1:$PORT, PORT defaults to 8080):
 *   /plaintext         -> "Hello, World!"             (text/plain)
 *   /json              -> {"message":"Hello, World!"} (application/json)
 *   anything else      -> 404
 *
 * This is the PLAIN case: no database (no PostgreSQL, no Redis) and no
 * npm dependencies -- Node standard library only. The database-backed
 * siblings live in ../postgres/ and ../cache/ flavours of this case.
 *
 * Env (defaults):
 *   PORT=8080   (process.argv[2] wins over PORT)
 *
 * Run:
 *   node main.mjs   (Node >= 18, standard library only; no npm install needed)
 */

import http from 'node:http';

const PORT = parseInt(process.argv[2], 10) || parseInt(process.env.PORT ?? '8080', 10) || 8080;

function send(res, status, contentType, body) {
  res.writeHead(status, {
    'Content-Type': contentType,
    'Content-Length': Buffer.byteLength(body),
  });
  res.end(body);
}

const server = http.createServer((req, res) => {
  try {
    const url = new URL(req.url, `http://127.0.0.1:${PORT}`);
    const pathname = url.pathname;

    if (pathname === '/plaintext') {
      send(res, 200, 'text/plain', 'Hello, World!');
      return;
    }

    if (pathname === '/json') {
      send(res, 200, 'application/json', JSON.stringify({ message: 'Hello, World!' }));
      return;
    }

    res.writeHead(404, { 'Content-Length': 0 });
    res.end();
  } catch (err) {
    console.error(err);
    try {
      if (!res.headersSent) {
        res.writeHead(500, { 'Content-Length': 0 });
      }
      res.end();
    } catch {
      // Ignore: the connection is already gone.
    }
  }
});

server.listen(PORT, '127.0.0.1', () => {
  console.log(`Listening on 127.0.0.1:${PORT}`);
});
