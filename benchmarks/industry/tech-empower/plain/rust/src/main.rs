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
use std::net::{Shutdown, TcpListener, TcpStream};
use std::thread;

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

fn respond(stream: &mut TcpStream, code: u16, reason: &str, content_type: &str, body: &[u8]) {
    let header = format!(
        "HTTP/1.1 {} {}\r\nContent-Length: {}\r\nContent-Type: {}\r\nConnection: close\r\n\r\n",
        code,
        reason,
        body.len(),
        content_type
    );
    let _ = stream.write_all(header.as_bytes());
    if !body.is_empty() {
        let _ = stream.write_all(body);
    }
    let _ = stream.flush();
    let _ = stream.shutdown(Shutdown::Both);
}

fn handle_connection(mut stream: TcpStream) {
    let _ = stream.set_nodelay(true);

    let read_half = match stream.try_clone() {
        Ok(s) => s,
        Err(_) => return,
    };
    let mut reader = BufReader::new(read_half);

    let mut request_line = String::new();
    match reader.read_line(&mut request_line) {
        Ok(0) => return,
        Ok(_) => {}
        Err(_) => return,
    }

    // Consume remaining headers up to the blank line (GET has no body here).
    loop {
        let mut line = String::new();
        match reader.read_line(&mut line) {
            Ok(0) => break,
            Ok(_) => {
                if line == "\r\n" || line == "\n" || line.is_empty() {
                    break;
                }
            }
            Err(_) => break,
        }
    }

    let parts: Vec<&str> = request_line.split_whitespace().collect();
    if parts.len() < 2 {
        respond(&mut stream, 400, "Bad Request", "text/plain", &[]);
        return;
    }
    let method = parts[0];
    let target = parts[1];

    let path = match target.find('?') {
        Some(idx) => &target[..idx],
        None => target,
    };

    match route(path) {
        _ if method != "GET" => {
            respond(&mut stream, 404, "Not Found", "text/plain", &[]);
        }
        Some((content_type, body)) => {
            respond(&mut stream, 200, "OK", &content_type, &body);
        }
        None => {
            respond(&mut stream, 404, "Not Found", "text/plain", &[]);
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
