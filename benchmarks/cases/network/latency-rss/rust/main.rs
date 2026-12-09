// latency-rss (rust entry) -- std::net TcpListener only, no crates.
//
// Build:  rustc -O -o latency-rss-rust.exe main.rs
// Run:    latency-rss-rust.exe [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /         -> 200 text/plain "health-server ok"
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. One OS thread per connection, HTTP/1.1 keep-alive:
// a connection serves sequential requests until the client closes it.
//
// Allocation discipline (this benchmark measures steady-state RSS over a
// long soak): the three responses are `static` byte strings sent verbatim
// every time -- zero allocation on the response path. Per connection, one
// BufReader and one reused line String (cleared per line) are the only
// buffers; their capacity settles at the longest header seen and never
// grows with request count. No logs, no caches, nothing retained.

use std::io::{BufRead, BufReader, Read, Write};
use std::net::{TcpListener, TcpStream};

const RESP_OK: &[u8] = b"HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 2\r\nConnection: keep-alive\r\n\r\nok";
const RESP_ROOT: &[u8] = b"HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 16\r\nConnection: keep-alive\r\n\r\nhealth-server ok";
const RESP_NOT_FOUND: &[u8] = b"HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: 9\r\nConnection: keep-alive\r\n\r\nnot found";

fn serve(mut stream: TcpStream) {
    let _ = stream.set_nodelay(true);
    let mut reader = match stream.try_clone() {
        Ok(clone) => BufReader::new(clone),
        Err(_) => return,
    };
    let mut line = String::new();
    let mut scratch = [0u8; 1024];

    loop {
        line.clear();
        if reader.read_line(&mut line).unwrap_or(0) == 0 {
            return;
        }
        let (is_healthz, is_root) = {
            let mut parts = line.split_whitespace();
            let method = parts.next().unwrap_or("");
            let target = parts.next().unwrap_or("");
            (
                method == "GET" && target == "/healthz",
                method == "GET" && target == "/",
            )
        };

        // Consume headers, noting Content-Length so a stray body cannot
        // desynchronise the next request on this keep-alive connection.
        // (The bench client sends GETs with no body.)
        let mut body_len: u64 = 0;
        loop {
            line.clear();
            if reader.read_line(&mut line).unwrap_or(0) == 0 {
                return;
            }
            if line == "\r\n" || line == "\n" {
                break;
            }
            if body_len == 0 {
                if let Some(rest) = strip_case_insensitive(&line, "content-length:") {
                    body_len = rest.trim().parse().unwrap_or(0);
                }
            }
        }
        let mut remaining = body_len;
        while remaining > 0 {
            let want = remaining.min(scratch.len() as u64) as usize;
            match reader.read(&mut scratch[..want]) {
                Ok(0) | Err(_) => return,
                Ok(n) => remaining -= n as u64,
            }
        }

        let response: &[u8] = if is_healthz {
            RESP_OK
        } else if is_root {
            RESP_ROOT
        } else {
            RESP_NOT_FOUND
        };
        if stream.write_all(response).is_err() {
            return;
        }
    }
}

fn strip_case_insensitive<'a>(line: &'a str, prefix: &str) -> Option<&'a str> {
    if line.len() < prefix.len() {
        return None;
    }
    let head = &line[..prefix.len()];
    if head.eq_ignore_ascii_case(prefix) {
        Some(&line[prefix.len()..])
    } else {
        None
    }
}

fn main() {
    let port: u16 = std::env::args()
        .nth(1)
        .and_then(|value| value.parse().ok())
        .unwrap_or(8080);

    let listener = TcpListener::bind(("127.0.0.1", port)).expect("bind failed");
    println!("listening on http://127.0.0.1:{port}");
    for stream in listener.incoming() {
        match stream {
            Ok(stream) => {
                std::thread::spawn(move || serve(stream));
            }
            Err(_) => continue,
        }
    }
}
