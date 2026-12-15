// TechEmpower FrameworkBenchmarks — Plain — Rust (Axum + Tokio variant)
//
// Routes (all GET, bind 127.0.0.1):
//   GET /plaintext            -> 200 text/plain "Hello, World!"
//   GET /json                 -> 200 application/json {"message":"Hello, World!"}
//   anything else             -> 404 (Axum default)
//
// This is the PLAIN case: no database (no PostgreSQL, no Redis). The
// database-backed siblings live in ../postgres/ and ../cache/ flavours
// of this case. The sqlx dependency in Cargo.toml is retained (unused)
// so the lockfile stays consistent; nothing here connects anywhere.
//
// Env:
//   PORT=8080 (default 8080; argv[1], when present and valid, takes precedence over PORT)
//
// Build:
//   cargo build --release
//
// Run:
//   ./target/release/tech-empower-plain-rust-axum [PORT]
//   e.g. PORT=8080 ./target/release/tech-empower-plain-rust-axum
//        ./target/release/tech-empower-plain-rust-axum 8080

use axum::{
    http::{header::CONTENT_TYPE, HeaderMap},
    response::{IntoResponse, Response},
    routing::get,
    Json, Router,
};
use serde::Serialize;

// ---------- Helpers ----------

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

// ---------- JSON types ----------

#[derive(Serialize)]
struct Message {
    message: &'static str,
}

// ---------- Handlers ----------

async fn plaintext() -> Response {
    let mut headers = HeaderMap::new();
    headers.insert(CONTENT_TYPE, "text/plain".parse().unwrap());
    (headers, "Hello, World!").into_response()
}

async fn json() -> Response {
    Json(Message {
        message: "Hello, World!",
    })
    .into_response()
}

// ---------- Main ----------

#[tokio::main(flavor = "multi_thread")]
async fn main() {
    let port = listen_port();

    let app = Router::new()
        .route("/plaintext", get(plaintext))
        .route("/json", get(json));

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
