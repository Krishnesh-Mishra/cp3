/*
 * TechEmpower FrameworkBenchmarks - Postgres - Node.js (JavaScript) entry
 *
 * Routes (all GET, bound to 127.0.0.1:$PORT, PORT defaults to 8080):
 *   /cached-queries?queries=N -> like /queries, but each randomNumber comes from
 *                                Redis (key "world:<id>") when cached, falling back
 *                                to PostgreSQL on a miss (and then populating the
 *                                cache); Redis errors are treated as misses (clamped 1..500)
 *   anything else            -> 404
 *
 * Pooling: PostgreSQL connections are pooled (promise-based pool, max worker count,
 * created lazily; one checkout per DB-backed HTTP request held across that
 * request's sequential queries, returned after use, discarded on error,
 * blocking when exhausted). Redis reuses up to the worker count.
 *
 * Env (defaults):
 *   PORT=8080
 *   CP3_PG_HOST=127.0.0.1
 *   CP3_PG_PORT=5432
 *   CP3_PG_DB=helloworld
 *   CP3_PG_USER=postgres
 *   CP3_PG_PASSWORD=postgres
 *   CP3_REDIS_HOST=127.0.0.1
 *   CP3_REDIS_PORT=6379
 *
 * Run:
 *   node main.mjs   (Node v24, standard library only; no npm install needed)
 *
 * Deviation:
 *   No `pg` (or any npm) dependency is used. PostgreSQL is reached through a
 *   minimal wire-protocol client implemented directly on node:net. Only
 *   trust (AuthenticationOk) and cleartext-password authentication are
 *   supported - no TLS, MD5, or SCRAM. Connections are pooled (max worker count, see
 *   PgPool below) and queries on a checked-out connection are sequential.
 *   Redis is reached with a minimal inline-command RESP client (GET/SET).
 *   SQL strings are static except for internally generated random integers.
 */

import http from 'node:http';
import os from 'node:os';
import net from 'node:net';

const PORT = parseInt(process.argv[2], 10) || parseInt(process.env.PORT ?? '8080', 10) || 8080;
const PG_HOST = process.env.CP3_PG_HOST ?? '127.0.0.1';
const PG_PORT = parseInt(process.env.CP3_PG_PORT ?? '5432', 10) || 5432;
const PG_DB = process.env.CP3_PG_DB ?? 'helloworld';
const PG_USER = process.env.CP3_PG_USER ?? 'postgres';
const PG_PASSWORD = process.env.CP3_PG_PASSWORD ?? 'postgres';
const REDIS_HOST = process.env.CP3_REDIS_HOST ?? '127.0.0.1';
const REDIS_PORT = parseInt(process.env.CP3_REDIS_PORT ?? '6379', 10) || 6379;

function int32BE(value) {
  const buf = Buffer.alloc(4);
  buf.writeInt32BE(value, 0);
  return buf;
}

function parseErrorMessage(payload) {
  let message = '';
  let offset = 0;
  while (offset < payload.length) {
    const code = payload[offset++];
    if (code === 0) break;
    const end = payload.indexOf(0, offset);
    if (end === -1) break;
    const value = payload.toString('utf8', offset, end);
    if (String.fromCharCode(code) === 'M') {
      message = value;
    }
    offset = end + 1;
  }
  return message || 'PostgreSQL error';
}

function parseDataRow(payload) {
  const fieldCount = payload.readInt16BE(0);
  const row = [];
  let offset = 2;
  for (let i = 0; i < fieldCount; i++) {
    const len = payload.readInt32BE(offset);
    offset += 4;
    if (len === -1) {
      row.push(null);
    } else {
      row.push(payload.toString('utf8', offset, offset + len));
      offset += len;
    }
  }
  return row;
}

class PgClient {
  constructor() {
    this.socket = null;
    this.buffer = Buffer.alloc(0);
    this.rows = [];
    this.connectResolve = null;
    this.connectReject = null;
    this.queryResolve = null;
    this.queryReject = null;
  }

  startupMessage() {
    const params = Buffer.from(`user\0${PG_USER}\0database\0${PG_DB}\0\0`, 'utf8');
    return Buffer.concat([int32BE(params.length + 8), int32BE(196608), params]);
  }

  connect() {
    return new Promise((resolve, reject) => {
      this.connectResolve = resolve;
      this.connectReject = reject;
      this.socket = net.createConnection({ host: PG_HOST, port: PG_PORT }, () => {
        this.socket.write(this.startupMessage());
      });
      this.socket.on('data', (chunk) => {
        this.buffer = Buffer.concat([this.buffer, chunk]);
        this.drainMessages();
      });
      this.socket.on('error', (err) => this.fail(err));
      this.socket.on('close', () => {
        this.fail(new Error('PostgreSQL connection closed unexpectedly'));
      });
    });
  }

  fail(err) {
    if (this.connectReject) {
      const reject = this.connectReject;
      this.connectResolve = null;
      this.connectReject = null;
      reject(err);
      return;
    }
    if (this.queryReject) {
      const reject = this.queryReject;
      this.queryResolve = null;
      this.queryReject = null;
      this.rows = [];
      reject(err);
    }
  }

  drainMessages() {
    while (this.buffer.length >= 5) {
      const len = this.buffer.readInt32BE(1);
      if (len < 4) {
        const err = new Error(`Invalid PostgreSQL message length: ${len}`);
        this.fail(err);
        if (this.socket) this.socket.destroy();
        return;
      }
      const totalLength = 1 + len;
      if (this.buffer.length < totalLength) break;
      const type = String.fromCharCode(this.buffer[0]);
      const payload = this.buffer.subarray(5, totalLength);
      this.buffer = this.buffer.subarray(totalLength);
      this.handleMessage(type, payload);
    }
  }

  handleMessage(type, payload) {
    switch (type) {
      case 'R': {
        const authCode = payload.readInt32BE(0);
        if (authCode === 0) {
          break;
        }
        if (authCode === 3) {
          const password = Buffer.from(`${PG_PASSWORD}\0`, 'utf8');
          const message = Buffer.concat([Buffer.from('p'), int32BE(password.length + 4), password]);
          this.socket.write(message);
          break;
        }
        this.fail(new Error(`Unsupported PostgreSQL authentication method: ${authCode}`));
        break;
      }
      case 'D':
        if (this.queryResolve) {
          this.rows.push(parseDataRow(payload));
        }
        break;
      case 'E':
        this.fail(new Error(parseErrorMessage(payload)));
        break;
      case 'Z':
        if (this.connectResolve) {
          const resolve = this.connectResolve;
          this.connectResolve = null;
          this.connectReject = null;
          resolve();
        } else if (this.queryResolve) {
          const resolve = this.queryResolve;
          const rows = this.rows;
          this.queryResolve = null;
          this.queryReject = null;
          this.rows = [];
          resolve(rows);
        }
        break;
      case 'S':
      case 'K':
      case 'T':
      case 'C':
      case 'N':
        // 'S' ParameterStatus, 'K' BackendKeyData, 'T' RowDescription,
        // 'C' CommandComplete, 'N' NoticeResponse: skip.
        break;
      default:
        break;
    }
  }

  query(sql) {
    return new Promise((resolve, reject) => {
      if (!this.socket || this.socket.destroyed) {
        reject(new Error('PostgreSQL connection is not open'));
        return;
      }
      this.rows = [];
      this.queryResolve = resolve;
      this.queryReject = reject;
      const sqlBuffer = Buffer.from(`${sql}\0`, 'utf8');
      const message = Buffer.concat([Buffer.from('Q'), int32BE(sqlBuffer.length + 4), sqlBuffer]);
      this.socket.write(message);
    });
  }

  close() {
    if (!this.socket) return;
    this.fail(new Error('PostgreSQL connection closed'));
    const socket = this.socket;
    if (socket.destroyed || socket.writableEnded) {
      socket.destroy();
      return;
    }
    const message = Buffer.concat([Buffer.from('X'), int32BE(4)]);
    try {
      socket.write(message);
    } catch {
      // Ignore: the socket is being torn down either way.
    }
    socket.end();
  }
}

// Promise-based PostgreSQL connection pool (max worker count, lazy, blocking).
// checkout() hands out an idle client, creates a new one below the cap, or
// queues the caller until a checkin/discard frees capacity. checkin()
// returns a healthy client (or hands it straight to a waiter); discard()
// closes a failed client and lets a waiter create a replacement.
class PgPool {
  constructor(max) {
    this.max = max;
    this.idle = [];
    this.created = 0;
    this.waiters = [];
  }

  async checkout() {
    while (this.idle.length > 0) {
      const client = this.idle.pop();
      if (client.socket && !client.socket.destroyed) {
        return client;
      }
      this.created -= 1;
      try {
        client.close();
      } catch {
        // Ignore: already dead.
      }
    }
    if (this.created < this.max) {
      this.created += 1;
      const client = new PgClient();
      try {
        await client.connect();
        return client;
      } catch (err) {
        this.created -= 1;
        this.pump();
        throw err;
      }
    }
    return new Promise((resolve, reject) => {
      this.waiters.push({ resolve, reject });
    });
  }

  checkin(client) {
    if (this.waiters.length > 0) {
      const waiter = this.waiters.shift();
      waiter.resolve(client);
      return;
    }
    this.idle.push(client);
  }

  discard(client) {
    try {
      client.close();
    } catch {
      // Ignore: the socket is being torn down either way.
    }
    this.created -= 1;
    this.pump();
  }

  pump() {
    while (this.waiters.length > 0 && this.created < this.max) {
      const waiter = this.waiters.shift();
      this.created += 1;
      (async () => {
        const client = new PgClient();
        try {
          await client.connect();
          waiter.resolve(client);
        } catch (err) {
          this.created -= 1;
          waiter.reject(err);
          this.pump();
        }
      })();
    }
  }
}

const connectionLimit = Number(process.env.CP3_WORKERS) || os.cpus().length;
const pgPool = new PgPool(connectionLimit);

async function withPg(fn) {
  const client = await pgPool.checkout();
  try {
    const result = await fn(client);
    pgPool.checkin(client);
    return result;
  } catch (err) {
    pgPool.discard(client);
    throw err;
  }
}

// Minimal Redis client (inline commands over node:net) for /cached-queries:
//   GET world:<id>     -> "$<len>\r\n<data>\r\n" or "$-1\r\n" (nil)
//   SET world:<id> <n> -> "+OK\r\n" (simple string)
// Every failure marks the client broken and behaves as a cache miss.
const idleRedis = [];

class RedisClient {
  constructor() {
    this.socket = null;
    this.buffer = '';
    this.broken = false;
    this.cmdDone = null;
    this.connectResolve = null;
    this.connectReject = null;
  }

  static async connect() {
    const client = new RedisClient();
    await client.open();
    return client;
  }

  open() {
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.fail(new Error('Redis connect timeout'));
        try {
          if (this.socket) this.socket.destroy();
        } catch {
          // Ignore.
        }
      }, 2000);
      this.connectResolve = () => {
        clearTimeout(timer);
        resolve();
      };
      this.connectReject = (err) => {
        clearTimeout(timer);
        reject(err);
      };
      this.socket = net.createConnection({ host: REDIS_HOST, port: REDIS_PORT }, () => {
        if (this.connectResolve) {
          const done = this.connectResolve;
          this.connectResolve = null;
          this.connectReject = null;
          done();
        }
      });
      this.socket.on('data', (chunk) => {
        this.buffer += chunk.toString('utf8');
        this.tryParseReply();
      });
      this.socket.on('error', (err) => this.fail(err));
      this.socket.on('close', () => this.fail(new Error('Redis connection closed')));
    });
  }

  fail(err) {
    void err;
    this.broken = true;
    if (this.connectReject) {
      const reject = this.connectReject;
      this.connectResolve = null;
      this.connectReject = null;
      reject(err instanceof Error ? err : new Error('Redis connection failed'));
    }
    if (this.cmdDone) {
      const done = this.cmdDone;
      this.cmdDone = null;
      done(null);
    }
  }

  tryParseReply() {
    if (!this.cmdDone || this.buffer.length === 0) return;
    const first = this.buffer[0];
    if (first === '$') {
      const lineEnd = this.buffer.indexOf('\r\n');
      if (lineEnd === -1) return;
      const len = parseInt(this.buffer.slice(1, lineEnd), 10);
      if (!Number.isFinite(len)) {
        this.broken = true;
        const done = this.cmdDone;
        this.cmdDone = null;
        this.buffer = '';
        done(null);
        return;
      }
      if (len === -1) {
        this.buffer = this.buffer.slice(lineEnd + 2);
        const done = this.cmdDone;
        this.cmdDone = null;
        done(null);
        return;
      }
      const total = lineEnd + 2 + len + 2;
      if (this.buffer.length < total) return;
      const value = this.buffer.slice(lineEnd + 2, lineEnd + 2 + len);
      this.buffer = this.buffer.slice(total);
      const done = this.cmdDone;
      this.cmdDone = null;
      done(value);
      return;
    }
    if (first === '+' || first === '-' || first === ':') {
      const lineEnd = this.buffer.indexOf('\r\n');
      if (lineEnd === -1) return;
      const line = this.buffer.slice(1, lineEnd);
      this.buffer = this.buffer.slice(lineEnd + 2);
      const done = this.cmdDone;
      this.cmdDone = null;
      done(first === '-' ? null : line);
    }
  }

  command(payload) {
    if (this.broken || !this.socket || this.socket.destroyed) {
      return Promise.resolve(null);
    }
    return new Promise((resolve) => {
      const timer = setTimeout(() => {
        this.broken = true;
        if (this.cmdDone === done) this.cmdDone = null;
        try {
          this.socket.destroy();
        } catch {
          // Ignore.
        }
        resolve(null);
      }, 2000);
      const done = (value) => {
        clearTimeout(timer);
        resolve(value);
      };
      this.cmdDone = done;
      try {
        this.socket.write(payload);
      } catch {
        this.cmdDone = null;
        clearTimeout(timer);
        this.broken = true;
        resolve(null);
      }
    });
  }

  async getInt(key) {
    const value = await this.command(`GET ${key}\r\n`);
    if (value === null || value === undefined) return null;
    const n = parseInt(value, 10);
    return Number.isFinite(n) ? n : null;
  }

  async set(key, value) {
    await this.command(`SET ${key} ${value}\r\n`);
  }

  close() {
    this.broken = true;
    if (this.cmdDone) {
      const done = this.cmdDone;
      this.cmdDone = null;
      done(null);
    }
    try {
      if (this.socket) this.socket.destroy();
    } catch {
      // Ignore.
    }
  }
}

function random1To10000() {
  return 1 + Math.floor(Math.random() * 10000);
}

function clampQueries(url) {
  const raw = url.searchParams.get('queries');
  if (raw === null) return 1;
  const parsed = Number(raw);
  if (!Number.isFinite(parsed)) return 1;
  const n = Math.trunc(parsed);
  if (n < 1) return 1;
  if (n > 500) return 500;
  return n;
}

function send(res, status, contentType, body) {
  res.writeHead(status, {
    'Content-Type': contentType,
    'Content-Length': Buffer.byteLength(body),
  });
  res.end(body);
}

const server = http.createServer(async (req, res) => {
  try {
    const url = new URL(req.url, `http://127.0.0.1:${PORT}`);
    const pathname = url.pathname;

    if (pathname === '/cached-queries') {
      const n = clampQueries(url);
      const worlds = await withPg(async (client) => {
        let redis = idleRedis.pop();
        while (redis?.broken) {
          redis.close();
          redis = idleRedis.pop();
        }
        if (!redis) {
          try {
            redis = await RedisClient.connect();
          } catch {
            redis = null;
          }
        }
        const out = [];
        try {
          for (let i = 0; i < n; i++) {
            const id = random1To10000();
            let randomNumber = null;
            if (redis && !redis.broken) {
              randomNumber = await redis.getInt(`world:${id}`);
              if (redis.broken) {
                redis.close();
                redis = null;
              }
            }
            if (randomNumber === null) {
              const rows = await client.query(
                `SELECT randomnumber FROM world WHERE id=${id}`,
              );
              if (!rows[0]) {
                throw new Error('World row not found');
              }
              randomNumber = parseInt(rows[0][0], 10);
              if (redis && !redis.broken) {
                await redis.set(`world:${id}`, randomNumber);
                if (redis.broken) {
                  redis.close();
                  redis = null;
                }
              }
            }
            out.push({ id, randomNumber });
          }
        } finally {
          if (redis && !redis.broken && idleRedis.length < connectionLimit) idleRedis.push(redis);
          else if (redis) redis.close();
        }
        return out;
      });
      send(res, 200, 'application/json', JSON.stringify(worlds));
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
