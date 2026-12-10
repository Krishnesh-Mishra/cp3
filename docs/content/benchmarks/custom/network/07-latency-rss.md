---
title: "latency-rss"
description: "The sibling of ../health-server that asks a different question: not \"how fast does this server start or answer once\", but \"what do its tail latency and resident memory look..."
---
The sibling of `../health-server` that asks a different
question: not "how fast does this server start or answer once", but "what do
its tail latency and resident memory look like after ten minutes of
uninterrupted keep-alive traffic". A server can win a one-shot probe and
still leak, cache, or fragment its way to a fat working set - or hand out
50 ms tail spikes - by minute ten. This benchmark measures exactly that.

Where `health-server` compares each ecosystem's recommended framework, every
entry here is **standard-library only** (no external packages, no framework):
the soak must measure the language's own server machinery, not a dependency
that can be tuned or swapped. The runner wiring for the full 120 s run is
added centrally later; this case defines the protocol and ships the entries.

Contract, identical in every language:

| request | response |
| --- | --- |
| `GET /healthz` | `200` text/plain `ok` |
| `GET /` | `200` text/plain `health-server ok` |
| anything else | `404` text/plain `not found` |

"Anything else" compares the **raw request-target** exactly: `POST /healthz`,
`GET /healthz/`, and `GET /healthz?x=1` are all `404 not found` in every
entry (one documented cp3 exception for a bare trailing `?` - see
Deviations). Every entry listens on `127.0.0.1` only, takes the port as
`argv[1]` (default 8080), answers HTTP/1.1 with a correct `Content-Length`
on every response, and serves sequential requests on one keep-alive
connection indefinitely. The scaled verification used ports 18181-18188.

## Entries

| row | entry | stack |
| --- | --- | --- |
| `cp3` | `cp3/src/index.cp3` (+ `cp3/package.json`) | `std/network` `createServer()` (single event loop) |
| `cpp` | `cpp/main.cpp` | hand-rolled Winsock/BSD sockets, thread per connection |
| `rust` | `rust/main.rs` | `std::net::TcpListener`, thread per connection (`rustc -O`, no crates) |
| `go` | `go/main.go` (+ `go/go.mod`) | `net/http` only |
| `java` | `java/Main.java` | JDK `com.sun.net.httpserver` (ships with the JDK; no jars) |
| `js` | `js/main.mjs` | `node:http` only |
| `python` | `python/main.py` | `http.server.ThreadingHTTPServer` |
| `goose` | `goose/main.goose` | attempted via C FFI (Winsock) - FAILED to build, see Deviations |

## Allocation discipline

The protocol's RSS numbers are only meaningful if the entries do not retain
per-request state. One rule applies everywhere: **handlers must not
accumulate anything per request** - no growing logs, caches, counters
stored in collections, or connection history. Response bytes are built
once and reused where the stack allows:

| row | discipline |
| --- | --- |
| `cpp` | The three responses are `static constexpr` byte strings sent verbatim. Each connection reuses one fixed 8 KiB stack buffer; the request line is matched in place and a declared body is skipped inside the same buffer. No heap allocation on the request/response path after connection setup. |
| `rust` | Responses are `static &[u8]` byte strings. Per connection: one `BufReader` and one cleared-per-line `String` whose capacity settles at the longest header seen; body bytes are discarded through a fixed 1 KiB stack scratch in the `Content-Length` case (bench GETs have none). |
| `go` | Bodies are package-level `[]byte` written verbatim every request; `Content-Length` is set from constants (never chunked). Server error log discards to `io.Discard`. |
| `java` | Bodies are `static final byte[]`. A fixed pool of 16 threads (created once) serves connections; a request body, if any, is read through a 1 KiB scratch array and discarded. |
| `js` | Bodies are module-level `Buffer`s passed to `res.end()` verbatim - no per-request string/Buffer construction. `server.keepAliveTimeout = 0` so persistent bench connections are never reaped mid-soak; sockets get `setNoDelay(true)`. |
| `python` | Bodies are module-level `bytes` constants. `log_message` is a no-op. Bodies are discarded in 8 KiB chunks (never buffered whole; a declared body over 64 KiB closes the connection). HEAD responses carry headers with no body, per HTTP semantics. |
| `cp3` | Handlers reply with constant strings and keep no user-level state; `req`/`res` are the framework's transient per-request dispatch objects. Content-Type is set explicitly to exactly `text/plain`. |
| `goose` | (Attempt) Responses are `const` byte strings; each worker thread reuses fixed 8 KiB `rx`/`buf`/`tx` arrays and retains nothing between requests. |

## Measurement protocol (full run - runner implements this later)

One run per language, **120 s soak, single run (no repetitions)**, languages
sequentially, machine otherwise idle. The runner starts the server, waits
for `GET /healthz` -> `200 ok`, then:

1. **Warmup.** Open 8 persistent keep-alive connections. On each, send 200
   sequential `GET /healthz` requests, validating `200` + body `ok`.
   Warmup latencies are discarded; the connections stay open.
2. **Load.** Each connection loops `GET /healthz` sequentially - one
   outstanding request per connection, no pipelining - for 120 s. Per
   request the client records latency from just before send to full-body
   read (connect time excluded; warmup already absorbed it), and validates
   status `200` and body `ok`. A wrong status/body, timeout, or disconnect
   counts as one error; the worker then closes the connection, reopens it,
   redoes the 200-request warmup untimed, and resumes. (The runner's client
   is the `http.client`-equivalent for each language, mirroring how the
   existing suite drives servers.)
3. **Sampling.** Every 5 s during the load phase the runner samples the
   server process with `GetProcessMemoryInfo` (psapi): current
   `WorkingSetSize` and the kernel `PeakWorkingSetSize`, the same sampling
   the existing suite runner uses.

Reported per language:

* total requests (successful), errors, throughput = successful / 120 s;
* latency percentiles **p50 / p95 / p99 / p99.9 / max** in ms
  (nearest-rank over all recorded load-phase samples);
* RSS in MB: **start** (first load-phase sample), **steady median** (median
  of all load-phase samples), **peak** (max sampled `WorkingSetSize`),
  **end** (last sample), **growth** = end - start, plus the kernel
  `PeakWorkingSetSize` at end of run.

Success criteria are printed by the runner later, one line per language
(proposed shape; thresholds are the runner's to set):

```
latency-rss|lang=<lang>|PASS|requests=<n> errors=<e> rps=<x> p50=<ms> p95=<ms> p99=<ms> p99.9=<ms> max=<ms> rss_start_mb=<x> rss_steady_mb=<x> rss_peak_mb=<x> rss_end_mb=<x> rss_growth_mb=<x>
```

`PASS` requires the wire contract checks and zero load errors; growth and
tail percentiles are reported, not gated, until the suite sets budgets.
Entries only need to satisfy the server contract above.

## Build and run by hand

```bash
# cpp (Windows; drop -lws2_32 on POSIX)
g++ -std=c++20 -O3 -o latency-rss-cpp.exe benchmarks/cases/network/latency-rss/cpp/main.cpp -lws2_32
benchmarks/.cache/latency-rss/cpp.exe 18182   # (path per your -o)

# rust (this host has no MSVC link.exe, hence the gnu target)
rustc -O --target x86_64-pc-windows-gnu -o latency-rss-rust.exe benchmarks/cases/network/latency-rss/rust/main.rs
# on a host with the MSVC linker: rustc -O -o latency-rss-rust.exe .../rust/main.rs
benchmarks/.cache/latency-rss/rust.exe 18183

# go
cd benchmarks/cases/network/latency-rss/go && go build -o latency-rss-go.exe .
benchmarks/.cache/latency-rss/go.exe 18184

# java (JDK builtin HTTP server, no dependency jars)
javac -d benchmarks/.cache/latency-rss/java-classes benchmarks/cases/network/latency-rss/java/Main.java
java -cp benchmarks/.cache/latency-rss/java-classes Main 18185

# js
node benchmarks/cases/network/latency-rss/js/main.mjs 18186

# python
python benchmarks/cases/network/latency-rss/python/main.py 18187

# cp3 - build from the entry directory with the current cp3c
# (build/windows-release/bin/cp3c.exe, the suite runner's default), then run:
cp3c build src/index.cp3 --show-runtime   # from benchmarks/cases/network/latency-rss/cp3/
.cp3/out/index.exe 18181

# goose - FAILED to build; see Deviations. Do not expect a binary:
benchmarks/runner/goose/goose.exe build -o latency-rss-goose.exe benchmarks/cases/network/latency-rss/goose/main.goose
```

Then `curl http://127.0.0.1:<port>/healthz` and stop the server by pid.

## Scaled verification record (2026-12-09, standalone, not the runner)

Each server was built, started on ports 18181-18188, contract-checked
(`GET /healthz`, `GET /`, `GET /nope`, `GET /healthz/`, `POST /healthz`,
`GET /healthz?x=1`, plus three sequential requests on one keep-alive
connection - all exact status/body/Content-Type/Content-Length), then
loaded by a throwaway Python client (in `benchmarks/.cache/`, deleted
after): 4 keep-alive connections looping `GET /healthz` for 20 s each,
latencies recorded send-to-full-body, server `WorkingSetSize` sampled
every 2 s via psapi `GetProcessMemoryInfo` (start / median / end below).
All seven working rows passed every contract check with **0 errors**.
Percentiles are nearest-rank. The verifier is client-bound (every row
lands at 3.5-4.4k req/s through the Python client), so these latencies
are a sanity signal, not a server ranking; the 120 s protocol's runner
client is what makes the real numbers.

| lang | port | requests | req/s | p50 ms | p95 ms | **p99 ms** | **p99.9 ms** | max ms | RSS start MB | RSS median MB | RSS end MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cp3` | 18181 | 88258 | 4412.9 | 0.763 | 1.984 | 3.121 | 5.870 | 18.002 | 10.29 | 10.30 | 10.30 |
| `cpp` | 18182 | 80869 | 4043.4 | 0.408 | 4.041 | 7.029 | 11.009 | 45.184 | 5.16 | 5.24 | 5.18 |
| `rust` | 18183 | 80528 | 4026.4 | 0.280 | 5.618 | 8.124 | 13.028 | 26.386 | 4.90 | 4.99 | 4.93 |
| `go` | 18184 | 81923 | 4096.1 | 0.729 | 2.107 | 5.958 | 21.216 | 33.816 | 8.67 | 17.23 | 17.86 |
| `java` | 18185 | 82182 | 4109.1 | 0.718 | 2.306 | 4.147 | 17.149 | 37.524 | 56.80 | 285.78 | 282.97 |
| `js` | 18186 | 75159 | 3757.9 | 0.872 | 2.945 | 5.247 | 8.589 | 110.859 | 47.77 | 55.04 | 55.00 |
| `python` | 18187 | 69737 | 3486.8 | 0.760 | 3.115 | 7.665 | 24.629 | 52.064 | 22.46 | 22.95 | 22.44 |
| `goose` | 18188 | - | - | - | - | - | - | - | - | - | FAILED (below) |

Reading the RSS column at this scale: the hand-rolled servers (`cpp`,
`rust`) are flat within noise; `cp3` plateaus immediately; `go` roughly
doubles to ~18 MB (heap goal under load); `java`'s working set grows to
~285 MB as the JVM commits heap under load (peak sampled 314.34 MB) -
exactly the steady-state behaviour the 120 s protocol exists to pin down.
Servers were stopped by exact pid (`taskkill /F /T`); no listener remained
on 18181-18188 afterwards.

## Deviations / FAILED

* **`goose` - FAILED to build.** The vendored goose stdlib
  (`benchmarks/runner/goose/stdlib`: `std`, `os`, `math`, `json`, `csv`,
  `binary`, `base64`, `regex`, `dictionary`, `vec`, `exception`) has **no
  networking module**. `goose/main.goose` is the natural attempt anyway:
  raw Winsock via goose's C FFI (`extern fn`, as `stdlib/math.goose` uses
  for libm), one `thread_fn` worker per connection. It typechecks clean
  (`goose check` exit 0), but the normal build cannot link it - `goose
  build` has no option to link `ws2_32` (JIT runs fail identically with
  unresolved references):

  ```
  ld.exe: main.c:(.text+0x85d): undefined reference to `recv'
  ld.exe: main.c:(.text+0x96a): undefined reference to `closesocket'
  ld.exe: main.c:(.text+0xa13): undefined reference to `send'
  collect2.exe: error: ld returned 1 exit status
  ```

  Full undefined-symbol set from the verification build: `WSAStartup`,
  `socket`, `bind`, `listen`, `accept`, `recv`, `send`, `closesocket`,
  `setsockopt`. Goose is therefore FAILED for this benchmark until either
  the stdlib grows a socket API or the build can link the platform socket
  library. (The suite runner likewise reports goose servers as
  "compute only" today.)

* **`cp3` - bare trailing `?` deviation (documented, contract checks
  pass).** `std/network` routes match on `req.path` (query stripped), so
  the entry rejects any request with a non-empty `req.query` before
  routing, making `GET /healthz?x=1` a `404` like every other entry. The
  raw target itself is unavailable: `req.originalUrl` is declared in the
  network sema (`src/std/network/codegen/sema.cpp`) but is assigned
  nowhere in the server runtime, so it reads `""` at runtime. Consequence:
  `GET /healthz?` (empty query -> empty query Map) returns `200 ok` in
  cp3 where the raw-target entries return `404`. This is a stdlib runtime
  gap, recorded here rather than worked around with non-natural code;
  everything else on the contract - including exact
  `Content-Type: text/plain` (the entry sets it explicitly; bare
  `res.text()` would append `; charset=utf-8`) - matches.

* **cp3c version used:** `build/windows-release/bin/cp3c.exe` 0.3.1 (the
  suite runner's default). The stale `build/bin/cp3c.exe` 0.2.0 rejects
  this entry (and the existing health-server entry) with
  `CP3302: cannot find type name 'u16'`; do not build benchmark cp3 rows
  with it.

* **Rust build on this host:** the default MSVC target fails with
  `linker link.exe not found` (no VS C++ tools on PATH); verification used
  `--target x86_64-pc-windows-gnu`, the only installed non-MSVC target.
  `rustc -O` alone suffices wherever the MSVC linker exists. No source
  difference either way.

## Results

No recorded result for this case is present in `benchmarks/results.md`.
