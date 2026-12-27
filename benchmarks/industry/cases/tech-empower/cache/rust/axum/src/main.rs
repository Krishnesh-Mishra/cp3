// TechEmpower FrameworkBenchmarks — Postgres — Rust (Axum + Tokio + sqlx variant)
//
// Routes (all GET, bind 127.0.0.1):
//   GET /cached-queries?queries=N -> 200 application/json array of N world objects;
//                             each randomNumber is read from Redis (key
//                             "world:<id>") when cached, falling back to
//                             PostgreSQL on a miss (and then populating the
//                             cache); Redis errors are misses. Anything else -> 404.
//
// Pooling: PostgreSQL uses the sqlx pool (max worker count connections, lazy). Redis reuses up to the worker count.
//
// Env:
//   PORT=8080 (default 8080; argv[1], when present and valid, takes precedence over PORT)
//   CP3_PG_HOST=127.0.0.1 (default)
//   CP3_PG_PORT=5432 (default)
//   CP3_PG_DB=helloworld (default)
//   CP3_PG_USER=postgres (default)
//   CP3_PG_PASSWORD=postgres (default)
//   CP3_REDIS_HOST=127.0.0.1 (default)
//   CP3_REDIS_PORT=6379 (default)
//
// Build:
//   cargo build --release
//
// Run:
//   ./target/release/tech-empower-rust-axum [PORT]
//   e.g. PORT=8080 ./target/release/tech-empower-rust-axum
//        ./target/release/tech-empower-rust-axum 8080
//
// Deviation:
//   Axum + Tokio + sqlx (Postgres) variant of the Rust entry; the stdlib entry
//   remains in ../ (rust/). sqlx is used with tls-none/runtime-tokio only, and
//   rows are decoded manually (no chrono, no query! macros). The connection
//   pool is created lazily; the route returns 500 (empty body) on a
//   database error and the server keeps serving. Redis (for /cached-queries) is
//   reached with a minimal inline-command RESP client over tokio TcpStream;
//   a Redis failure there is a cache miss, not a request error.

use std::sync::atomic::{AtomicU64, Ordering};
use std::time::{SystemTime, UNIX_EPOCH};

use axum::{
    extract::{Query, State},
    http::StatusCode,
    response::{IntoResponse, Response},
    routing::get,
    Json, Router,
};
use serde::{Deserialize, Serialize};
use tokio::io::{AsyncReadExt, AsyncWriteExt};
use sqlx::postgres::{PgConnectOptions, PgPoolOptions};
use sqlx::{PgPool, Row};

// ---------- Random (xorshift64*) ----------

static SEED_COUNTER: AtomicU64 = AtomicU64::new(0);

struct Rng {
    state: u64,
}

impl Rng {
    fn new() -> Self {
        let nanos = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .map(|d| d.as_nanos() as u64)
            .unwrap_or(0);
        let pid = std::process::id() as u64;
        let counter = SEED_COUNTER.fetch_add(1, Ordering::Relaxed);
        let mut seed = nanos
            ^ pid.wrapping_mul(0x9e37_79b9_7f4a_7c15)
            ^ counter.wrapping_mul(0xbf58_476d_1ce4_e5b9)
            ^ (nanos >> 32).wrapping_mul(0x94d0_49bb_1331_11eb);
        if seed == 0 {
            seed = 0x9e37_79b9_7f4a_7c15;
        }
        Self { state: seed }
    }

    fn next_u64(&mut self) -> u64 {
        let mut x = self.state;
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        self.state = x;
        x.wrapping_mul(0x2545_f491_4f6c_dd1d)
    }

    fn range_1_10000(&mut self) -> i32 {
        1 + (self.next_u64() % 10_000) as i32
    }
}

// ---------- Helpers ----------

fn connection_limit() -> usize {
    std::env::var("CP3_WORKERS").ok()
        .and_then(|value| value.parse().ok())
        .filter(|&n| n > 0)
        .unwrap_or_else(|| std::thread::available_parallelism().map_or(1, |n| n.get()))
}

fn env_or(key: &str, default: &str) -> String {
    std::env::var(key).unwrap_or_else(|_| default.to_string())
}

fn listen_port() -> u16 {
    // Suite convention: argv[1] takes precedence over PORT env.
    if let Some(arg) = std::env::args().nth(1) {
        if let Ok(port) = arg.parse::<u16>() {
            return port;
        }
        // Present but invalid: fall through to PORT env / default.
    }
    std::env::var("PORT")
        .ok()
        .and_then(|v| v.parse::<u16>().ok())
        .unwrap_or(8080)
}

fn parse_queries(raw: Option<&String>) -> usize {
    let raw = match raw {
        Some(q) => q,
        None => return 1,
    };
    match raw.parse::<i64>() {
        Ok(v) if v < 1 => 1,
        Ok(v) if v > 500 => 500,
        Ok(v) => v as usize,
        Err(_) => 1,
    }
}

fn db_error<E: std::fmt::Display>(route: &str, err: E) -> Response {
    eprintln!("handler error for {}: {}", route, err);
    (StatusCode::INTERNAL_SERVER_ERROR, "").into_response()
}

// ---------- JSON types ----------

#[derive(Serialize)]
struct World {
    id: i32,
    #[serde(rename = "randomNumber")]
    random_number: i32,
}

#[derive(Debug, Deserialize)]
struct QueriesParams {
    queries: Option<String>,
}

// ---------- Minimal Redis client (inline commands, exclusive checkout) -------
//
// Just enough RESP over tokio TcpStream for /cached-queries:
//   GET world:<id>     -> "$<len>\r\n<data>\r\n" or "$-1\r\n" (nil)
//   SET world:<id> <n> -> "+OK\r\n" (simple string)
// All failures set `broken` and behave as a cache miss (never propagate).

struct RedisClient {
    stream: tokio::net::TcpStream,
    buffer: Vec<u8>,
    broken: bool,
}

impl RedisClient {
    async fn connect() -> Option<Self> {
        let host = env_or("CP3_REDIS_HOST", "127.0.0.1");
        let port: u16 = env_or("CP3_REDIS_PORT", "6379")
            .parse()
            .unwrap_or(6379);
        let addr = (host.as_str(), port);
        let stream = tokio::time::timeout(
            std::time::Duration::from_secs(5),
            tokio::net::TcpStream::connect(addr),
        )
        .await
        .ok()?
        .ok()?;
        let _ = stream.set_nodelay(true);
        Some(Self {
            stream,
            buffer: Vec::new(),
            broken: false,
        })
    }

    async fn fill(&mut self) -> bool {
        let mut buf = [0u8; 4096];
        match self.stream.read(&mut buf).await {
            Ok(0) => false,
            Ok(n) => {
                self.buffer.extend_from_slice(&buf[..n]);
                true
            }
            Err(_) => false,
        }
    }

    async fn read_line(&mut self) -> Option<Vec<u8>> {
        loop {
            if let Some(pos) = self.buffer.windows(2).position(|w| w == b"\r\n") {
                let line: Vec<u8> = self.buffer.drain(..pos).collect();
                self.buffer.drain(..2);
                return Some(line);
            }
            if !self.fill().await {
                self.broken = true;
                return None;
            }
        }
    }

    async fn read_exact_resp(&mut self, n: usize) -> Option<Vec<u8>> {
        while self.buffer.len() < n {
            if !self.fill().await {
                self.broken = true;
                return None;
            }
        }
        Some(self.buffer.drain(..n).collect())
    }

    /// Cached integer for `key`, or None on miss/nil/error.
    async fn get(&mut self, key: &str) -> Option<i32> {
        if self.broken {
            return None;
        }
        if self
            .stream
            .write_all(format!("GET {}\r\n", key).as_bytes())
            .await
            .is_err()
        {
            self.broken = true;
            return None;
        }
        let _ = self.stream.flush().await;
        let line = self.read_line().await?;
        if line == b"$-1" {
            return None;
        }
        if line.first() != Some(&b'$') {
            self.broken = true;
            return None;
        }
        let len_str = String::from_utf8_lossy(&line[1..]).into_owned();
        let len: usize = match len_str.parse() {
            Ok(v) => v,
            Err(_) => {
                self.broken = true;
                return None;
            }
        };
        let data = self.read_exact_resp(len + 2).await?;
        let text = String::from_utf8_lossy(&data[..len]).into_owned();
        match text.parse::<i32>() {
            Ok(v) => Some(v),
            Err(_) => None,
        }
    }

    async fn set(&mut self, key: &str, value: i32) {
        if self.broken {
            return;
        }
        if self
            .stream
            .write_all(format!("SET {} {}\r\n", key, value).as_bytes())
            .await
            .is_err()
        {
            self.broken = true;
            return;
        }
        let _ = self.stream.flush().await;
        // Consume the "+OK" reply line; contents/error are non-fatal.
        let _ = self.read_line().await;
    }

    async fn close(&mut self) {
        if !self.broken {
            self.broken = true;
            let _ = AsyncWriteExt::shutdown(&mut self.stream).await;
        }
    }
}

// ---------- DB helpers ----------

async fn select_random_number(pool: &PgPool, id: i32) -> Result<i32, sqlx::Error> {
    let row = sqlx::query("SELECT randomnumber FROM world WHERE id = $1")
        .bind(id)
        .fetch_optional(pool)
        .await?;
    match row {
        Some(row) => row.try_get("randomnumber"),
        None => Err(sqlx::Error::RowNotFound),
    }
}

// ---------- Handlers ----------

async fn cached_queries(
    State(pool): State<PgPool>,
    Query(params): Query<QueriesParams>,
) -> Response {
    let n = parse_queries(params.queries.as_ref());
    let mut rng = Rng::new();
    static SLOTS: std::sync::OnceLock<tokio::sync::Semaphore> = std::sync::OnceLock::new();
    let _slot = SLOTS.get_or_init(|| tokio::sync::Semaphore::new(connection_limit()))
        .acquire().await.expect("Redis semaphore is never closed");
    static IDLE: std::sync::Mutex<Vec<RedisClient>> = std::sync::Mutex::new(Vec::new());
    let mut redis = IDLE.lock().unwrap().pop();
    if redis.is_none() {
        redis = RedisClient::connect().await;
    }
    let mut worlds: Vec<World> = Vec::with_capacity(n);
    for _ in 0..n {
        let id = rng.range_1_10000();
        let mut random_number: Option<i32> = None;
        if let Some(r) = redis.as_mut() {
            let key = format!("world:{}", id);
            match tokio::time::timeout(std::time::Duration::from_secs(5), r.get(&key)).await {
                Ok(value) => random_number = value,
                Err(_) => r.broken = true,
            }
            if r.broken {
                r.close().await;
                redis = None;
            }
        }
        if random_number.is_none() {
            match select_random_number(&pool, id).await {
                Ok(v) => random_number = Some(v),
                Err(e) => {
                    if let Some(r) = redis.as_mut() {
                        r.close().await;
                    }
                    return db_error("/cached-queries", e);
                }
            }
            if let Some(rn) = random_number {
                if let Some(r) = redis.as_mut() {
                    let key = format!("world:{}", id);
                    if tokio::time::timeout(std::time::Duration::from_secs(5), r.set(&key, rn)).await.is_err() {
                        r.broken = true;
                    }
                    if r.broken {
                        r.close().await;
                        redis = None;
                    }
                }
            }
        }
        worlds.push(World {
            id,
            random_number: random_number.unwrap(),
        });
    }
    if let Some(client) = redis {
        let mut idle = IDLE.lock().unwrap();
        if idle.len() < connection_limit() {
            idle.push(client);
        }
    }
    Json(worlds).into_response()
}

// ---------- Main ----------

#[tokio::main(flavor = "multi_thread")]
async fn main() {
    let port = listen_port();

    let pg_port: u16 = env_or("CP3_PG_PORT", "5432").parse().unwrap_or(5432);
    let options = PgConnectOptions::new()
        .host(&env_or("CP3_PG_HOST", "127.0.0.1"))
        .port(pg_port)
        .database(&env_or("CP3_PG_DB", "helloworld"))
        .username(&env_or("CP3_PG_USER", "postgres"))
        .password(&env_or("CP3_PG_PASSWORD", "postgres"));

    // Lazy pool: the route surfaces a database error as 500 per request
    // if Postgres is not yet reachable.
    let pool = PgPoolOptions::new()
        .max_connections(connection_limit() as u32)
        .connect_lazy_with(options);

    let app = Router::new().route("/cached-queries", get(cached_queries))
        .with_state(pool);

    let listener = match tokio::net::TcpListener::bind(("127.0.0.1", port)).await {
        Ok(l) => l,
        Err(e) => {
            eprintln!("failed to bind 127.0.0.1:{}: {}", port, e);
            std::process::exit(1);
        }
    };
    eprintln!("listening on 127.0.0.1:{}", port);

    if let Err(e) = axum::serve(listener, app).await {
        eprintln!("server error: {}", e);
        std::process::exit(1);
    }
}
