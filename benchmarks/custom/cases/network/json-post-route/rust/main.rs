// json-post-route (rust entry) -- std::net only, hand-rolled HTTP/1.1.
//
// Build:  rustc -O -o json-post-route.exe main.rs
// Run:    json-post-route.exe [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz -> 200 text/plain "ok"
//   POST /echo {"name":"<s>","score":<int>,"ok":<bool>}
//     -> 200 application/json {"name":"<s>","score":<score+1>,"ok":<bool>}
//     -> 400 text/plain "bad request" (missing / wrong-typed field)
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. One thread per connection, HTTP/1.1 keep-alive:
// request bodies are read fully per Content-Length before responding, and
// bytes buffered past one request are carried over to the next. The JSON
// body is scanned by hand (no JSON library): "name" is a string without
// escapes, "score" an integer, "ok" true/false.

use std::io::{Read, Write};
use std::net::{TcpListener, TcpStream};
use std::thread;

struct Parsed {
    name: String,
    score: i64,
    ok: bool,
    valid: bool,
}

fn invalid() -> Parsed {
    Parsed {
        name: String::new(),
        score: 0,
        ok: false,
        valid: false,
    }
}

fn skip_spaces(body: &[u8], i: &mut usize) {
    while *i < body.len() && matches!(body[*i], b' ' | b'\t' | b'\r' | b'\n') {
        *i += 1;
    }
}

fn parse_string(body: &[u8], i: &mut usize) -> Option<String> {
    if *i >= body.len() || body[*i] != b'"' {
        return None;
    }
    *i += 1;
    let start = *i;
    while *i < body.len() && body[*i] != b'"' {
        if body[*i] == b'\\' {
            return None;
        }
        *i += 1;
    }
    if *i >= body.len() {
        return None;
    }
    let value = String::from_utf8_lossy(&body[start..*i]).into_owned();
    *i += 1;
    Some(value)
}

fn parse_int(body: &[u8], i: &mut usize) -> Option<i64> {
    let mut sign: i64 = 1;
    if *i < body.len() && body[*i] == b'-' {
        sign = -1;
        *i += 1;
    }
    let mut value: i64 = 0;
    let mut digits = 0;
    while *i < body.len() && body[*i].is_ascii_digit() {
        value = value * 10 + i64::from(body[*i] - b'0');
        digits += 1;
        *i += 1;
    }
    if digits == 0 {
        return None;
    }
    Some(sign * value)
}

fn parse_bool(body: &[u8], i: &mut usize) -> Option<bool> {
    if body[*i..].starts_with(b"true") {
        *i += 4;
        Some(true)
    } else if body[*i..].starts_with(b"false") {
        *i += 5;
        Some(false)
    } else {
        None
    }
}

fn skip_value(body: &[u8], i: &mut usize) -> bool {
    if *i < body.len() && body[*i] == b'"' {
        return parse_string(body, i).is_some();
    }
    if body[*i..].starts_with(b"true") {
        *i += 4;
        return true;
    }
    if body[*i..].starts_with(b"false") {
        *i += 5;
        return true;
    }
    if body[*i..].starts_with(b"null") {
        *i += 4;
        return true;
    }
    let mut n = 0;
    while *i < body.len()
        && matches!(body[*i], b'-' | b'0'..=b'9' | b'.' | b'e' | b'E' | b'+')
    {
        *i += 1;
        n += 1;
    }
    n > 0
}

fn parse_body(text: &str) -> Parsed {
    let body = text.as_bytes();
    let mut result = invalid();
    let mut seen_name = false;
    let mut seen_score = false;
    let mut seen_ok = false;
    let mut i = 0usize;
    skip_spaces(body, &mut i);
    if i >= body.len() || body[i] != b'{' {
        return result;
    }
    i += 1;
    skip_spaces(body, &mut i);
    if i < body.len() && body[i] == b'}' {
        return result; // {} -- every field is missing, so invalid
    }
    loop {
        skip_spaces(body, &mut i);
        let key = match parse_string(body, &mut i) {
            Some(key) => key,
            None => return result,
        };
        skip_spaces(body, &mut i);
        if i >= body.len() || body[i] != b':' {
            return result;
        }
        i += 1;
        skip_spaces(body, &mut i);
        match key.as_str() {
            "name" => match parse_string(body, &mut i) {
                Some(value) => {
                    result.name = value;
                    seen_name = true;
                }
                None => return result,
            },
            "score" => match parse_int(body, &mut i) {
                Some(value) => {
                    result.score = value;
                    seen_score = true;
                }
                None => return result,
            },
            "ok" => match parse_bool(body, &mut i) {
                Some(value) => {
                    result.ok = value;
                    seen_ok = true;
                }
                None => return result,
            },
            _ => {
                if !skip_value(body, &mut i) {
                    return result;
                }
            }
        }
        skip_spaces(body, &mut i);
        if i < body.len() && body[i] == b',' {
            i += 1;
            continue;
        }
        if i < body.len() && body[i] == b'}' {
            i += 1;
            break;
        }
        return result;
    }
    skip_spaces(body, &mut i);
    if i != body.len() {
        return result;
    }
    result.valid = seen_name && seen_score && seen_ok;
    result
}

fn respond(stream: &mut TcpStream, status: u16, reason: &str, content_type: &str, body: &str) -> bool {
    let response = format!(
        "HTTP/1.1 {status} {reason}\r\nContent-Type: {content_type}\r\nContent-Length: {}\r\nConnection: keep-alive\r\n\r\n{body}",
        body.len()
    );
    stream.write_all(response.as_bytes()).is_ok() && stream.flush().is_ok()
}

fn find(haystack: &[u8], needle: &[u8]) -> Option<usize> {
    haystack.windows(needle.len()).position(|window| window == needle)
}

fn fill(stream: &mut TcpStream, buffer: &mut Vec<u8>) -> bool {
    let mut chunk = [0u8; 4096];
    match stream.read(&mut chunk) {
        Ok(0) | Err(_) => false,
        Ok(n) => {
            buffer.extend_from_slice(&chunk[..n]);
            true
        }
    }
}

fn serve_connection(mut stream: TcpStream) {
    let mut buffer: Vec<u8> = Vec::new();
    loop {
        // Accumulate one request head (up to the blank line); request
        // bodies are then read fully per Content-Length before responding.
        let header_end = loop {
            if let Some(pos) = find(&buffer, b"\r\n\r\n") {
                break pos;
            }
            if !fill(&mut stream, &mut buffer) || buffer.len() > 65536 {
                return;
            }
        };
        let head = String::from_utf8_lossy(&buffer[..header_end]).into_owned();
        let mut content_length: usize = 0;
        for line in head.lines() {
            if let Some(value) = line.to_ascii_lowercase().strip_prefix("content-length:") {
                content_length = value.trim().parse().unwrap_or(0);
            }
        }
        let total = header_end + 4 + content_length;
        while buffer.len() < total {
            if !fill(&mut stream, &mut buffer) {
                return;
            }
        }
        let body = String::from_utf8_lossy(&buffer[header_end + 4..total]).into_owned();
        buffer.drain(..total);

        let mut parts = head.split_whitespace();
        let method = parts.next().unwrap_or("");
        let raw_path = parts.next().unwrap_or("");
        let path = raw_path.split('?').next().unwrap_or("");

        let sent = if method == "GET" && path == "/healthz" {
            respond(&mut stream, 200, "OK", "text/plain", "ok")
        } else if method == "POST" && path == "/echo" {
            let parsed = parse_body(&body);
            if parsed.valid {
                let out = format!(
                    "{{\"name\":\"{}\",\"score\":{},\"ok\":{}}}",
                    parsed.name,
                    parsed.score + 1,
                    if parsed.ok { "true" } else { "false" }
                );
                respond(&mut stream, 200, "OK", "application/json", &out)
            } else {
                respond(&mut stream, 400, "Bad Request", "text/plain", "bad request")
            }
        } else {
            respond(&mut stream, 404, "Not Found", "text/plain", "not found")
        };
        if !sent {
            return;
        }
    }
}

fn main() {
    let port: u16 = std::env::args()
        .nth(1)
        .and_then(|value| value.parse().ok())
        .unwrap_or(8080);

    let address = format!("127.0.0.1:{port}");
    let listener = TcpListener::bind(&address).expect("bind failed");
    println!("listening on http://{address}");
    let _ = std::io::stdout().flush();
    for stream in listener.incoming() {
        if let Ok(stream) = stream {
            thread::spawn(move || serve_connection(stream));
        }
    }
}
