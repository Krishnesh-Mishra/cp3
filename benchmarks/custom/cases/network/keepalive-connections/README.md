# keepalive-connections - 2000 simultaneous keep-alive connections, `/count` tracks them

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
| `cp3` | `cp3/src/index.cp3`, `cp3/config/package.json` | `std/network` `createTcpServer`: one shared libuv loop, handlers never concurrent (see Deviations) | plain counter `++` on `"connection"`, `--` on socket `"close"` |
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

# cp3
./cp3dev compiler -- build benchmarks/custom/cases/network/keepalive-connections/cp3/src/index.cp3   # from cp3/
./.cp3/out/index.exe 18141

# goose (currently fails to build, see Deviations)
scripts/benchmarks/custom/goose/goose.exe build goose/main.goose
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

Opening the 2000 client sockets was the slow phase (roughly 6-12s of
client/accept drain depending on row); there were zero open failures,
zero phase failures, and every `/count` reading while all connections
were open was exactly 2000 on the six working rows. The runner scale
(10000 simultaneous) was not run here.

## Deviations / FAILED

* **CP3** uses `createTcpServer` to count accepted sockets and their close
  events. It parses HTTP/1.1 frames and consumes the declared body before
  starting another request on the same connection. The earlier CP3 0.3.1
  linker failure no longer reproduces with the current compiler.
* **goose - FAILED: no networking in the standard library.** Checked
  against `scripts/benchmarks/custom/goose/stdlib` (base64, binary, csv,
  dictionary, exception, json, math, os, regex, std, vec): there is no
  http/socket/tcp/listen surface; `os.goose` covers files, std streams,
  args, env, time, entropy only. `goose/main.goose` is the natural
  attempt written against the missing module (same house pattern as
  `../json-post-route/goose` and `../websocket-echo/goose`) and is left
  as-is, not faked over stdin/files. Build diagnostic
  (`scripts/benchmarks/custom/goose/goose.exe build`, exit 1):

  ```
  benchmarks/cases/network/keepalive-connections/goose/main.goose:27: error: cannot find the module net, looked for
      C:/Users/Krishnesh/dev/cp3/benchmarks/cases/network/keepalive-connections/goose/net.goose
      C:/Users/Krishnesh/dev/cp3/scripts/benchmarks/custom/goose/stdlib/net.goose
  ```
* **java - raw sockets instead of `com.sun.net.httpserver`.** The JDK
  `HttpServer` likewise exposes no connection events, so `/count`
  cannot be maintained through it; the entry uses JDK `ServerSocket`
  with a thread per connection and a hand-written keep-alive loop
  (still JDK-only, no external dependencies).
