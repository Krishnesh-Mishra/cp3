---
title: "json-post-route"
description: "A POST-route companion to ../health-server: instead of a plain GET probe, the scored route reads a request body, hand-validates three typed fields, and answers with a..."
---
A POST-route companion to `../health-server`: instead of a
plain GET probe, the scored route reads a request body, hand-validates three
typed fields, and answers with a hand-built JSON body. Every entry is
standard-library only (no Express/Drogon/Axum/gin/serde etc.) and the JSON
scan is written by hand, identically, in every language — no JSON library is
the parsing mechanism anywhere.

## Wire contract (identical in every language entry)

Entries listen on `127.0.0.1` only (cp3 deviation below) and take the port
from `argv[1]` (default 8080). Example port assignments used for standalone
verification: 18131–18138 per language.

| request | response |
| --- | --- |
| `GET /healthz` | `200`, `Content-Type: text/plain`, body `ok` (boot probe) |
| `POST /echo` with `{"name":"<s>","score":<int>,"ok":<bool>}` | `200`, `Content-Type: application/json`, body exactly `{"name":"<s>","score":<score+1>,"ok":<true\|false>}` (no spaces, that key order) |
| `POST /echo` with a missing / wrong-typed / malformed field | `400`, `Content-Type: text/plain`, body `bad request` |
| anything else (other method/path) | `404`, `Content-Type: text/plain`, body `not found` |

Field rules: exact field names `name`, `score`, `ok`; whitespace anywhere in
the request JSON is skipped; `name` is a JSON string containing no escapes;
`score` is an integer in decimal with an optional `-`; `ok` is the literal
`true` or `false`. All three fields must be present with those types
(field order in the request does not matter). Responses are `HTTP/1.1` with
an explicit `Content-Length`; request bodies are read fully per
`Content-Length` before responding; sequential requests on one keep-alive
connection are supported (the hand-rolled C++/Rust entries loop reading the
next request explicitly).

Examples:

```bash
curl http://127.0.0.1:18136/healthz
# 200 text/plain  ok

curl -X POST http://127.0.0.1:18136/echo -H 'Content-Type: application/json' \
     -d '{"name":"ada","score":41,"ok":true}'
# 200 application/json  {"name":"ada","score":42,"ok":true}

curl -X POST http://127.0.0.1:18136/echo -d '{}'
# 400 text/plain  bad request
```

## Entries (7 working, 1 FAILED)

| row | stack (standard library only) | entry |
| --- | --- | --- |
| `cp3` | `std/network` (`createServer`, `.get`/`.post`, `await req.text()`, `.use` 404 fallback) | `cp3/src/index.cp3`, `cp3/package.json` |
| `cpp` | hand-rolled HTTP/1.1 over Winsock2/BSD sockets, one thread per connection | `cpp/main.cpp` |
| `rust` | hand-rolled HTTP/1.1 over `std::net::TcpListener`, one thread per connection | `rust/main.rs` |
| `go` | `net/http` | `go/main.go` |
| `java` | JDK built-in `com.sun.net.httpserver.HttpServer` (`jdk.httpserver`) | `java/Main.java` |
| `js` | `node:http` | `js/main.mjs` |
| `python` | `http.server.ThreadingHTTPServer` | `python/main.py` |
| `goose` | — **FAILED, see below** | `goose/main.goose` |

Structure is the same everywhere, as far as each language allows:
`skipSpaces` / `parseString` / `parseInt` / `parseBool` / `skipValue` helpers
building up to `parseBody` (hand-written scan of the flat object), a
`respond` helper, then route dispatch. Unknown scalar fields are skipped;
nested values are rejected as malformed.

### Deviations / FAILED notes

* **cp3 — binds the wildcard address, not loopback-only.** `std/network`'s
  `HttpServer.listen` accepts `(port, callback?)` only; the host form
  `listen(port, host, callback)` exists on `TcpServer`, not on the HTTP
  server (attempting it is `CP3403: arity mismatch: expected 1 to 2, got 3
  arguments`). The entry therefore uses the same two-argument
  `app.listen(port, cb)` as the pre-existing `health-server` cp3 entry,
  which binds the wildcard address via uWebSockets; clients still reach it
  on `127.0.0.1` and all wire checks pass. POST body support itself is
  present (`await req.text()` on the buffered body), so no redesign was
  needed or made.
* **goose — FAILED, no networking module exists.** The vendored goose
  stdlib (`benchmarks/runner/goose/stdlib`: base64, binary, csv,
  dictionary, exception, json, math, os, regex, std, vec) has no
  http/socket/tcp/listen surface; `os` covers only files, std streams,
  args, env, time and entropy. The entry is the most natural attempt —
  the same hand-written `parseBody` plus a server loop written against a
  hypothetical `net` module — and fails exactly with:

  ```
  benchmarks/cases/network/json-post-route/goose/main.goose:23: error: cannot find the module net, looked for
      C:/Users/Krishnesh/dev/cp3/benchmarks/cases/network/json-post-route/goose/net.goose
      C:/Users/Krishnesh/dev/cp3/benchmarks/runner/goose/stdlib/net.goose
  ```

  No fake server is substituted. (The suite runner likewise reports
  `goose server not supported (compute only)` for server tasks.)
* **rust (this machine):** no MSVC `link.exe` is installed, so the build
  used `rustc --target x86_64-pc-windows-gnu`, mirroring the runner's
  `rust_target_args()` probe; on a machine with MSVC the host target is
  used unchanged. The source is target-independent `std` code.
* **cp3 (this machine):** the canonical compiler is
  `build/windows-release/bin/cp3c.exe` (0.3.1); the stale `build/bin/cp3c.exe`
  (0.2.0) fails even the pre-existing `health-server` cp3 entry with
  `cannot find type name 'u16'`.

## Run one by hand

```bash
# cp3 (builds in-folder into cp3/.cp3/out/, .cp3 is gitignored)
cd benchmarks/cases/network/json-post-route/cp3
../../../../../build/windows-release/bin/cp3c.exe build src/index.cp3 --show-runtime
.cp3/out/index.exe 18131

# cpp
g++ -std=c++20 -O2 -o benchmarks/.cache/build/json-post-route-cpp.exe \
    benchmarks/cases/network/json-post-route/cpp/main.cpp -lws2_32
benchmarks/.cache/build/json-post-route-cpp.exe 18132

# rust
rustc -O -o benchmarks/.cache/build/json-post-route-rust.exe \
    benchmarks/cases/network/json-post-route/rust/main.rs
benchmarks/.cache/build/json-post-route-rust.exe 18133

# go
go build -o benchmarks/.cache/build/json-post-route-go.exe \
    benchmarks/cases/network/json-post-route/go/main.go
benchmarks/.cache/build/json-post-route-go.exe 18134

# java
javac -d benchmarks/.cache/build/json-post-route-java \
    benchmarks/cases/network/json-post-route/java/Main.java
java -cp benchmarks/.cache/build/json-post-route-java Main 18135

# js / python
node benchmarks/cases/network/json-post-route/js/main.mjs 18136
python benchmarks/cases/network/json-post-route/python/main.py 18137
```

Runner wiring is pending (central): `json-post-route` is already named in
`benchmarks/runner/tasks.py` categories, but this case intentionally does
not touch `tasks.py`, `run_suite.py` or `results.md`.

## Verification record (2026-12-09, standalone, not the runner)

All seven buildable entries were built, started on ports 18131–18137, hit
with real HTTP requests via `http.client`, and stopped by exact process id
(`taskkill /PID <pid> /F /T`). Every entry returned:

* `GET /healthz` -> `200` `text/plain` `ok`
* `POST /echo {"name":"ada","score":41,"ok":true}` ->
  `200` `application/json` `{"name":"ada","score":42,"ok":true}`
* `POST /echo {"name":"bo","score":-5,"ok":false}` ->
  `200` `application/json` `{"name":"bo","score":-4,"ok":false}`
* `POST /echo {}` -> `400` `text/plain` `bad request`
* `GET /nope` -> `404` `text/plain` `not found`

Plus, on every entry: a whitespace-laden valid body
(`{ "name" : "cy" , "score" : 0 , "ok" : false }` ->
`{"name":"cy","score":1,"ok":false}`), a wrong-typed body
(`{"name":"ada","score":"41","ok":true}` -> `400 bad request`), and two
sequential requests on one keep-alive connection — all passed, including
in the hand-rolled C++ and Rust entries. Goose failed to build as
documented above.

Toolchain used: cp3c 0.3.1 (`build/windows-release`), g++ 16.1.0
(MinGW-w64 UCRT), rustc 1.95.0 (`x86_64-pc-windows-gnu` target), Go
1.26.4, Node v24.15.0, OpenJDK 21.0.11, Python 3.14.5, vendored
`goose.exe`.

## Results

_Updated 2026-12-09T17:10:59 by `python benchmarks/runner/run_benchmark.py --only compute-single,hello-world,string-churn,dev-reload,array-parallel-sort,health-server,json-post-route --reps 1 --hello-reps 2 --seconds 2 --latency 20 --warmup 10`._

```text
  * json-post-route  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang    ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------------------------
  rust       1/1    252.4    0.38    0.54   6,967        -       0       -      7.2      859
  cpp        1/1    171.6    0.30    0.36   6,906        -       0       -      6.4       74
  js         1/1    248.6    0.62    0.71   6,318        -       0       -     59.6        -
  java       1/1    507.4    1.25    1.82   5,460        -       0       -    351.9        6
  go         1/1   1103.4    0.45    0.50   5,197        -       0       -     56.7     6212
  python     1/1    443.8    0.62    0.66   3,911        -       0       -     24.5        -
  cp3        0/0        -       -       -  no run        -       0       -        -        -
  goose      0/0        -       -       -  no run        -       0       -        -        -
    ! cp3  not runnable yet: C:/Users/Krishnesh/dev/cp3\src/std/data/include\cp3/std/data.hpp:1299:21: error: functions that
           differ only in their return type cannot be overloaded
    x goose  build failed: C:\Users\Krishnesh\dev\cp3\benchmarks\runner\.cache\20261209T170117-08bd68\cases\network\json-post-rout
             e\goose\main.goose:23: error: cannot find the module net, looked for
```
