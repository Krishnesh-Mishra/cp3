// keepalive-connections (rust entry) -- std-only HTTP/1.1 over
// std::net::TcpListener. No crates, no Cargo.toml needed.
//
// Build:  rustc --edition 2021 -O -o keepalive-connections.exe main.rs
//         (on this machine the default MSVC linker is absent; the
//          GNU target links: rustc --edition 2021 --target
//          x86_64-pc-windows-gnu -O -o keepalive-connections.exe main.rs)
// Run:    keepalive-connections.exe [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /count    -> 200 text/plain "<currently open client connections>"
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. One OS thread per accepted connection; a shared
// AtomicUsize is incremented on accept and decremented by a drop guard
// when the connection thread finishes (client close or socket error).
// Each thread loops reading sequential requests on its connection
// (HTTP/1.1 keep-alive) until the client closes it, sends
// Connection: close, or the peer errors. Request bodies (per
// Content-Length) are consumed before the next request is parsed. Query
// strings are stripped from the request target before routing.

use std::io::{Read, Write};
use std::net::{TcpListener, TcpStream};
use std::sync::atomic::{AtomicUsize, Ordering};

static OPEN: AtomicUsize = AtomicUsize::new(0);

// Decrements the shared counter exactly once, however the connection ends.
struct ConnGuard;
impl Drop for ConnGuard {
    fn drop(&mut self) {
        OPEN.fetch_sub(1, Ordering::Relaxed);
    }
}

fn find_subslice(haystack: &[u8], needle: &[u8]) -> Option<usize> {
    if needle.is_empty() || haystack.len() < needle.len() {
        return None;
    }
    haystack.windows(needle.len()).position(|w| w == needle)
}

fn serve(mut stream: TcpStream) {
    let _guard = ConnGuard;
    let _ = stream.set_nodelay(true);
    let mut buffer: Vec<u8> = Vec::new();
    let mut chunk = [0u8; 4096];
    loop {
        // Accumulate one full request (head + Content-Length body).
        let head_end = loop {
            if let Some(pos) = find_subslice(&buffer, b"\r\n\r\n") {
                break pos;
            }
            if buffer.len() > 65536 {
                return;
            }
            match stream.read(&mut chunk) {
                Ok(0) | Err(_) => return,
                Ok(n) => buffer.extend_from_slice(&chunk[..n]),
            }
        };
        let head = String::from_utf8_lossy(&buffer[..head_end]).into_owned();
        let mut lines = head.split("\r\n");
        let request_line = lines.next().unwrap_or("");
        let mut parts = request_line.split_whitespace();
        let method = parts.next().unwrap_or("").to_string();
        let target = parts.next().unwrap_or("").to_string();
        let version = parts.next().unwrap_or("").to_string();

        let mut content_length: usize = 0;
        let mut connection_header = String::new();
        for line in lines {
            if let Some(colon) = line.find(':') {
                let name = line[..colon].trim().to_ascii_lowercase();
                let value = line[colon + 1..].trim();
                if name == "content-length" {
                    content_length = value.parse::<usize>().unwrap_or(0);
                } else if name == "connection" {
                    connection_header = value.to_ascii_lowercase();
                }
            }
        }
        let total = head_end + 4 + content_length;
        while buffer.len() < total {
            if buffer.len() > 65536 + content_length {
                return;
            }
            match stream.read(&mut chunk) {
                Ok(0) | Err(_) => return,
                Ok(n) => buffer.extend_from_slice(&chunk[..n]),
            }
        }
        buffer.drain(..total);

        let path = match target.find('?') {
            Some(q) => &target[..q],
            None => &target[..],
        };

        let keep_alive = if version == "HTTP/1.0" {
            connection_header.contains("keep-alive")
        } else {
            !connection_header.contains("close")
        };

        let (status, reason, body): (u32, &str, String) =
            if method == "GET" && path == "/healthz" {
                (200, "OK", "ok".to_string())
            } else if method == "GET" && path == "/count" {
                (200, "OK", OPEN.load(Ordering::Relaxed).to_string())
            } else {
                (404, "Not Found", "not found".to_string())
            };

        let response = format!(
            "HTTP/1.1 {} {}\r\nContent-Type: text/plain\r\nContent-Length: {}\r\nConnection: {}\r\n\r\n{}",
            status,
            reason,
            body.len(),
            if keep_alive { "keep-alive" } else { "close" },
            body
        );
        if stream.write_all(response.as_bytes()).is_err() {
            return;
        }
        if !keep_alive {
            return;
        }
    }
}

fn main() {
    let port: u16 = std::env::args()
        .nth(1)
        .and_then(|value| value.parse().ok())
        .unwrap_or(8080);

    let listener = TcpListener::bind(format!("127.0.0.1:{}", port))
        .expect("bind failed");
    println!("listening on http://127.0.0.1:{}", port);

    for accepted in listener.incoming() {
        match accepted {
            Ok(stream) => {
                OPEN.fetch_add(1, Ordering::Relaxed);
                std::thread::spawn(move || serve(stream));
            }
            Err(_) => continue,
        }
    }
}
