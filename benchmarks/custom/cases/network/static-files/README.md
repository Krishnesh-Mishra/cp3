# static-files - in-memory file table over HTTP/1.1 in eight languages

A static-file server with a twist for benchmarking: no disk files. Every
entry builds the same in-memory file table at startup (the documented
adaptation - generated content instead of disk files so all languages serve
byte-identical bodies), then routes against it.

Contract, identical in every language:

| request | response |
| --- | --- |
| `GET /healthz` | `200` text/plain `ok` |
| `GET /static/hello.txt` | `200` text/plain `hello from static\n` (18 bytes) |
| `GET /static/data.bin` | `200` application/octet-stream, 65536 bytes, `b[i] = (i * 31 + 7) % 256` for `i` in `0..65535` |
| anything else | `404` text/plain `not found` |

"Anything else" means unknown paths, any `/static/` name not in the table,
any path containing `..`, and any non-GET method. No directory listing.
Every response is HTTP/1.1 with a correct `Content-Length`; connections are
keep-alive. Every entry listens on `127.0.0.1` only and takes the port as
`argv[1]` (default 8080).

## Entries

All entries are stdlib-only - no external frameworks or packages (unlike
`../health-server`, which uses each ecosystem's recommended framework).

| row | entry | source |
| --- | --- | --- |
| `cp3` | `std/network` | `cp3/src/index.cp3`, `cp3/package.json` |
| `cpp` | hand-rolled sockets (Winsock2/BSD), one thread per connection | `cpp/main.cpp` |
| `rust` | `std::net::TcpListener`, hand-rolled HTTP/1.1, one thread per connection | `rust/main.rs` |
| `go` | `net/http` (plain `HandlerFunc`, no `ServeMux` path cleaning) | `go/main.go` |
| `java` | JDK `com.sun.net.httpserver.HttpServer` | `java/Main.java` |
| `js` | `node:http` | `js/main.mjs` |
| `python` | `http.server.ThreadingHTTPServer` | `python/main.py` |
| `goose` | FAILED - attempt only, no networking in the vendored stdlib | `goose/main.goose` |

Notes per entry:

* Request bodies (`Content-Length`) are consumed before responding in every
  hand-rolled or minimal entry, so a following request on the same
  keep-alive connection parses cleanly.
* Routing is on the raw request path (query removed), and a path containing
  `..` is a `404` before table lookup - no entry normalizes the path onto a
  real file.
* cp3 `Buffer` is immutable with no byte-index setter, so `data.bin` is
  built as a hex string at startup and decoded once with
  `Buffer.from(hex, "hex")`, then sent with `res.write()` / `res.end()`.
  See the cp3 failure below for what that costs on the wire.

## Run one by hand

```bash
# cp3 (canonical cp3c; build with cwd = the cp3 entry dir, as the runner does)
cd benchmarks/cases/network/static-files/cp3
./cp3dev compiler -- build benchmarks/custom/cases/network/static-files/cp3/src/index.cp3
./.cp3/out/index.exe 18161

# cpp
g++ -std=c++20 -O3 -o static-files-cpp.exe benchmarks/cases/network/static-files/cpp/main.cpp -lws2_32
./static-files-cpp.exe 18162

# rust (this machine has no link.exe, so the runner's gnu-target fallback applies)
rustc -C opt-level=3 --target x86_64-pc-windows-gnu -o static-files-rust.exe benchmarks/cases/network/static-files/rust/main.rs
./static-files-rust.exe 18163

# go
go build -o static-files-go.exe benchmarks/cases/network/static-files/go/main.go
./static-files-go.exe 18164

# java
javac -d <classes-dir> benchmarks/cases/network/static-files/java/Main.java
java -cp <classes-dir> Main 18165

# js / python
node benchmarks/cases/network/static-files/js/main.mjs 18166
python benchmarks/cases/network/static-files/python/main.py 18167
```

Then `curl http://127.0.0.1:<port>/static/hello.txt` (or any HTTP client)
and stop the server.

## Verification record (2026-12-09, cp3c 0.3.1)

Verified standalone (not via the suite runner): each server was built,
started on ports 18161-18168, waited on `GET /healthz`, checked with a
Python `http.client` client plus one raw-socket request line, and stopped
by exact process id (`taskkill /PID <pid> /F`).

Checks per server: `GET /static/hello.txt` exact bytes;
`GET /static/data.bin` length 65536, exact model bytes, and rolling fold
`total = (total * 31 + b) % 65521` starting from `total = 0`;
`GET /static/missing.txt` -> 404; raw `GET /static/../hello.txt` -> 404;
`POST /static/hello.txt` -> 404. Status, `Content-Type`, and
`Content-Length` were asserted on every response.

* **cpp, rust, go, java, js, python: PASS** (strict - exact status,
  content type, content length, and bodies on every check above).
* **cp3: FAIL** - see below (bodies byte-exact; one wire deviation).
* **goose: FAIL (build)** - see below.

`data.bin` rolling fold (`total = (total * 31 + b) % 65521` over the 65536
model bytes): **59621**. Every passing entry returned exactly this fold;
the cp3 entry did too.

## Deviations and failures

### cp3 - FAILED: `data.bin` is chunked, no `Content-Length`

The cp3 entry is written naturally against `std/network` and left as-is.
All bodies are byte-exact (fold 59621 included), and after setting the
content type explicitly every `Content-Type` matches the contract exactly
(`res.text()` otherwise defaults to `text/plain; charset=utf-8`). The one
deviation: `GET /static/data.bin` responds

```
Transfer-Encoding: chunked        (no Content-Length header)
```

even though the handler sets `content-length: 65536` before
`res.write(DATA_BIN)` / `res.end()`. This is a `std/network` surface gap,
in the runtime source (`src/std/network/server/runtime_server.cpp`):

* `startHead` drops any user-set `content-length` header:
  `if (lowerAscii(name) == "content-length") continue;  // end() owns it`
  (line 303).
* `res.write()` goes through `writeChunk`, whose own comment reads
  `// no content-length written: uWS switches to chunked` (line 454).
* The terminal writers that do get a `Content-Length` (`res.text()`,
  `res.json()`, ...) go through `sendBuffered` -> `res->end(body)` and take
  a `string`; there is no terminal operation that sends a `Buffer` body
  with a `Content-Length`. Verified wire evidence: expected
  `Content-Length: 65536`, got `CL=None (TE='chunked')`, with the correct
  65536 body bytes and fold.

### goose - FAILED: no networking module in the vendored stdlib

The vendored Goose standard library (`scripts/benchmarks/custom/goose/stdlib/`)
ships `base64`, `binary`, `csv`, `dictionary`, `exception`, `json`,
`math`, `os`, `regex`, `std`, and `vec` - no sockets, no HTTP. (The suite
runner likewise treats goose servers as unsupported: "goose server not
supported (compute only)".)

`goose/main.goose` is the natural attempt - identical in-memory table,
`argv[1]` port parsing, identical routing - ending in a `net.serve_http`
call on the module that does not exist. `goose check` (and `goose build`)
fail with, exactly:

```
C:\Users\Krishnesh\dev\cp3\benchmarks\cases\network\static-files\goose\main.goose:24: error: cannot find the module net, looked for
    C:/Users/Krishnesh/dev/cp3/benchmarks/cases/network/static-files/goose/net.goose
    C:/Users/Krishnesh/dev/cp3/scripts/benchmarks/custom/goose/stdlib/net.goose
```
