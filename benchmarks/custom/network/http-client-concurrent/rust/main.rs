// http-client-concurrent (rust entry) -- std only.
//
// Build:  rustc -O -o http-client-concurrent.exe main.rs
// Run:    http-client-concurrent.exe <port>
//         (the runner-owned mock server's port)
//
// Workload (identical in every language, see ../README.md):
//   REQUESTS=5000 GET /item?i=N requests, in waves of 256 concurrent
//   (launch 256 scoped threads, join all, next wave).  chk(N) =
//   (N*31+7) % 1000003; the expected body is exactly
//   "item-<N>-<chk(N)>".  A mismatch or any error counts as a failure.
//   fold = sum(chk(N) for successes) % 1000000007.
//
// Output (two lines on full success):
//   <success count>
//   fold=<fold>
//   and, only when there were failures, a third line: ERR <failures>
//
// Mechanism: Rust std has no HTTP client, so each request is a
// hand-framed HTTP/1.1 GET over TcpStream (Connection: close); the
// response head is parsed for Content-Length and exactly that many
// body bytes are read and compared byte-for-byte.

use std::io::{Read, Write};
use std::net::TcpStream;
use std::thread;
use std::time::Duration;

const REQUESTS: i64 = 5000;
const WAVE: i64 = 256;
const CHK_MOD: i64 = 1000003;
const FOLD_MOD: i64 = 1000000007;

fn chk(n: i64) -> i64 {
    (n * 31 + 7) % CHK_MOD
}

fn find(haystack: &[u8], needle: &[u8]) -> Option<usize> {
    haystack.windows(needle.len()).position(|window| window == needle)
}

fn one(port: u16, n: i64) -> i64 {
    let expected = format!("item-{n}-{}", chk(n));
    let mut stream = match TcpStream::connect(("127.0.0.1", port)) {
        Ok(stream) => stream,
        Err(_) => return -1,
    };
    let _ = stream.set_read_timeout(Some(Duration::from_secs(10)));
    let _ = stream.set_write_timeout(Some(Duration::from_secs(10)));
    let request = format!(
        "GET /item?i={n} HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n"
    );
    if stream.write_all(request.as_bytes()).is_err() {
        return -1;
    }
    let mut buffer: Vec<u8> = Vec::new();
    let mut chunk = [0u8; 4096];
    // Read until the head is complete, Content-Length is known, and
    // that many body bytes have arrived.
    loop {
        if let Some(head_end) = find(&buffer, b"\r\n\r\n") {
            let head = String::from_utf8_lossy(&buffer[..head_end]).into_owned();
            let mut content_length: Option<usize> = None;
            let mut status_ok = false;
            for (i, line) in head.lines().enumerate() {
                if i == 0 {
                    status_ok = line.starts_with("HTTP/1.1 200");
                    continue;
                }
                if let Some(value) =
                    line.to_ascii_lowercase().strip_prefix("content-length:")
                {
                    content_length = value.trim().parse().ok();
                }
            }
            let length = match content_length {
                Some(length) => length,
                None => return -1,
            };
            if buffer.len() >= head_end + 4 + length {
                let body = &buffer[head_end + 4..head_end + 4 + length];
                return if status_ok && body == expected.as_bytes() {
                    chk(n)
                } else {
                    -1
                };
            }
        }
        match stream.read(&mut chunk) {
            Ok(0) | Err(_) => return -1,
            Ok(read) => buffer.extend_from_slice(&chunk[..read]),
        }
        if buffer.len() > 65536 {
            return -1;
        }
    }
}

fn main() {
    let port: u16 = std::env::args()
        .nth(1)
        .and_then(|value| value.parse().ok())
        .unwrap_or(8080);

    let mut count: i64 = 0;
    let mut errs: i64 = 0;
    let mut fold: i64 = 0;
    let mut start: i64 = 0;
    while start < REQUESTS {
        let end = std::cmp::min(start + WAVE, REQUESTS);
        let values: Vec<i64> = thread::scope(|scope| {
            let mut handles = Vec::new();
            let mut n = start;
            while n < end {
                handles.push(scope.spawn(move || one(port, n)));
                n += 1;
            }
            let mut values = Vec::new();
            for handle in handles {
                values.push(handle.join().unwrap_or(-1));
            }
            values
        });
        for value in values {
            if value >= 0 {
                count += 1;
                fold = (fold + value) % FOLD_MOD;
            } else {
                errs += 1;
            }
        }
        start = end;
    }

    println!("{count}");
    println!("fold={fold}");
    if errs > 0 {
        println!("ERR {errs}");
    }
}
