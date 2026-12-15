/*
 * TechEmpower FrameworkBenchmarks - Plain - Node.js (JavaScript) entry
 * (Express + cluster variant)
 *
 * Routes (all GET, bound to 127.0.0.1:$PORT, PORT defaults to 8080):
 *   /plaintext         -> "Hello, World!"                         (text/plain)
 *   /json              -> {"message":"Hello, World!"}             (application/json)
 *   anything else      -> 404
 *
 * This is the PLAIN case: no database (no PostgreSQL, no Redis), so the
 * `pg` Pool and the RESP client from the database-backed siblings are
 * gone. Express + cluster variant; the stdlib entry remains ../main.mjs.
 *
 * Env (defaults):
 *   PORT=8080 (process.argv[2] wins over PORT; see Port below)
 *
 * Port:
 *   process.argv[2] > PORT env > 8080. The cluster primary reads it and
 *   passes it to workers via env (PORT) when forking, so all workers
 *   bind the same port through cluster.
 *
 * Build:
 *   npm install
 *
 * Run:
 *   node main.mjs [port]        (Node >= 18; express from dependencies)
 */

import cluster from 'node:cluster';
import os from 'node:os';

import express from 'express';

const PORT = parseInt(process.argv[2], 10) || parseInt(process.env.PORT ?? '8080', 10) || 8080;

if (cluster.isPrimary) {
  const workerCount = Math.max(1, os.cpus().length - 1);
  for (let i = 0; i < workerCount; i++) {
    cluster.fork({ ...process.env, PORT: String(PORT) });
  }
} else {
  const app = express();
  app.disable('x-powered-by');

  app.get('/plaintext', (req, res) => {
    res.set('Content-Type', 'text/plain');
    res.status(200).send('Hello, World!');
  });

  app.get('/json', (req, res) => {
    res.type('application/json').status(200).send(JSON.stringify({ message: 'Hello, World!' }));
  });

  app.use((req, res) => {
    res.status(404).end();
  });

  // eslint-disable-next-line no-unused-vars -- Express error middleware signature.
  app.use((err, req, res, next) => {
    console.error(err);
    try {
      if (!res.headersSent) {
        res.status(500);
      }
      res.end();
    } catch {
      // Ignore: the connection is already gone.
    }
  });

  app.listen(PORT, '127.0.0.1', () => {
    console.log(`Listening on 127.0.0.1:${PORT} (worker ${process.pid})`);
  });
}
