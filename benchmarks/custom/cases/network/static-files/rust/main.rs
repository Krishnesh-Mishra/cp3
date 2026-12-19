// static-files (rust entry) -- stdlib only: hand-rolled HTTP/1.1 over
// std::net::TcpListener, one OS thread per connection. The file table is
// generated in memory at startup (the documented adaptation: generated
// content instead of disk files, so every language serves byte-identical
// bodies).
//
// Build:  rustc -C opt-level=3 -o static-files.exe main.rs
// Run:    static-files.exe [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz          -> 200 text/plain "ok"
//   GET /static/hello.txt -> 200 text/plain "hello from static\n" (18 bytes)
//   GET /static/data.bin  -> 200 application/octet-stream, 65536 bytes,
//                            b[i] = (i * 31 + 7) % 256 for i in 0..65535
//   anything else (unknown path, unknown /static/ name, any path containing
//   "..", non-GET methods) -> 404 text/plain "not found". No directory
//   listing.
//
// Binds 127.0.0.1 only. Keep-alive: request bodies (Content-Length) are
// consumed before responding so a following request on the same connection
// parses cleanly; pipelined requests are not supported.

use std::io::{Read, Write};
use std::net::{TcpListener, TcpStream};
use std::sync::Arc;
use std::thread;

// In-memory file table, built identically in every entry.
fn file_table() -> (Vec<u8>, Vec<u8>) {
    let hello: Vec<u8> = b"hello from static\n".to_vec();
    let mut data_bin: Vec<u8> = Vec::with_capacity(65536);
    for i in 0..65536usize {
        data_bin.push(((i * 31 + 7) % 256) as u8);
    }
    (hello, data_bin)
}

fn content_length_of(head: &[u8]) -> usize {
    let header = String::from_utf8_lossy(head).to_lowercase();
    for line in header.lines() {
        if let Some(rest) = line.strip_prefix("content-length:") {
            return rest.trim().parse::<usize>().unwrap_or(0);
        }
    }
    0
}

fn route(
    method: &str,
    path: &str,
    hello: &[u8],
    data_bin: &[u8],
) -> (u16, &'static str, &'static str, Vec<u8>) {
    let traversal = path.contains("..");
    if !traversal && method == "GET" && path == "/healthz" {
        (200, "OK", "text/plain", b"ok".to_vec())
    } else if !traversal && method == "GET" && path == "/static/hello.txt" {
        (200, "OK", "text/plain", hello.to_vec())
    } else if !traversal && method == "GET" && path == "/static/data.bin" {
        (
            200,
            "OK",
            "application/octet-stream",
            data_bin.to_vec(),
        )
    } else {
        (404, "Not Found", "text/plain", b"not found".to_vec())
    }
}

fn handle_client(mut stream: TcpStream, hello: Arc<Vec<u8>>, data_bin: Arc<Vec<u8>>) {
    let mut buffer: Vec<u8> = Vec::new();
    let mut chunk = [0u8; 4096];
    loop {
        // Accumulate one request head plus its body (up to the blank line
        // plus Content-Length bytes); the client's next request arrives
        // only after this response, so no pipelining exists here.
        let (head_end, body_length) = loop {
            if let Some(pos) = buffer
                .windows(4)
                .position(|window| window == b"\r\n\r\n")
            {
                let body_length = content_length_of(&buffer[..pos + 4]);
                if buffer.len() >= pos + 4 + body_length {
                    break (pos, body_length);
                }
            }
            match stream.read(&mut chunk) {
                Ok(0) | Err(_) => return,
                Ok(n) => {
                    buffer.extend_from_slice(&chunk[..n]);
                    if buffer.len() > 1 << 20 {
                        return;
                    }
                }
            }
        };

        let head: Vec<u8> = buffer.drain(..head_end + 4 + body_length).collect();
        let head_text = String::from_utf8_lossy(&head);
        let mut request_line = head_text.lines().next().unwrap_or("").split_whitespace();
        let method = request_line.next().unwrap_or("");
        let target = request_line.next().unwrap_or("");
        let path = target.split('?').next().unwrap_or("");

        let (status, reason, content_type, body) = route(method, path, &hello, &data_bin);
        let header = format!(
            "HTTP/1.1 {status} {reason}\r\n\
             Content-Type: {content_type}\r\n\
             Content-Length: {}\r\n\
             Connection: keep-alive\r\n\r\n",
            body.len()
        );
        if stream.write_all(header.as_bytes()).is_err()
            || stream.write_all(&body).is_err()
            || stream.flush().is_err()
        {
            return;
        }
    }
}

fn main() {
    let port: u16 = std::env::args()
        .nth(1)
        .and_then(|value| value.parse().ok())
        .unwrap_or(8080);

    let (hello, data_bin) = file_table();
    let hello = Arc::new(hello);
    let data_bin = Arc::new(data_bin);

    let listener = TcpListener::bind(("127.0.0.1", port)).expect("bind failed");
    println!("listening on http://127.0.0.1:{port}");
    for stream in listener.incoming() {
        match stream {
            Ok(stream) => {
                let hello = Arc::clone(&hello);
                let data_bin = Arc::clone(&data_bin);
                thread::spawn(move || handle_client(stream, hello, data_bin));
            }
            Err(_) => continue,
        }
    }
}
