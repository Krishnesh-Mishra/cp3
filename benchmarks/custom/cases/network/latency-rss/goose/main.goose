import std;
import os;

// latency-rss (goose entry) -- ATTEMPT, currently FAILED to build; see the
// "Goose" note in ../README.md for the exact diagnostic.
//
// The vendored goose stdlib (scripts/benchmarks/custom/goose/stdlib) has no
// networking module at all: std, os, math, json, csv, binary, base64,
// regex, dictionary, vec, exception -- nothing that opens a socket. The
// natural attempt is therefore raw Winsock through goose's C FFI
// (`extern fn`, the same mechanism stdlib/math.goose uses for libm),
// with one thread_fn worker per connection (thread_spawn/qput/qget, the
// pattern in dsa-array/array-parallel-sort). Everything below typechecks;
// `goose build` then fails at link time because goose's build command
// offers no way to link ws2_32:
//
//   ld.exe: main.c:(.text+0x...): undefined reference to `WSAStartup'
//   (and likewise `socket', `bind', `listen', `accept', `recv', `send',
//    `closesocket', `setsockopt')
//
// Contract this implements, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /         -> 200 text/plain "health-server ok"
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only, port argv[1] (default 8080), HTTP/1.1 keep-alive.
// Allocation discipline: the three responses are const byte strings sent
// verbatim; each connection reuses fixed 8 KiB buffers (rx/buf/tx) and
// retains nothing between requests.

struct SockAddr {
    family: u16,
    port: u16,
    addr: u32,
    zero: u64,
}

const RESP_OK: u8[:] = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 2\r\nConnection: keep-alive\r\n\r\nok";
const RESP_ROOT: u8[:] = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 16\r\nConnection: keep-alive\r\n\r\nhealth-server ok";
const RESP_NOT_FOUND: u8[:] = "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: 9\r\nConnection: keep-alive\r\n\r\nnot found";

extern "WSAStartup" fn ws_startup(version: i32, data: u8[512]&) -> i32;
extern "socket" fn ws_socket(domain: i32, kind: i32, protocol: i32) -> i64;
extern "bind" fn ws_bind(sock: i64, addr: SockAddr&, len: i32) -> i32;
extern "listen" fn ws_listen(sock: i64, backlog: i32) -> i32;
extern "accept" fn ws_accept(sock: i64, addr: SockAddr&, len: i32&) -> i64;
extern "recv" fn ws_recv(sock: i64, buf: u8[8192]&, len: i32, flags: i32) -> i32;
extern "send" fn ws_send(sock: i64, buf: u8[8192]&, len: i32, flags: i32) -> i32;
extern "setsockopt" fn ws_setsockopt(sock: i64, level: i32, name: i32, val: i32&, len: i32) -> i32;
extern "closesocket" fn ws_closesocket(sock: i64) -> i32;

fn lower(c: u8) -> u8 {
    var x = c;
    if x >= 'A' && x <= 'Z' { x += 32; }
    return x;
}

fn range_eq(buf: u8[8192], start: i64, lit: u8[:]) -> bool {
    var i: i64 = 0;
    while i < lit.len {
        if buf[start + i] != lit[i] { return false; }
        i += 1;
    }
    return true;
}

fn range_eq_ci(buf: u8[8192], start: i64, lit: u8[:]) -> bool {
    var i: i64 = 0;
    while i < lit.len {
        if lower(buf[start + i]) != lower(lit[i]) { return false; }
        i += 1;
    }
    return true;
}

thread_fn serve_conn() {
    let sock = qget<i64>();
    var one: i32 = 1;
    // IPPROTO_TCP / TCP_NODELAY: one-shot replies must not wait on Nagle.
    ws_setsockopt(sock, 6, 1, one, 4);

    var buf: u8[8192] = [0; 8192];
    var rx: u8[8192] = [0; 8192];
    var tx: u8[8192] = [0; 8192];
    var have: i64 = 0;

    while true {
        var head_end: i64 = -1;
        while head_end < 0 {
            var i: i64 = 0;
            while i + 3 < have {
                if buf[i] == 13 && buf[i + 1] == 10 && buf[i + 2] == 13 && buf[i + 3] == 10 {
                    head_end = i + 4;
                    break;
                }
                i += 1;
            }
            if head_end >= 0 { break; }
            if have >= 8192 { ws_closesocket(sock); return; }
            let want: i32 = (8192 - have) as i32;
            let n = ws_recv(sock, rx, want, 0);
            if n <= 0 { ws_closesocket(sock); return; }
            let nn: i64 = n;
            var k: i64 = 0;
            while k < nn { buf[have + k] = rx[k]; k += 1; }
            have += nn;
        }

        // Content-Length (case-insensitive) so a stray body cannot
        // desynchronise the next request on this keep-alive connection.
        var clen: i64 = 0;
        var p: i64 = 0;
        while p + 15 <= head_end {
            if (p == 0 || buf[p - 1] == 10) && range_eq_ci(buf, p, "content-length:") {
                var v: i64 = p + 15;
                while v < head_end && (buf[v] == 32 || buf[v] == 9) { v += 1; }
                var val: i64 = 0;
                while v < head_end && buf[v] >= '0' && buf[v] <= '9' {
                    val = val * 10 + (buf[v] - '0');
                    v += 1;
                }
                clen = val;
                break;
            }
            p += 1;
        }
        let total: i64 = head_end + clen;
        if total > 8192 { ws_closesocket(sock); return; }
        while have < total {
            let want2: i32 = (8192 - have) as i32;
            let n2 = ws_recv(sock, rx, want2, 0);
            if n2 <= 0 { ws_closesocket(sock); return; }
            let nn2: i64 = n2;
            var k2: i64 = 0;
            while k2 < nn2 { buf[have + k2] = rx[k2]; k2 += 1; }
            have += nn2;
        }

        var line_end: i64 = 0;
        while line_end + 1 < head_end && !(buf[line_end] == 13 && buf[line_end + 1] == 10) {
            line_end += 1;
        }
        var sp1: i64 = 0;
        while sp1 < line_end && buf[sp1] != 32 { sp1 += 1; }
        var sp2: i64 = sp1 + 1;
        while sp2 < line_end && buf[sp2] != 32 { sp2 += 1; }

        var resp: const u8[:] = RESP_NOT_FOUND;
        if sp1 == 3 && range_eq(buf, 0, "GET") {
            let tstart: i64 = sp1 + 1;
            if sp2 > tstart && sp2 - tstart == 8 && range_eq(buf, tstart, "/healthz") {
                resp = RESP_OK;
            } else if sp2 > tstart && sp2 - tstart == 1 && range_eq(buf, tstart, "/") {
                resp = RESP_ROOT;
            }
        }

        var i2: i64 = 0;
        while i2 < resp.len { tx[i2] = resp[i2]; i2 += 1; }
        let sent = ws_send(sock, tx, (resp.len) as i32, 0);
        if sent <= 0 { ws_closesocket(sock); return; }

        var m: i64 = 0;
        while m < have - total { buf[m] = buf[m + total]; m += 1; }
        have -= total;
    }
}

fn main() {
    var wsa: u8[512] = [0; 512];
    if ws_startup(514, wsa) != 0 { return; }

    var port: i64 = 8080;
    let argv = args();
    if argv.len > 1 {
        var v: i64 = 0;
        var seen: bool = false;
        var okp: bool = true;
        for b in argv[1] {
            if b >= '0' && b <= '9' {
                v = v * 10 + (b - '0');
                seen = true;
            } else {
                okp = false;
            }
        }
        if seen && okp { port = v; }
    }

    let listener = ws_socket(2, 1, 6);
    if listener < 0 { return; }
    let np: u16 = (((port & 255) << 8) | ((port >> 8) & 255)) as u16;
    var addr = SockAddr { family: 2, port: np, addr: 2130706433, zero: 0 };
    if ws_bind(listener, addr, 16) != 0 { return; }
    if ws_listen(listener, 128) != 0 { return; }
    print("listening on http://127.0.0.1");

    while true {
        var peer = SockAddr { family: 0, port: 0, addr: 0, zero: 0 };
        var plen: i32 = 16;
        let client = ws_accept(listener, peer, plen);
        if client < 0 { continue; }
        qput(client);
        thread_spawn(serve_conn);
    }
}
