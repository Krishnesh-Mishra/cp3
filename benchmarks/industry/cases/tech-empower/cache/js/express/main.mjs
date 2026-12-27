/*
 * TechEmpower FrameworkBenchmarks - Postgres - Node.js (JavaScript) entry
 * (Express + cluster variant)
 *
 * Routes (all GET, bound to 127.0.0.1:$PORT, PORT defaults to 8080):
 *   /cached-queries?queries=N -> like /queries, but each randomNumber comes from
 *                                Redis (key "world:<id>") when cached, falling back
 *                                to PostgreSQL on a miss (and then populating
 *                                the cache); Redis errors are treated as misses
 *                                (clamped 1..500, application/json)
 *   anything else            -> 404
 *
 * Pooling: PostgreSQL uses the industry `pg` package Pool (one
 * connection per worker process, created lazily by the pool), queried with
 * parameterized $1 statements. Redis uses the industry `redis`
 * (node-redis) package: one client per worker process, created at startup
 * from CP3_REDIS_HOST/PORT and shared by all handlers in that worker
 * (node-redis pipelines concurrent commands safely on the single event
 * loop, so no mutex/serialization is needed). Redis failures are
 * fail-soft: they degrade to a cache miss served from PostgreSQL.
 *
 * Env (defaults):
 *   PORT=8080 (process.argv[2] wins over PORT; see Port below)
 *   CP3_PG_HOST=127.0.0.1
 *   CP3_PG_PORT=5432
 *   CP3_PG_DB=helloworld
 *   CP3_PG_USER=postgres
 *   CP3_PG_PASSWORD=postgres
 *   CP3_REDIS_HOST=127.0.0.1
 *   CP3_REDIS_PORT=6379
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
 *   node main.mjs [port]        (Node >= 18; express + pg + redis from dependencies)
 *
 * Fail-soft Redis:
 *   The client error handler only logs to stderr; it never crashes the
 *   worker. The initial connect is raced against a short timeout and, on
 *   failure, the worker still listens (node-redis keeps reconnecting in
 *   the background with its default strategy). Every GET/SET is likewise
 *   raced against REDIS_TIMEOUT_MS (250 ms) and, when the client is not
 *   ready, skipped immediately, so a get() queued while reconnecting can
 *   never hang a request: errors/timeouts are treated as cache misses.
 *
 * Deviation:
 *   Express + cluster variant using the industry packages pg + redis;
 *   the stdlib entry remains ../main.mjs with its hand-rolled RESP client
 *   as the stdlib baseline. Cluster workers = one process per CPU
 *   (os.cpus().length, mirroring the cp3 entry's CPU count
 *   convention), each with its own pg Pool (one connection) and one node-redis
 *   client. DB error -> 500 empty body; the worker keeps serving.
 */

import cluster from 'node:cluster';
import os from 'node:os';

import express from 'express';
import pg from 'pg';
import { createClient } from 'redis';

const PORT = parseInt(process.argv[2], 10) || parseInt(process.env.PORT ?? '8080', 10) || 8080;
const PG_HOST = process.env.CP3_PG_HOST ?? '127.0.0.1';
const PG_PORT = parseInt(process.env.CP3_PG_PORT ?? '5432', 10) || 5432;
const PG_DB = process.env.CP3_PG_DB ?? 'helloworld';
const PG_USER = process.env.CP3_PG_USER ?? 'postgres';
const PG_PASSWORD = process.env.CP3_PG_PASSWORD ?? 'postgres';
const REDIS_HOST = process.env.CP3_REDIS_HOST ?? '127.0.0.1';
const REDIS_PORT = parseInt(process.env.CP3_REDIS_PORT ?? '6379', 10) || 6379;

// Bounds how long a Redis operation may stall a request before it is
// treated as a cache miss (fail-soft). The initial connect gets a little
// longer, but is still bounded so a dead Redis cannot delay listen().
const REDIS_TIMEOUT_MS = 250;
const REDIS_CONNECT_TIMEOUT_MS = 2000;

// Race a promise against a short timeout. Promise.race subscribes to the
// underlying promise, so a late rejection after a timeout win is handled
// (no unhandled rejection) and simply ignored by the caller.
function raceTimeout(promise, ms) {
  let timer = null;
  const timeout = new Promise((_, reject) => {
    timer = setTimeout(() => reject(new Error(`Redis operation timed out after ${ms}ms`)), ms);
  });
  return Promise.race([promise, timeout]).finally(() => clearTimeout(timer));
}

function random1To10000() {
  return 1 + Math.floor(Math.random() * 10000);
}

function clampQueries(raw) {
  let value = raw;
  if (Array.isArray(value)) value = value[0];
  if (value === undefined || value === null) return 1;
  if (typeof value !== 'string' && typeof value !== 'number') return 1;
  const parsed = Number(value);
  if (!Number.isFinite(parsed)) return 1;
  const n = Math.trunc(parsed);
  if (n < 1) return 1;
  if (n > 500) return 500;
  return n;
}

function send500(res) {
  try {
    if (!res.headersSent) {
      res.status(500);
    }
    res.end();
  } catch {
    // Ignore: the connection is already gone.
  }
}

if (cluster.isPrimary) {
  const workerCount = Number(process.env.CP3_WORKERS) || os.cpus().length;
  for (let i = 0; i < workerCount; i++) {
    cluster.fork({ ...process.env, PORT: String(PORT) });
  }
} else {
  // Industry `pg` connection pool: one connection in this worker,
  // created lazily; checkout blocks (via the pool) when exhausted.
  const pool = new pg.Pool({
    host: PG_HOST,
    port: PG_PORT,
    database: PG_DB,
    user: PG_USER,
    password: PG_PASSWORD,
    max: 1,
  });

  // Industry `redis` (node-redis) client: one per worker, shared by all
  // concurrent handlers in this worker. The error handler only logs to
  // stderr so Redis trouble never crashes the worker (fail-soft).
  const redis = createClient({
    socket: {
      host: REDIS_HOST,
      port: REDIS_PORT,
    },
  });
  redis.on('error', (err) => {
    console.error(`Redis client error (worker ${process.pid}): ${err?.message ?? err}`);
  });

  // Cache read: cached integer on a hit, null on a miss or any
  // Redis error/timeout/not-ready (fail-soft -> serve from Postgres).
  async function redisGet(key) {
    if (!redis || redis.isReady === false) return null;
    try {
      const value = await raceTimeout(redis.get(key), REDIS_TIMEOUT_MS);
      if (value === null || value === undefined) return null;
      const n = parseInt(value, 10);
      return Number.isFinite(n) ? n : null;
    } catch {
      return null;
    }
  }

  // Cache write: errors/timeouts/not-ready are swallowed (fail-soft).
  async function redisSet(key, value) {
    if (!redis || redis.isReady === false) return;
    try {
      await raceTimeout(redis.set(key, String(value)), REDIS_TIMEOUT_MS);
    } catch {
      // Ignore: populating the cache is best-effort only.
    }
  }

  // Connect before listening, but bounded: if Redis is unreachable at
  // startup, log and listen anyway. node-redis keeps using its default
  // reconnect strategy in the background, and handlers degrade to
  // Postgres via redisGet/redisSet above until/unless it connects.
  try {
    await raceTimeout(redis.connect(), REDIS_CONNECT_TIMEOUT_MS);
  } catch (err) {
    console.error(
      `Redis initially unavailable (worker ${process.pid}), continuing with Postgres fallback: ${err?.message ?? err}`,
    );
  }

  const app = express();
  app.disable('x-powered-by');

  app.get('/cached-queries', async (req, res) => {
    try {
      const n = clampQueries(req.query.queries);
      const out = [];
      for (let i = 0; i < n; i++) {
        const id = random1To10000();
        let randomNumber = await redisGet(`world:${id}`);
        if (randomNumber === null) {
          const { rows } = await pool.query(
            'SELECT randomnumber FROM world WHERE id=$1',
            [id],
          );
          if (!rows[0]) {
            throw new Error('World row not found');
          }
          randomNumber = Number(rows[0].randomnumber);
          await redisSet(`world:${id}`, randomNumber);
        }
        out.push({ id, randomNumber });
      }
      res.type('application/json').status(200).send(JSON.stringify(out));
    } catch (err) {
      console.error(err);
      send500(res);
    }
  });

  app.use((req, res) => {
    res.status(404).end();
  });

  // eslint-disable-next-line no-unused-vars -- Express error middleware signature.
  app.use((err, req, res, next) => {
    console.error(err);
    send500(res);
  });

  app.listen(PORT, '127.0.0.1', () => {
    console.log(`Listening on 127.0.0.1:${PORT} (worker ${process.pid})`);
  });
}
