# websocket-echo - hand-rolled RFC 6455 echo server in eight languages

A WebSocket echo server with the protocol implemented by hand in every
entry: no `ws` npm package, no gorilla/x-net, no `websockets` PyPI package,
no tokio-tungstenite, no framework WebSocket support anywhere (with the one
cp3 exception noted below — cp3 is written the natural stdlib way, per the
suite's cp3 rule).

## Contract (identical in every entry)

| request | response |
| --- | --- |
| `GET /healthz` (plain HTTP, no upgrade) | `200` text/plain `ok` |
| `GET /ws` with `Upgrade: websocket` + `Sec-WebSocket-Key` | `101 Switching Protocols`, then echo frames |
| anything else | `404` text/plain `not found` |

Every entry listens on `127.0.0.1` only and takes the port as `argv[1]`
(default 8080). Thread/async-per-connection as the stdlib idiom allows, so
multiple sequential WebSocket connections work on one server.

## Handshake and framing rules (identical in every raw entry)

* Accept key: `Sec-WebSocket-Accept = base64(sha1(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"))`.
  The 101 response carries `Upgrade: websocket`, `Connection: Upgrade` and
  the accept header, and nothing else.
* SHA-1/base64 for the accept key use the language stdlib's basic
  primitives where they exist (Node `crypto`, Go `crypto/sha1` +
  `encoding/base64`, Python `hashlib` + `base64`, Java `MessageDigest` +
  `java.util.Base64`). Rust std and C++ std have neither, so those two
  entries hand-write SHA-1 (FIPS 180-1 initial values, round functions and
  constants `0x5A827999` / `0x6ED9EBA1` / `0x8F1BBCDC` / `0xCA62C1D6`) and
  base64 (standard alphabet, with padding) with identical output.
* Frame parsing: FIN/opcode byte, payload-length in 7-bit, 16-bit (126) and
  64-bit (127) forms, masking key when the mask bit is set (client→server
  frames are masked), payload XOR-unmasked. Bytes already buffered past
  the HTTP head carry into the frame loop.
* Echo: one server frame, FIN set, **same opcode** (text `0x1` / binary
  `0x2`) and same payload, unmasked, minimal length encoding.
* Control frames: ping (`0x9`) → pong (`0xA`) with the same payload;
  pong (`0xA`) is ignored; close (`0x8`) → close reply with the same
  payload, then the connection is closed.
* Fragmentation: a message split as FIN=0 frames plus continuations
  (`0x0`) is accumulated until FIN and echoed as one frame with the first
  frame's opcode; control frames arriving mid-message are answered
  immediately. (The verification below sends single frames; the
  accumulation loop exists in every raw entry.)

## Entries

| row | entry | source | notes |
| --- | --- | --- | --- |
| `cp3` | `std/network` | `cp3/src/index.cp3`, `cp3/config/package.json` | HTTP routes and WebSocket upgrades on one listener |
| `cpp` | raw Winsock sockets | `cpp/main.cpp` | hand SHA-1 + base64; thread per connection |
| `rust` | `std::net`, plain `rustc` (no Cargo deps) | `rust/main.rs` | hand SHA-1 + base64; `--target x86_64-pc-windows-gnu` where `link.exe` is absent |
| `go` | `net` + stdlib sha1/base64 | `go/main.go` | goroutine per connection |
| `java` | `java.net` server socket | `java/Main.java` | virtual thread per connection |
| `js` | `node:http` + upgrade event | `js/main.mjs` | framing hand-rolled on the hijacked socket; `node:crypto` SHA-1 only |
| `python` | raw sockets | `python/main.py` | thread per connection; `hashlib`/`base64` only |
| `goose` | — | `goose/main.goose` | natural attempt — **FAILED** (below) |

## Run one by hand

```powershell
# cpp (Windows/MinGW)
g++ -std=c++20 -O2 -o websocket-echo.exe cpp/main.cpp -lws2_32
.\websocket-echo.exe 18172

# rust (no link.exe on this box: GNU target)
rustc --edition 2021 -O --target x86_64-pc-windows-gnu -o websocket-echo-rust.exe rust/main.rs
.\websocket-echo-rust.exe 18173

# go
go build -o websocket-echo-go.exe go/main.go
.\websocket-echo-go.exe 18174

# java
javac -d .cache/ws-echo-java java/Main.java
java -cp .cache/ws-echo-java Main 18175

# js
node js/main.mjs 18176

# python
python python/main.py 18177

# cp3
./cp3dev compiler -- build benchmarks/custom/cases/network/websocket-echo/cp3/src/index.cp3   # from cp3/
.cp3/out/index.exe 18171

# goose (build FAILED, see below)
scripts/benchmarks/custom/goose/goose.exe build -o websocket-echo-goose.exe goose/main.goose
```

## Verification summary (2026-12-09)

Verified standalone (not via the suite runner): each server was built,
started on its assigned port (cp3 18171, cpp 18172, rust 18173, go 18174,
java 18175, js 18176, python 18177, goose 18178), waited on until
`GET /healthz` returned `200 ok` (and `GET /nope` returned `404 not found`),
then driven by a Python **raw-socket** client (kept in `benchmarks/.cache/`
during the run, deleted after) that, per server:

1. handshakes `GET /ws` with the fixed key `dGhlIHNhbXBsZSBub25jZQ==` and
   asserts `101` plus `Sec-WebSocket-Accept` equal to the
   `hashlib`-computed expected value, with `Upgrade`/`Connection` headers;
2. sends a masked text frame `hello` and asserts an unmasked text echo;
3. sends a masked binary frame of bytes `0..255` (exercises the 16-bit
   length form both ways) and asserts an identical binary echo;
4. sends ping `hi` and asserts pong `hi`;
5. sends close (code 1000, `bye`) and asserts a close reply with the same
   payload;
6. opens a **second** connection and repeats the handshake + text echo.

Servers were stopped by exact PID (`taskkill /PID <pid> /F /T`); no
listener remained on 18171–18178 afterwards.

### CP3 on a shared listener

The CP3 entry uses `new WebSocketServer({ port, path: "/ws" })` and
`wss.mountHttp(app)`. The HTTP routes and the WebSocket upgrade share
one loopback listener. Both text and binary handlers echo the received
payload. The server contract probe checks the endpoints and frames.

### goose — FAILED (no networking in the stdlib)

The vendored goose standard library (`scripts/benchmarks/custom/goose/stdlib/`)
ships `base64, binary, csv, dictionary, exception, json, math, os, regex,
std, vec` — no socket/HTTP module (consistent with the runner's
"goose server not supported (compute only)"). The natural attempt in
`goose/main.goose` (`import net;` + listen/accept skeleton) fails to build:

```
benchmarks/cases/network/websocket-echo/goose/main.goose:20: error: cannot find the module net, looked for
    C:/Users/Krishnesh/dev/cp3/benchmarks/cases/network/websocket-echo/goose/net.goose
    C:/Users/Krishnesh/dev/cp3/scripts/benchmarks/custom/goose/stdlib/net.goose
```

Left as the natural attempt, not faked over stdin/files.
