---
title: "keepalive-connections"
description: "Every entry is a standard-library-only HTTP/1.1 server that holds many client connections open at once and reports how many are currently open. This is the entry-shape for \"how..."
---
Every entry is a standard-library-only HTTP/1.1 server that holds many
client connections open at once and reports how many are currently open.
This is the entry-shape for "how many simultaneous connections can this
stack hold, and does its connection accounting stay exact while they are
all open and reused sequentially".

Contract, identical in every language:

| request | response |
| --- | --- |
| `GET /healthz` | `200` text/plain `ok` |
| `GET /count` | `200` text/plain decimal count of currently open client connections |
| anything else | `404` text/plain `not found` |

Details that are part of the contract:

* Listen on `127.0.0.1` only; port is `argv[1]` (default 8080). The
  standalone verification below used 18141-18148, one port per language.
* The count is incremented when a connection is accepted and decremented
  when it closes, from one shared atomic/lock-guarded counter per
  process. A `/count` response therefore includes its own connection.
* HTTP/1.1 keep-alive: multiple sequential requests on one connection
  must work. Every hand-rolled entry loops reading requests on its
  connection until the client closes it, sends `Connection: close`, or
  the peer errors; framework entries get the loop from their server.
* `Content-Length` is set on every response. Query strings are stripped
  from the request target before routing (`GET /healthz?x=1` is
  `/healthz`); request bodies are consumed per `Content-Length` before
  the next request on a connection is parsed.

## Entries and concurrency

No external frameworks or packages anywhere: JS `node:http`, Go
`net/http`, Python `http.server`, Java JDK sockets, Rust `std`
`TcpListener`, C++ hand sockets (Winsock2/BSD), cp3 `std/network`.

| row | entry | concurrency mechanism (its stdlib idiom) | counter hook |
| --- | --- | --- | --- |
| `cp3` | `cp3/src/index.cp3`, `cp3/package.json` | `std/network` `createTcpServer`: one shared libuv loop, handlers never concurrent (see Deviations) | plain counter `++` on `"connection"`, `--` on socket `"close"` |
| `cpp` | `cpp/main.cpp` | one detached `std::thread` per connection | `std::atomic` incremented on accept, RAII guard decrements on thread exit |
| `rust` | `rust/main.rs` | one OS thread (`std::thread::spawn`) per connection | `AtomicUsize` incremented on accept, `Drop` guard decrements |
| `go` | `go/main.go` | `net/http`: one goroutine per connection, keep-alive loop in the server | `atomic.Int64` driven by `http.Server.ConnState` (`StateNew`/`StateClosed`) |
| `java` | `java/Main.java` | one `Thread` per accepted `ServerSocket` socket (raw sockets; see Deviations) | `AtomicLong` incremented on accept, decremented in `finally` |
| `js` | `js/main.mjs` | `node:http` on the single-threaded event loop; `keepAliveTimeout = 0` so idle keep-alive sockets stay open until the client closes | plain integer `++` on server `"connection"`, `--` on socket `"close"` |
| `python` | `python/main.py` | `ThreadingHTTPServer`: one thread per connection (listen backlog raised from socketserver's default 5 to 4096) | lock-guarded integer incremented at `process_request_thread` entry, decremented in its `finally` |
| `goose` | `goose/main.goose` | none working — no networking module (see Deviations); the natural attempt shows the accept/serve loop it would need | would be a shared counter `++` on accept / `--` on close |

The wire behaviour is identical across rows; only the concurrency
mechanism differs, as tabled above.

## Build and run one by hand

```bash
# cpp (Windows; drop -lws2_32 on POSIX)
g++ -std=c++20 -O2 -pthread -o keepalive-cpp.exe cpp/main.cpp -lws2_32
./keepalive-cpp.exe 18142

# rust (single file, no Cargo.toml; on this machine the default MSVC
# linker is absent, so the GNU target is used)
rustc --edition 2021 --target x86_64-pc-windows-gnu -O -o keepalive-rust.exe rust/main.rs
./keepalive-rust.exe 18143

# go (single file, no module needed)
go build -o keepalive-go.exe go/main.go
./keepalive-go.exe 18144

# java
javac -d <classes-dir> java/Main.java
java -cp <classes-dir> Main 18145

# js
node js/main.mjs 18146

# python
python python/main.py 18147

# cp3 (currently fails to link, see Deviations)
build/windows-release/bin/cp3c.exe build src/index.cp3   # from cp3/
./.cp3/out/index.exe 18141

# goose (currently fails to build, see Deviations)
benchmarks/runner/goose/goose.exe build goose/main.goose
```

## Verification summary (2026-12-09, standalone, not the runner)

Each server was built, started on its assigned port
(18141 cp3, 18142 cpp, 18143 rust, 18144 go, 18145 java, 18146 js,
18147 python, 18148 goose), waited on until `GET /healthz` answered
`ok`, and exercised with a raw-socket Python client, then stopped by
exact process id (`taskkill /F /PID`).

Sanity checks on every working row, each on a fresh connection and all
OK: `GET /` -> 404 `not found`, `GET /nope` -> 404,
`POST /healthz` (1-byte body) -> 404, `GET /healthz?x=1` -> 200 `ok`,
`GET /count` -> 200; every response `text/plain` with a correct
`Content-Length`.

Scale test (2000 here; the runner later uses 10000): open 2000
connections simultaneously, send `GET /healthz` (`Connection:
keep-alive`) on each and read the reply, then send a second request
`GET /count` on the same connection and record every reading; close
all, wait 1s, read `/count` once more on a fresh connection.

| row | port | healthz ok | `/count` min while all open | `/count` max | `/count` after close (fresh conn) | verdict |
| --- | --- | --- | --- | --- | --- | --- |
| `cpp` | 18142 | 2000/2000 | 2000 | 2000 | 1 | PASS |
| `rust` | 18143 | 2000/2000 | 2000 | 2000 | 1 | PASS |
| `go` | 18144 | 2000/2000 | 2000 | 2000 | 1 | PASS |
| `java` | 18145 | 2000/2000 | 2000 | 2000 | 1 | PASS |
| `js` | 18146 | 2000/2000 | 2000 | 2000 | 1 | PASS |
| `python` | 18147 | 2000/2000 | 2000 | 2000 | 1 | PASS |
| `cp3` | 18141 | - | - | - | - | FAILED (build/link, below) |
| `goose` | 18148 | - | - | - | - | FAILED (build, below) |

Opening the 2000 client sockets was the slow phase (roughly 6-12s of
client/accept drain depending on row); there were zero open failures,
zero phase failures, and every `/count` reading while all connections
were open was exactly 2000 on the six working rows. The runner scale
(10000 simultaneous) was not run here.

## Deviations / FAILED

* **cp3 - FAILED at link (compiler bug), and a createServer deviation.**
  The prescribed natural cp3 form (`createServer()` as in
  `../health-server/cp3/src/index.cp3`) cannot express this contract:
  `HttpServer` exposes no connection lifecycle hook — no `"connection"`
  event and no live-connection count (`src/std/network/include/cp3/std/
  network.hpp`, class `HttpServer`) — so open/close accounting for
  `/count` is impossible on that API. The entry therefore uses
  `createTcpServer` from the same `std/network` module, which has
  `"connection"`/`"close"` events, and frames HTTP/1.1 itself like the
  C++/Rust hand-rolled entries (the only `std/network` surface that can
  implement the contract). `cp3c check` passes, but the full build with
  the runner's compiler (`build/windows-release/bin/cp3c.exe build
  src/index.cp3`, cp3c 0.3.1; `--show-runtime` fails identically) stops
  at link:

  ```
  ld.lld: error: undefined symbol: cp3::runtime::network::tcp::detail::tcpClientStart(std::shared_ptr<cp3::runtime::network::tcp::detail::TcpSocketImpl> const&, std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char>> const&, int, double)
  >>> referenced by C:\Users\Krishnesh\dev\cp3\src/std/network/tcp/runtime_tcp_socket.cpp
  clang++: error: linker command failed with exit code 1 (use -v to see invocation)
  cp3c: linking failed (exit 1)
  ```

  A minimal 8-line server-only `createTcpServer` scratch probe fails
  with the identical undefined symbol (the socket TU references the
  client-start helper, whose TU is not selected for a server-only
  program), while a minimal `createServer` scratch probe builds and
  links cleanly. Per the entry rule the cp3 source is left as-is;
  no compiler fix was made.
* **goose - FAILED: no networking in the standard library.** Checked
  against `benchmarks/runner/goose/stdlib` (base64, binary, csv,
  dictionary, exception, json, math, os, regex, std, vec): there is no
  http/socket/tcp/listen surface; `os.goose` covers files, std streams,
  args, env, time, entropy only. `goose/main.goose` is the natural
  attempt written against the missing module (same house pattern as
  `../json-post-route/goose` and `../websocket-echo/goose`) and is left
  as-is, not faked over stdin/files. Build diagnostic
  (`benchmarks/runner/goose/goose.exe build`, exit 1):

  ```
  benchmarks/cases/network/keepalive-connections/goose/main.goose:27: error: cannot find the module net, looked for
      C:/Users/Krishnesh/dev/cp3/benchmarks/cases/network/keepalive-connections/goose/net.goose
      C:/Users/Krishnesh/dev/cp3/benchmarks/runner/goose/stdlib/net.goose
  ```
* **java - raw sockets instead of `com.sun.net.httpserver`.** The JDK
  `HttpServer` likewise exposes no connection events, so `/count`
  cannot be maintained through it; the entry uses JDK `ServerSocket`
  with a thread per connection and a hand-written keep-alive loop
  (still JDK-only, no external dependencies).

## Results

_Updated 2026-12-09T15:55:06 by `python benchmarks/runner/run_benchmark.py --only json-post-route,keepalive-connections,large-response,static-files,websocket-echo,latency-rss --reps 3`._

```text
  * keepalive-connections  median boot/req/s; pooled latency p50/p95; CV = run-to-run variation %
  lang    ok/run  boot ms  p50 ms  p95 ms   req/s  RPS CV%  errors  vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------------------------
  go         1/1   1106.7    0.24    0.31     155        -       0       -    259.1     6161
  js         1/1    118.5    0.17    0.36     150        -       0       -    178.1        -
  cpp        1/1    118.4    0.22    0.32     141        -       0       -    221.5       67
  rust       1/1    300.5    0.27    0.34     128        -       0       -    208.2      861
  python     1/1    199.7    0.43    0.88       0        -   10054       -     21.8        -
  java       1/1    125.1    0.27    0.80       0        -   10002       -     45.4        6
  cp3        0/0        -       -       -  no run        -       0       -        -        -
  goose      0/0        -       -       -  no run        -       0       -        -        -
    ! cp3  not runnable yet: ld.lld: error: undefined symbol:
           cp3::runtime::network::tcp::detail::tcpClientStart(std::shared_ptr<cp3::runtime::network::tcp::detail::TcpSocketImpl>
           const&, std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char>> const&, int, double)
    x goose  build failed: C:\Users\Krishnesh\dev\cp3\benchmarks\cases\network\keepalive-connections\goose\main.goose:27: error:
             cannot find the module net, looked for
```
