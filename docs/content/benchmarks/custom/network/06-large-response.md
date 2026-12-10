---
title: "large-response"
description: "A large-body response: an HTTP server that generates a fixed 1 MiB payload at startup and streams the identical bytes on every GET /big. This is the task where response framing..."
---
A large-body response: an HTTP server that generates a fixed 1 MiB payload at
startup and streams the identical bytes on every `GET /big`. This is the task
where response framing (Content-Length vs chunked), full-write behaviour, and
keep-alive actually mean something.

Contract, identical in every language:

| request | response |
| --- | --- |
| `GET /healthz` | `200` text/plain `ok` |
| `GET /big` | `200` application/octet-stream, `Content-Length: 1048576`, body below |
| anything else | `404` text/plain `not found` |

Body formula: `b[i] = (i * 31 + 7) % 256` for `i` in `0..1048575`, generated
once at startup (or equivalently per request) so every response is
byte-identical. First 16 bytes: `07 26 45 64 83 a2 c1 e0 ff 1e 3d 5c 7b 9a b9 d8`.

Expected body fold (rolling `total = (total * 31 + b) % 65521` over the body):
**18807**.

Every entry listens on `127.0.0.1` only, takes the port as `argv[1]`
(default 8080), speaks HTTP/1.1 with a correct `Content-Length`, and writes
the body fully. All entries are standard-library only: `node:http`,
`net/http`, `http.server`, the JDK `com.sun.net.httpserver`, `std`
`TcpListener`, hand-rolled sockets, and cp3 `std/network`. No external
frameworks or packages anywhere.

## Entries

| row | entry | source |
| --- | --- | --- |
| `cp3` | `std/network` | `cp3/src/index.cp3`, `cp3/package.json` |
| `cpp` | hand-rolled sockets (Winsock2) | `cpp/main.cpp` |
| `rust` | `std::net` TcpListener | `rust/main.rs` |
| `go` | `net/http` | `go/main.go` |
| `java` | JDK `com.sun.net.httpserver` | `java/Main.java` |
| `js` | `node:http` | `js/main.mjs` |
| `python` | `http.server` (threaded) | `python/main.py` |
| `goose` | FAILED - see below | `goose/main.goose` |

Hand-rolled servers (C++, Rust) run one thread per connection with an
HTTP/1.1 keep-alive loop and a send-until-done loop; the framework-backed
entries rely on their stack's keep-alive. Paths are matched with the query
string stripped.

## Run one by hand

```bash
# cpp
g++ -std=c++20 -O3 -o large-response.exe benchmarks/cases/network/large-response/cpp/main.cpp -lws2_32
benchmarks/.cache/large-response-build/large-response.exe 18152

# rust (gnu target: the MSVC linker, link.exe, is not required)
rustc -O --edition 2021 --target x86_64-pc-windows-gnu \
      -o large-response-rust.exe benchmarks/cases/network/large-response/rust/main.rs

# go
go build -o large-response-go.exe benchmarks/cases/network/large-response/go/main.go

# java
javac -d <classes-dir> benchmarks/cases/network/large-response/java/Main.java
java -cp <classes-dir> Main 18155

# js
node benchmarks/cases/network/large-response/js/main.mjs 18156

# python
python benchmarks/cases/network/large-response/python/main.py 18157

# cp3 - build first, then run the binary (from cp3/)
cp3c build src/index.cp3
benchmarks/cases/network/large-response/cp3/.cp3/out/index.exe 18151
```

## Verification record (standalone, not the suite runner)

Each server was built, started on its own port (18151-18157), waited on until
`GET /healthz` answered, and exercised with a Python client
(`http.client` plus a raw-socket keep-alive probe), then stopped by exact
process id. The client computed the model body and its fold in-script
(`fold = 18807`) and asserted byte-for-byte equality.

| lang | port | `/healthz` | `/big` headers | `/big` body | keep-alive x3 on one connection | `/nope` |
| --- | --- | --- | --- | --- | --- | --- |
| cp3 | 18151 | PASS | PASS | PASS (fold 18807) | PASS [18807, 18807, 18807] | PASS |
| cpp | 18152 | PASS | PASS | PASS (fold 18807) | PASS [18807, 18807, 18807] | PASS |
| rust | 18153 | PASS | PASS | PASS (fold 18807) | PASS [18807, 18807, 18807] | PASS |
| go | 18154 | PASS | PASS | PASS (fold 18807) | PASS [18807, 18807, 18807] | PASS |
| java | 18155 | PASS | PASS | PASS (fold 18807) | PASS [18807, 18807, 18807] | PASS |
| js | 18156 | PASS | PASS | PASS (fold 18807) | PASS [18807, 18807, 18807] | PASS |
| python | 18157 | PASS | PASS | PASS (fold 18807) | PASS [18807, 18807, 18807] | PASS |
| goose | 18158 | FAILED | FAILED | FAILED | FAILED | FAILED |

`/big` header checks: status 200, `Content-Type: application/octet-stream`,
`Content-Length: 1048576`, and no chunked `Transfer-Encoding`.

cp3 note: `res.write()` is cp3's chunked-streaming terminal and ignores a
preset `Content-Length` (body bytes were still exact when tried), so the
entry uses `res.header("Content-Type", ...)` + `res.text(payload)` - the
terminal that frames with Content-Length - for both routes, which is also
what keeps `/healthz` and the 404 at bare `text/plain` instead of
`res.text`'s default `text/plain; charset=utf-8`. cp3 strings carry bytes
raw (`String.fromCharCode(200)` is the single byte `0xC8`; NULs survive), so
the generated text payload is the byte-exact body. Built with cp3c 0.3.1
(the installed compiler; `build/bin/cp3c.exe` 0.2.0 rejects the native
`u16`/`i64` types with `CP3302`).

## FAILED: goose

The Goose standard library has no networking module (stdlib ships base64,
binary, csv, dictionary, exception, json, math, os, regex, std, vec), so
`goose/main.goose` is the natural attempt: the socket calls declared as
`extern` C functions in the stdlib's own FFI style, driven from Goose code.
The attempt typechecks (`goose check`: ok), but the Winsock symbols are not
linked into either execution path:

* `goose main.goose -- 18158` (JIT):
  `tcc: error: unresolved reference to 'WSAStartup'` (and likewise
  `socket`, `bind`, `listen`, `accept`, `recv`, `send`, `closesocket`),
  exit 1.
* `goose build main.goose`:
  `ld.exe: main.c:(.text.startup+0x584): undefined reference to 'send'`
  (and likewise for the other Winsock symbols; `ws2_32` is not on the
  link), exit 1.

Kept as-is pending a Goose networking surface; no other goose entry was
attempted because there is no stdlib networking to build on.

## Results

_Updated 2026-12-09T15:59:46 by `python benchmarks/runner/run_benchmark.py --only json-post-route,keepalive-connections,large-response,static-files,websocket-echo,latency-rss --reps 3`._

```text
  * large-response  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang    ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------------------------------
  rust       3/3     73.8    0.65    0.88   5,008      2.6       0  2.35x faster      6.1      854
  cpp        3/3    219.3    0.82    1.20   4,649     34.1    8994  2.18x faster      6.7       55
  go         3/3     48.2    1.18   21.66   4,598      6.6       0  2.16x faster     20.7     6162
  java       3/3    244.0    0.93    6.81   3,446      8.9       0  1.62x faster    353.5        4
  python     3/3    254.6    1.00    1.94   3,353     29.8       0  1.57x faster     25.1        -
  cp3        3/3     67.6    1.05   15.48   2,132     39.7       0      baseline     13.4     7610
  js         3/3    151.4    1.54   15.31   1,901     58.4       0  1.12x slower     59.3        -
  goose      0/0        -       -       -  no run        -       0             -        -        -
    x goose  build failed: collect2.exe: error: ld returned 1 exit status

gate: BIG WARN (fix this): large-response: cp3 2132 req/s is 2.18x slower than cpp (4649 req/s), tripwire 1.20x
gate: BIG WARN (fix this): large-response: cp3 2132 req/s is 2.35x slower than rust (5008 req/s), tripwire 1.20x
gate: BIG WARN (fix this): large-response: cp3 2132 req/s is 2.16x slower than go (4598 req/s), tripwire 1.00x
gate: BIG WARN (fix this): large-response: cp3 2132 req/s is 1.57x slower than python (3353 req/s), tripwire 1.00x
gate: BIG WARN (fix this): large-response: cp3 2132 req/s is 1.62x slower than java (3446 req/s), tripwire 1.00x
```
