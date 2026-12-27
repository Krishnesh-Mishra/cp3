/*
 * TechEmpower FrameworkBenchmarks - Postgres - Node.js (JavaScript) entry
 * (Express + cluster variant)
 *
 * Routes (all GET, bound to 127.0.0.1:$PORT, PORT defaults to 8080):
 *   /db                -> random World row as JSON                (application/json)
 *   /queries?queries=N -> N random World rows as a JSON array     (clamped 1..500, application/json)
 *   /fortunes          -> fortunes table as HTML                  (text/html; charset=utf-8)
 *   /updates?queries=N -> N random World row updates as JSON array (clamped 1..500, application/json)
 *
 * Pooling: PostgreSQL uses the industry `pg` package Pool (one
 * connection per worker process, created lazily by the pool), queried with
 * parameterized $1 statements.
 *
 * Env (defaults):
 *   PORT=8080 (process.argv[2] wins over PORT; see Port below)
 *   CP3_PG_HOST=127.0.0.1
 *   CP3_PG_PORT=5432
 *   CP3_PG_DB=helloworld
 *   CP3_PG_USER=postgres
 *   CP3_PG_PASSWORD=postgres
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
 *   node main.mjs [port]        (Node >= 18; express + pg from dependencies)
 *
 * Deviation:
 *   Express + cluster variant; the stdlib entry remains ../main.mjs.
 *   Cluster workers = one process per CPU (os.cpus().length,
 *   mirroring the cp3 entry's CPU count convention), each with its own pg
 *   Pool (one connection per worker). DB error -> 500 empty body; the worker keeps serving.
 */

import cluster from 'node:cluster';
import os from 'node:os';

import express from 'express';
import pg from 'pg';

const PORT = parseInt(process.argv[2], 10) || parseInt(process.env.PORT ?? '8080', 10) || 8080;
const PG_HOST = process.env.CP3_PG_HOST ?? '127.0.0.1';
const PG_PORT = parseInt(process.env.CP3_PG_PORT ?? '5432', 10) || 5432;
const PG_DB = process.env.CP3_PG_DB ?? 'helloworld';
const PG_USER = process.env.CP3_PG_USER ?? 'postgres';
const PG_PASSWORD = process.env.CP3_PG_PASSWORD ?? 'postgres';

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

function escapeHtml(value) {
  return String(value)
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;')
    .replace(/'/g, '&#x27;');
}

// `pg` returns rows as JS values (id/randomnumber are numbers, message a
// string); Number() keeps this identical for any driver representation.
function worldFromRow(row) {
  if (!row) {
    throw new Error('World row not found');
  }
  return {
    id: Number(row.id),
    randomNumber: Number(row.randomnumber),
  };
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

  const app = express();
  app.disable('x-powered-by');

  app.get('/db', async (req, res) => {
    try {
      const id = random1To10000();
      const { rows } = await pool.query(
        'SELECT id, randomnumber FROM world WHERE id=$1',
        [id],
      );
      const world = worldFromRow(rows[0]);
      res.type('application/json').status(200).send(JSON.stringify(world));
    } catch (err) {
      console.error(err);
      send500(res);
    }
  });

  app.get('/queries', async (req, res) => {
    try {
      const n = clampQueries(req.query.queries);
      const out = [];
      for (let i = 0; i < n; i++) {
        const id = random1To10000();
        const { rows } = await pool.query(
          'SELECT id, randomnumber FROM world WHERE id=$1',
          [id],
        );
        out.push(worldFromRow(rows[0]));
      }
      res.type('application/json').status(200).send(JSON.stringify(out));
    } catch (err) {
      console.error(err);
      send500(res);
    }
  });

  app.get('/fortunes', async (req, res) => {
    try {
      const { rows } = await pool.query('SELECT id, message FROM fortune');
      const list = rows.map((row) => ({
        id: Number(row.id),
        message: row.message ?? '',
      }));
      list.push({ id: 0, message: 'Additional fortune added at request time.' });
      list.sort((a, b) => (a.message < b.message ? -1 : a.message > b.message ? 1 : 0));
      const rowsHtml = list
        .map((fortune) => `<tr><td>${fortune.id}</td><td>${escapeHtml(fortune.message)}</td></tr>`)
        .join('');
      const body = `<!DOCTYPE html><html><head><title>Fortunes</title></head><body><table><tr><th>id</th><th>message</th></tr>${rowsHtml}</table></body></html>`;
      res.set('Content-Type', 'text/html; charset=utf-8');
      res.status(200).send(body);
    } catch (err) {
      console.error(err);
      send500(res);
    }
  });

  app.get('/updates', async (req, res) => {
    try {
      const n = clampQueries(req.query.queries);
      const out = [];
      for (let i = 0; i < n; i++) {
        const id = random1To10000();
        const { rows } = await pool.query(
          'SELECT id, randomnumber FROM world WHERE id=$1',
          [id],
        );
        worldFromRow(rows[0]);
        const newRandomNumber = random1To10000();
        await pool.query('UPDATE world SET randomnumber=$1 WHERE id=$2', [
          newRandomNumber,
          id,
        ]);
        out.push({ id, randomNumber: newRandomNumber });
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
