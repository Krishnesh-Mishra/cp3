// TechEmpower FrameworkBenchmarks — Postgres — Rust (Axum + Tokio + sqlx variant)
//
// Routes (all GET, bind 127.0.0.1):
//   GET /db                   -> 200 application/json {"id":<id>,"randomNumber":<n>}
//   GET /queries?queries=N    -> 200 application/json array of N world objects
//   GET /fortunes             -> 200 text/html; charset=utf-8 fortunes table
//   GET /updates?queries=N    -> 200 application/json array of N updated world objects
//
// Pooling: PostgreSQL uses the sqlx pool (max worker count connections, lazy).
//
// Env:
//   PORT=8080 (default 8080; argv[1], when present and valid, takes precedence over PORT)
//   CP3_PG_HOST=127.0.0.1 (default)
//   CP3_PG_PORT=5432 (default)
//   CP3_PG_DB=helloworld (default)
//   CP3_PG_USER=postgres (default)
//   CP3_PG_PASSWORD=postgres (default)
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
//   pool is created lazily; database routes return 500 (empty body)
//   on error and the server keeps serving.

use std::sync::atomic::{AtomicU64, Ordering};
use std::time::{SystemTime, UNIX_EPOCH};

use axum::{
    extract::{Query, State},
    http::{header::CONTENT_TYPE, HeaderMap, StatusCode},
    response::{IntoResponse, Response},
    routing::get,
    Json, Router,
};
use serde::{Deserialize, Serialize};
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

fn html_escape(input: &str) -> String {
    // Order matters: '&' first.
    input
        .replace('&', "&amp;")
        .replace('<', "&lt;")
        .replace('>', "&gt;")
        .replace('"', "&quot;")
        .replace('\'', "&#x27;")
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

// ---------- DB helpers ----------

async fn select_world(pool: &PgPool, id: i32) -> Result<World, sqlx::Error> {
    let row = sqlx::query("SELECT id, randomnumber FROM world WHERE id = $1")
        .bind(id)
        .fetch_optional(pool)
        .await?;
    match row {
        Some(row) => Ok(World {
            id: row.try_get("id")?,
            random_number: row.try_get("randomnumber")?,
        }),
        None => Err(sqlx::Error::RowNotFound),
    }
}


// ---------- Handlers ----------

async fn db(State(pool): State<PgPool>) -> Response {
    let mut rng = Rng::new();
    let id = rng.range_1_10000();
    match select_world(&pool, id).await {
        Ok(world) => Json(world).into_response(),
        Err(e) => db_error("/db", e),
    }
}

async fn queries(
    State(pool): State<PgPool>,
    Query(params): Query<QueriesParams>,
) -> Response {
    let n = parse_queries(params.queries.as_ref());
    let mut rng = Rng::new();
    let mut worlds: Vec<World> = Vec::with_capacity(n);
    for _ in 0..n {
        let id = rng.range_1_10000();
        match select_world(&pool, id).await {
            Ok(world) => worlds.push(world),
            Err(e) => return db_error("/queries", e),
        }
    }
    Json(worlds).into_response()
}

async fn fortunes(State(pool): State<PgPool>) -> Response {
    let rows = match sqlx::query("SELECT id, message FROM fortune")
        .fetch_all(&pool)
        .await
    {
        Ok(rows) => rows,
        Err(e) => return db_error("/fortunes", e),
    };

    let mut fortunes: Vec<(i32, String)> = Vec::with_capacity(rows.len() + 1);
    for row in &rows {
        let id: i32 = match row.try_get("id") {
            Ok(v) => v,
            Err(e) => return db_error("/fortunes", e),
        };
        let msg: String = match row.try_get("message") {
            Ok(v) => v,
            Err(e) => return db_error("/fortunes", e),
        };
        fortunes.push((id, msg));
    }
    fortunes.push((0, "Additional fortune added at request time.".to_string()));
    fortunes.sort_by(|a, b| a.1.cmp(&b.1));

    let mut body = String::new();
    body.push_str(
        "<!DOCTYPE html><html><head><title>Fortunes</title></head><body><table><tr><th>id</th><th>message</th></tr>",
    );
    for (id, msg) in &fortunes {
        body.push_str(&format!(
            "<tr><td>{}</td><td>{}</td></tr>",
            id,
            html_escape(msg)
        ));
    }
    body.push_str("</table></body></html>");

    let mut headers = HeaderMap::new();
    headers.insert(CONTENT_TYPE, "text/html; charset=utf-8".parse().unwrap());
    (headers, body).into_response()
}

async fn updates(
    State(pool): State<PgPool>,
    Query(params): Query<QueriesParams>,
) -> Response {
    let n = parse_queries(params.queries.as_ref());
    let mut rng = Rng::new();
    let mut worlds: Vec<World> = Vec::with_capacity(n);
    for _ in 0..n {
        let id = rng.range_1_10000();
        let world = match select_world(&pool, id).await {
            Ok(w) => w,
            Err(e) => return db_error("/updates", e),
        };
        let new_number = rng.range_1_10000();
        if let Err(e) = sqlx::query("UPDATE world SET randomnumber = $1 WHERE id = $2")
            .bind(new_number)
            .bind(world.id)
            .execute(&pool)
            .await
        {
            return db_error("/updates", e);
        }
        worlds.push(World {
            id: world.id,
            random_number: new_number,
        });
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

    // Lazy pool: database routes surface an unreachable Postgres as 500
    // per request instead of failing startup.
    let pool = PgPoolOptions::new()
        .max_connections(connection_limit() as u32)
        .connect_lazy_with(options);

    let app = Router::new()
        .route("/db", get(db))
        .route("/queries", get(queries))
        .route("/fortunes", get(fortunes))
        .route("/updates", get(updates))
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
