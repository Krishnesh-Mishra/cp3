// websocket-echo (rust entry) -- Rust standard library only (`std::net`),
// hand-rolled RFC 6455. No Cargo dependencies: build with plain rustc.
//
//   rustc --edition 2021 -O -o websocket-echo-rust main.rs
//   ./websocket-echo-rust [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz (plain HTTP, no upgrade) -> 200 text/plain "ok"
//   GET /ws with Upgrade: websocket + Sec-WebSocket-Key
//       -> 101 Switching Protocols (Upgrade: websocket, Connection: Upgrade,
//          Sec-WebSocket-Accept: base64(sha1(key + GUID))), then echo frames
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. One thread per connection.
//
// NOTE on SHA-1/base64: Rust's std has no SHA-1 and no base64, so both are
// hand-written below with the standard algorithm constants/rounds (SHA-1:
// initial values 0x67452301..., round constants 0x5A827999 / 0x6ED9EBA1 /
// 0x8F1BBCDC / 0xCA62C1D6; base64: standard alphabet with padding). The
// handshake/framing logic is hand-written identically to the other entries.

use std::io::{Read, Write};
use std::net::{TcpListener, TcpStream};
use std::thread;

const GUID: &str = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
const OP_CONT: u8 = 0x0;
const OP_TEXT: u8 = 0x1;
const OP_BINARY: u8 = 0x2;
const OP_CLOSE: u8 = 0x8;
const OP_PING: u8 = 0x9;
const OP_PONG: u8 = 0xA;

// --- hand-written SHA-1 (FIPS 180-1) -----------------------------------------

fn sha1(data: &[u8]) -> [u8; 20] {
    let mut h: [u32; 5] = [0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0];

    // Padding: 0x80, zeros to 56 mod 64, then the bit length as u64 BE.
    let bit_len = (data.len() as u64).wrapping_mul(8);
    let mut padded = data.to_vec();
    padded.push(0x80);
    while padded.len() % 64 != 56 {
        padded.push(0);
    }
    padded.extend_from_slice(&bit_len.to_be_bytes());

    for block in padded.chunks_exact(64) {
        let mut w = [0u32; 80];
        for i in 0..16 {
            w[i] = u32::from_be_bytes([
                block[i * 4],
                block[i * 4 + 1],
                block[i * 4 + 2],
                block[i * 4 + 3],
            ]);
        }
        for i in 16..80 {
            w[i] = (w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]).rotate_left(1);
        }
        let (mut a, mut b, mut c, mut d, mut e) = (h[0], h[1], h[2], h[3], h[4]);
        for i in 0..80 {
            let (f, k) = match i {
                0..=19 => ((b & c) | (!b & d), 0x5A827999u32),
                20..=39 => (b ^ c ^ d, 0x6ED9EBA1),
                40..=59 => ((b & c) | (b & d) | (c & d), 0x8F1BBCDC),
                _ => (b ^ c ^ d, 0xCA62C1D6),
            };
            let temp = a
                .rotate_left(5)
                .wrapping_add(f)
                .wrapping_add(e)
                .wrapping_add(k)
                .wrapping_add(w[i]);
            e = d;
            d = c;
            c = b.rotate_left(30);
            b = a;
            a = temp;
        }
        h[0] = h[0].wrapping_add(a);
        h[1] = h[1].wrapping_add(b);
        h[2] = h[2].wrapping_add(c);
        h[3] = h[3].wrapping_add(d);
        h[4] = h[4].wrapping_add(e);
    }

    let mut out = [0u8; 20];
    for (i, word) in h.iter().enumerate() {
        out[i * 4..i * 4 + 4].copy_from_slice(&word.to_be_bytes());
    }
    out
}

// --- hand-written base64 (standard alphabet, with padding) --------------------

fn base64_encode(data: &[u8]) -> String {
    const ALPHABET: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let mut out = String::new();
    for chunk in data.chunks(3) {
        let b0 = chunk[0] as u32;
        let b1 = *chunk.get(1).unwrap_or(&0) as u32;
        let b2 = *chunk.get(2).unwrap_or(&0) as u32;
        let triple = (b0 << 16) | (b1 << 8) | b2;
        out.push(ALPHABET[(triple >> 18) as usize & 63] as char);
        out.push(ALPHABET[(triple >> 12) as usize & 63] as char);
        out.push(if chunk.len() > 1 {
            ALPHABET[(triple >> 6) as usize & 63] as char
        } else {
            '='
        });
        out.push(if chunk.len() > 2 {
            ALPHABET[triple as usize & 63] as char
        } else {
            '='
        });
    }
    out
}

fn compute_accept(key: &str) -> String {
    let mut input = String::with_capacity(key.len() + GUID.len());
    input.push_str(key);
    input.push_str(GUID);
    base64_encode(&sha1(input.as_bytes()))
}

// --- buffered connection -------------------------------------------------------

struct Conn {
    stream: TcpStream,
    buf: Vec<u8>,
    pos: usize,
}

impl Conn {
    fn new(stream: TcpStream) -> Conn {
        Conn {
            stream,
            buf: Vec::new(),
            pos: 0,
        }
    }

    fn fill(&mut self) -> bool {
        if self.pos > 0 {
            self.buf.drain(..self.pos);
            self.pos = 0;
        }
        let mut chunk = [0u8; 8192];
        match self.stream.read(&mut chunk) {
            Ok(0) => false,
            Ok(n) => {
                self.buf.extend_from_slice(&chunk[..n]);
                true
            }
            Err(_) => false,
        }
    }

    fn read_exact(&mut self, count: usize) -> Option<Vec<u8>> {
        while self.buf.len() - self.pos < count {
            if !self.fill() {
                let avail = self.buf.len() - self.pos;
                if avail < count {
                    return None;
                }
            }
        }
        let out = self.buf[self.pos..self.pos + count].to_vec();
        self.pos += count;
        Some(out)
    }

    fn read_until(&mut self, marker: &[u8]) -> Option<Vec<u8>> {
        loop {
            if self.buf.len() - self.pos >= marker.len() {
                if let Some(at) = find_subslice(&self.buf[self.pos..], marker) {
                    let end = self.pos + at + marker.len();
                    let out = self.buf[self.pos..end].to_vec();
                    self.pos = end;
                    return Some(out);
                }
            }
            if self.buf.len() - self.pos > 65536 {
                return None;
            }
            if !self.fill() {
                return None;
            }
        }
    }

    fn write_all(&mut self, data: &[u8]) -> bool {
        (&self.stream).write_all(data).is_ok()
    }
}

fn find_subslice(haystack: &[u8], needle: &[u8]) -> Option<usize> {
    haystack.windows(needle.len()).position(|w| w == needle)
}

// --- framing -------------------------------------------------------------------

fn send_frame(conn: &mut Conn, opcode: u8, payload: &[u8]) -> bool {
    let mut head = vec![0x80 | opcode];
    match payload.len() {
        n if n < 126 => head.push(n as u8),
        n if n < 65536 => {
            head.push(126);
            head.extend_from_slice(&(n as u16).to_be_bytes());
        }
        n => {
            head.push(127);
            head.extend_from_slice(&(n as u64).to_be_bytes());
        }
    }
    conn.write_all(&head) && conn.write_all(payload)
}

fn echo_loop(conn: &mut Conn) {
    let mut frag_opcode: u8 = 0;
    let mut frag_payload: Vec<u8> = Vec::new();
    loop {
        let head = match conn.read_exact(2) {
            Some(h) => h,
            None => return,
        };
        let fin = head[0] & 0x80 != 0;
        let mut opcode = head[0] & 0x0F;
        let masked = head[1] & 0x80 != 0;
        let mut length = (head[1] & 0x7F) as u64;
        if length == 126 {
            match conn.read_exact(2) {
                Some(ext) => length = u16::from_be_bytes([ext[0], ext[1]]) as u64,
                None => return,
            }
        } else if length == 127 {
            match conn.read_exact(8) {
                Some(ext) => {
                    let mut bytes = [0u8; 8];
                    bytes.copy_from_slice(&ext);
                    length = u64::from_be_bytes(bytes);
                }
                None => return,
            }
        }
        let key = if masked {
            match conn.read_exact(4) {
                Some(k) => Some(k),
                None => return,
            }
        } else {
            None
        };
        let mut payload = match conn.read_exact(length as usize) {
            Some(p) => p,
            None => return,
        };
        if let Some(key) = &key {
            for i in 0..payload.len() {
                payload[i] ^= key[i % 4];
            }
        }

        match opcode {
            OP_CLOSE => {
                let _ = send_frame(conn, OP_CLOSE, &payload);
                return;
            }
            OP_PING => {
                if !send_frame(conn, OP_PONG, &payload) {
                    return;
                }
                continue;
            }
            OP_PONG => continue,
            OP_CONT => {
                frag_payload.extend_from_slice(&payload);
                if !fin {
                    continue;
                }
                opcode = frag_opcode;
                payload = std::mem::take(&mut frag_payload);
            }
            OP_TEXT | OP_BINARY => {
                if !fin {
                    frag_opcode = opcode;
                    frag_payload = payload;
                    continue;
                }
            }
            _ => return,
        }
        if !send_frame(conn, opcode, &payload) {
            return;
        }
    }
}

fn respond(conn: &mut Conn, status: u16, reason: &str, body: &str) {
    let text = format!(
        "HTTP/1.1 {} {}\r\nContent-Type: text/plain\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{}",
        status,
        reason,
        body.len(),
        body
    );
    let _ = conn.write_all(text.as_bytes());
}

fn handle(stream: TcpStream) {
    let mut conn = Conn::new(stream);
    let raw_head = match conn.read_until(b"\r\n\r\n") {
        Some(h) => h,
        None => return,
    };
    let text = String::from_utf8_lossy(&raw_head);
    let mut lines = text.split("\r\n");
    let request_line = lines.next().unwrap_or("");
    let mut parts = request_line.split(' ');
    let method = parts.next().unwrap_or("");
    let path = parts.next().unwrap_or("");
    let mut upgrade = String::new();
    let mut ws_key: Option<String> = None;
    for line in lines {
        if let Some(colon) = line.find(':') {
            let name = line[..colon].trim().to_ascii_lowercase();
            let value = line[colon + 1..].trim();
            match name.as_str() {
                "upgrade" => upgrade = value.to_string(),
                "sec-websocket-key" => ws_key = Some(value.to_string()),
                _ => {}
            }
        }
    }

    let is_ws = method == "GET"
        && path == "/ws"
        && upgrade.eq_ignore_ascii_case("websocket")
        && ws_key.is_some();

    if method == "GET" && path == "/healthz" && !is_ws {
        respond(&mut conn, 200, "OK", "ok");
    } else if is_ws {
        let response = format!(
            "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: {}\r\n\r\n",
            compute_accept(ws_key.as_deref().unwrap())
        );
        if conn.write_all(response.as_bytes()) {
            echo_loop(&mut conn);
        }
    } else {
        respond(&mut conn, 404, "Not Found", "not found");
    }
}

fn main() {
    let port: u16 = std::env::args()
        .nth(1)
        .and_then(|a| a.parse().ok())
        .unwrap_or(8080);
    let listener = TcpListener::bind(("127.0.0.1", port)).expect("bind 127.0.0.1");
    println!("listening on http://127.0.0.1:{}", port);
    for stream in listener.incoming() {
        match stream {
            Ok(stream) => {
                thread::spawn(move || handle(stream));
            }
            Err(_) => continue,
        }
    }
}
