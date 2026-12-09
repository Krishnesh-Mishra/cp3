// large-response (goose entry) -- natural attempt via C FFI (Winsock).
//
// Run: goose main.goose [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /big      -> 200 application/octet-stream, Content-Length 1048576,
//                    body bytes b[i] = (i * 31 + 7) % 256 for i in 0..1048575
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. The Goose standard library ships no networking
// module (stdlib/: base64, binary, csv, dictionary, exception, json, math,
// os, regex, std, vec), so the socket calls are declared as extern C
// functions (the stdlib's own FFI style) and driven from Goose code. See
// the case README: the Winsock symbols are not linked into goose's JIT or
// build today, so this entry cannot run yet -- FAILED, kept as the natural
// attempt for when a networking surface lands.

import std;
import os;

extern fn WSAStartup(version: i32, data: u8[>..]&) -> i32;
extern fn socket(domain: i32, ty: i32, protocol: i32) -> i64;
extern fn bind(s: i64, addr: const u8[:], addrlen: i32) -> i32;
extern fn listen(s: i64, backlog: i32) -> i32;
extern fn accept(s: i64, addr: u8[>..]&, addrlen: i32&) -> i64;
extern fn recv(s: i64, buf: u8[>..]&, len: i64, flags: i32) -> i64;
extern fn send(s: i64, buf: const u8[:], len: i64, flags: i32) -> i64;
extern fn closesocket(s: i64) -> i32;

fn contains(hay: const u8[:], needle: const u8[:]) -> bool {
    if needle.len == 0 {
        return true;
    }
    var i: i64 = 0;
    while i + needle.len <= hay.len {
        var j: i64 = 0;
        while j < needle.len && hay[i + j] == needle[j] {
            j += 1;
        }
        if j == needle.len {
            return true;
        }
        i += 1;
    }
    return false;
}

fn send_all(s: i64, data: const u8[:]) -> bool {
    var sent: i64 = 0;
    while sent < data.len {
        let n = send(s, data[sent..], data.len - sent, 0);
        if n <= 0 {
            return false;
        }
        sent += n;
    }
    return true;
}

fn main() {
    var port: i64 = 8080;
    let argv = args();
    if argv.len > 1 {
        var parsed: i64 = 0;
        let text = argv[1];
        var k: i64 = 0;
        while k < text.len {
            parsed = parsed * 10 + (text[k] - 48);
            k += 1;
        }
        if parsed > 0 {
            port = parsed;
        }
    }

    // The /big payload: b[i] = (i * 31 + 7) % 256, generated once.
    var body: u8[>..] = [];
    var i: i64 = 0;
    while i < 1048576 {
        body.push(((i * 31 + 7) % 256) as u8);
        i += 1;
    }

    var wsa: u8[>..] = [];
    if WSAStartup(0x0202, wsa) != 0 {
        print("WSAStartup failed\n");
        return;
    }

    let server = socket(2, 1, 0);
    if server < 0 {
        print("socket failed\n");
        return;
    }

    // sockaddr_in for 127.0.0.1:port, network byte order.
    var addr: u8[>..] = [];
    addr.push(2);  // AF_INET, little-endian u16
    addr.push(0);
    addr.push(((port / 256) % 256) as u8);  // sin_port, network order
    addr.push((port % 256) as u8);
    addr.push(127);
    addr.push(0);
    addr.push(0);
    addr.push(1);
    while addr.len < 16 {
        addr.push(0);
    }

    if bind(server, addr, 16) != 0 {
        print("bind failed\n");
        return;
    }
    if listen(server, 128) != 0 {
        print("listen failed\n");
        return;
    }
    print("listening on http://127.0.0.1:");
    print(port);
    print("\n");

    loop {
        var peer: u8[>..] = [];
        var peer_len: i32 = 16;
        let client = accept(server, peer, peer_len);
        if client < 0 {
            continue;
        }
        var request: u8[>..] = [];
        if recv(client, request, 4096, 0) <= 0 {
            closesocket(client);
            continue;
        }
        if contains(request, "GET /healthz ") {
            send_all(client, "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 2\r\nConnection: keep-alive\r\n\r\nok");
        } else if contains(request, "GET /big ") {
            send_all(client, "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: 1048576\r\nConnection: keep-alive\r\n\r\n");
            send_all(client, body);
        } else {
            send_all(client, "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: 9\r\nConnection: keep-alive\r\n\r\nnot found");
        }
        closesocket(client);
    }
}
