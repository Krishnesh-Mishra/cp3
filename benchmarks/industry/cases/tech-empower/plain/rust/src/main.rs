// TechEmpower FrameworkBenchmarks — Plain — Rust (std only, zero external crates)
//
// Routes (all GET, bind 127.0.0.1):
//   GET /plaintext            -> 200 text/plain "Hello, World!"
//   GET /json                 -> 200 application/json {"message":"Hello, World!"}
//   anything else (incl. non-GET) -> 404
//
// This is the PLAIN case: no database (no PostgreSQL, no Redis). The
// database-backed siblings live in ../postgres/ and ../cache/ flavours
// of this case.
//
// Env:
//   PORT=8080 (default 8080; argv[1], when present and valid, takes precedence over PORT)
//
// Build:
//   cargo build --release
//
// Run:
//   ./target/release/tech-empower-plain-rust [PORT]
//   e.g. PORT=8080 ./target/release/tech-empower-plain-rust
//        ./target/release/tech-empower-plain-rust 8080

use std::env;
use std::io::{BufRead, BufReader, Write};
use std::net::{TcpListener, TcpStream};
use std::thread;
use std::time::Duration;

// ---------- Routing ----------

fn route(path: &str) -> Option<(String, Vec<u8>)> {
    match path {
        "/plaintext" => Some((
            "text/plain".to_string(),
            b"Hello, World!".to_vec(),
        )),
        "/json" => Some((
            "application/json".to_string(),
            b"{\"message\":\"Hello, World!\"}".to_vec(),
        )),
        _ => None,
    }
}

// ---------- HTTP server ----------

fn listen_port() -> u16 {
    // Suite convention: argv[1] takes precedence over PORT env.
    if let Some(arg) = env::args().nth(1) {
        if let Ok(port) = arg.parse::<u16>() {
            return port;
        }
        // Present but invalid: fall through to PORT env / default.
    }
    env::var("PORT")
        .ok()
        .and_then(|v| v.parse::<u16>().ok())
        .unwrap_or(8080)
}

fn respond(
    stream: &mut TcpStream,
    code: u16,
    reason: &str,
    content_type: &str,
    body: &[u8],
    keep_alive: bool,
) -> std::io::Result<()> {
    let header = format!(
        "HTTP/1.1 {} {}\r\nContent-Length: {}\r\nContent-Type: {}\r\nConnection: {}\r\n\r\n",
        code,
        reason,
        body.len(),
        content_type,
        if keep_alive { "keep-alive" } else { "close" }
    );
    stream.write_all(header.as_bytes())?;
    stream.write_all(body)?;
    stream.flush()
}

fn handle_connection(mut stream: TcpStream) {
    let _ = stream.set_nodelay(true);
    let _ = stream.set_read_timeout(Some(Duration::from_secs(30)));

    let read_half = match stream.try_clone() {
        Ok(s) => s,
        Err(_) => return,
    };
    let mut reader = BufReader::new(read_half);

    let mut request_line = String::new();
    let mut line = String::new();
    loop {
        request_line.clear();
        match reader.read_line(&mut request_line) {
            Ok(0) | Err(_) => return,
            Ok(_) => {}
        }
        let mut parts = request_line.split_whitespace();
        let (method, target, version) = match (parts.next(), parts.next(), parts.next()) {
            (Some(method), Some(target), Some(version)) => (method, target, version),
            _ => {
                let _ = respond(&mut stream, 400, "Bad Request", "text/plain", &[], false);
                return;
            }
        };
        let mut keep_alive = version == "HTTP/1.1";
        loop {
            line.clear();
            match reader.read_line(&mut line) {
                Ok(0) | Err(_) => return,
                Ok(_) if line == "\r\n" || line == "\n" => break,
                Ok(_) => {}
            }
            if let Some((name, value)) = line.split_once(':') {
                if name.eq_ignore_ascii_case("transfer-encoding")
                    || (name.eq_ignore_ascii_case("content-length") && value.trim() != "0")
                    || (name.eq_ignore_ascii_case("connection") && value.split(',')
                        .any(|token| token.trim().eq_ignore_ascii_case("close")))
                {
                    keep_alive = false;
                }
            }
        }
        let path = target.split_once('?').map_or(target, |(path, _)| path);
        let result = match route(path) {
            Some((content_type, body)) if method == "GET" => {
                respond(&mut stream, 200, "OK", &content_type, &body, keep_alive)
            }
            _ => respond(&mut stream, 404, "Not Found", "text/plain", &[], keep_alive),
        };
        if result.is_err() || !keep_alive {
            return;
        }
    }
}

fn main() {
    let port = listen_port();
    let listener = match TcpListener::bind(("127.0.0.1", port)) {
        Ok(l) => l,
        Err(e) => {
            eprintln!("failed to bind 127.0.0.1:{}: {}", port, e);
            std::process::exit(1);
        }
    };
    eprintln!("listening on 127.0.0.1:{}", port);

    for stream in listener.incoming() {
        match stream {
            Ok(s) => {
                thread::spawn(move || {
                    handle_connection(s);
                });
            }
            Err(e) => {
                eprintln!("accept error: {}", e);
            }
        }
    }
}
