// large-response (rust entry) -- std-only HTTP/1.1 over std::net::TcpListener.
//
// Build:  rustc -O -o large-response.exe main.rs
// Run:    large-response.exe [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /big      -> 200 application/octet-stream, Content-Length 1048576,
//                    body bytes b[i] = (i * 31 + 7) % 256 for i in 0..1048575
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. The 1 MiB body is generated once at startup. One
// thread per connection, HTTP/1.1 keep-alive until the client closes.

use std::io::{Read, Write};
use std::net::{TcpListener, TcpStream};
use std::thread;

const BODY_SIZE: usize = 1048576;

fn path_only(raw: &str) -> &str {
    match raw.find('?') {
        Some(q) => &raw[..q],
        None => raw,
    }
}

fn handle_connection(mut stream: TcpStream, body: &[u8]) {
    let mut buffer: Vec<u8> = Vec::new();
    let mut chunk = [0u8; 4096];
    loop {
        // Accumulate one request head (up to the blank line); the client's
        // next request arrives only after this response.
        let mut end = find_head_end(&buffer);
        while end.is_none() {
            match stream.read(&mut chunk) {
                Ok(0) | Err(_) => return,
                Ok(n) => {
                    buffer.extend_from_slice(&chunk[..n]);
                    if buffer.len() > 65536 {
                        return;
                    }
                    end = find_head_end(&buffer);
                }
            }
        }
        let end = end.unwrap();
        let head: Vec<u8> = buffer.drain(..end + 4).collect();
        let head = String::from_utf8_lossy(&head);
        let mut first_line = head.split("\r\n");
        let request_line = first_line.next().unwrap_or("");
        let mut parts = request_line.split_whitespace();
        let method = parts.next().unwrap_or("");
        let raw_path = parts.next().unwrap_or("");
        let path = path_only(raw_path);

        let sent = if method == "GET" && path == "/healthz" {
            stream.write_all(b"HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 2\r\nConnection: keep-alive\r\n\r\nok")
        } else if method == "GET" && path == "/big" {
            stream
                .write_all(b"HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: 1048576\r\nConnection: keep-alive\r\n\r\n")
                .and_then(|()| stream.write_all(body))
        } else {
            stream.write_all(b"HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: 9\r\nConnection: keep-alive\r\n\r\nnot found")
        };
        if sent.is_err() {
            return;
        }
    }
}

fn find_head_end(buffer: &[u8]) -> Option<usize> {
    buffer
        .windows(4)
        .position(|window| window == b"\r\n\r\n")
}

fn main() {
    let port: u16 = std::env::args()
        .nth(1)
        .and_then(|value| value.parse().ok())
        .unwrap_or(8080);

    let mut body = vec![0u8; BODY_SIZE];
    for (i, byte) in body.iter_mut().enumerate() {
        *byte = ((i * 31 + 7) % 256) as u8;
    }
    let body = std::sync::Arc::new(body);

    let listener = TcpListener::bind(("127.0.0.1", port)).expect("bind failed");
    println!("listening on http://127.0.0.1:{port}");
    for stream in listener.incoming() {
        match stream {
            Ok(stream) => {
                let body = body.clone();
                thread::spawn(move || handle_connection(stream, &body));
            }
            Err(_) => continue,
        }
    }
}
