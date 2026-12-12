---
title: "http-client-concurrent"
description: "A client-side companion to the server cases: instead of each language serving HTTP, every language issues HTTP requests concurrently against a mock server owned by the case..."
---
A client-side companion to the server cases: instead of each language
serving HTTP, every language **issues** HTTP requests concurrently
against a mock server owned by the case runner, validates every
response body exactly, and folds a checksum over the successes. Every
entry is standard-library only; there is no third-party HTTP library
anywhere, and no HTTP client library at all in Rust/C++ (std has none -
those two hand-frame HTTP/1.1 over sockets, documented below).

## Workload (identical constants in every entry and in the runner)

```
REQUESTS = 2500
WAVE     = 32          # concurrent requests per wave
chk(N)   = (N * 31 + 7) % 1000003
fold     = sum(chk(N) for successful N) % 1000000007
```

* The client launches a wave of 32 concurrent `GET /item?i=N`
  requests (N = 0..2499 across all waves), awaits the whole wave,
  then launches the next wave. The last wave is short (2500 = 78*32
  + 4). A literal all-10000-at-once design would blow through
  ephemeral ports / TIME_WAIT sockets on Windows; waves of 32 are
  the scaled design: the concurrency inside a wave is the measured
  mechanism, the wave barrier is what bounds socket churn.
* Per request the client validates all of: status 200 and the body
  **exactly** equal to `item-{N}-{chk(N)}`. A mismatch or any
  transport/protocol error counts as one failure for that N; the
  fold and the success count only include successes.
* Output, identical framing in every language:

  ```
  <success count>
  fold=<fold>
  ```

  and, only if there were failures, one further line `ERR <failures>`.

* Full-success output (expected for every language), derived
  mechanically from the constants above
  (`sum((n*31+7) % 1000003 for n in range(2500)) % 1000000007`):

  ```
  2500
  fold=96853750
  ```

  The runner derives this at import (`EXPECTED`) rather than trusting
  the literal; `runner.py` and every client carry the same constants.

### Why 2500 (and a fresh mock port per language)

The workload was first authored at REQUESTS=6000, then reduced to
5000 when the hand-framed C++ client took 21.7 s for one rep while
every other language was well under it. Suite runs at 5000 then
showed the real limit: seven sequential language trials against one
mock port accumulate ~35,000 closed connections, and Windows
ephemeral-port/TIME_WAIT exhaustion produced intermittent connect
failures in the later trials (js/cp3 `ERR` counts in suite runs,
despite clean standalone passes). REQUESTS was therefore reduced
5000 -> 2500 in all entries and in the runner (WAVE kept at 256),
and the runner now starts a fresh mock server on a new ephemeral
port for each language trial: TIME_WAIT sockets are bound to the
old destination port, so trials cannot exhaust each other's client
ports (harness isolation only; nothing inside any measured client
run changes). WAVE was subsequently reduced 256 -> 32 after diagnostics showed 256-connect bursts overflowing the loopback listen backlog (intermittent connect refusals with zero server handler errors). The expected output above is for 2500.

## Mock server (runner-owned, in-process)

`runner.py` (the custom driver, see below) owns the server:

* Python stdlib `http.server.ThreadingHTTPServer` running in a thread
  of the runner process, bound to `127.0.0.1` port **0** (ephemeral;
  the chosen port is passed to each client as `argv[1]`).
* `GET /item?i=N` -> `200`, `Content-Type: text/plain`, body exactly
  `item-{N}-{chk(N)}` with a correct `Content-Length`, HTTP/1.1
  keep-alive. Anything else -> `404`/`400` text/plain (clients only
  ever send valid `/item` requests).
* Two subclass settings matter at wave scale: `daemon_threads = True`
  and `request_queue_size = 1024` (the socketserver default listen
  backlog is 5, which would refuse most of a 32-connection burst).
  `handle_error` is silenced (clients resetting pooled connections at
  exit is normal noise, not a server failure).
* The server is shut down in a `finally` block (`shutdown()` +
  `server_close()` + thread join) no matter how a language trial
  ends, so no listener or server process can outlive the runner.

## Entries (7 working, 1 omitted)

| row | mechanism (stdlib only) | entry |
| --- | --- | --- |
| `cpp` | hand-framed HTTP/1.1 over Winsock2/BSD sockets, one `std::thread` per request per wave; head parsed for status + Content-Length, exact body compare | `cpp/main.cpp` |
| `rust` | hand-framed HTTP/1.1 over `std::net::TcpStream`, `std::thread::scope` per wave; same Content-Length parse | `rust/main.rs` |
| `go` | `net/http` `http.Client`, one goroutine per request, semaphore + results channel; transport `MaxConnsPerHost`/`MaxIdleConnsPerHost` = 32 so a wave can actually hold 32 pooled connections | `go/main.go` |
| `js` | global `fetch` + `Promise.all(wave)`; no custom dispatcher (Node's default fetch dispatcher settings are the mechanism, as-is) | `js/main.mjs` |
| `python` | `concurrent.futures.ThreadPoolExecutor(32)` + `http.client`, fresh connection per request. Python's stdlib has **no async HTTP client**, so threads are the concurrent mechanism (documented deviation from the async entries; workload identical) | `python/main.py` |
| `java` | `java.net.http.HttpClient` `sendAsync` per request, futures joined per wave, pinned to `Version.HTTP_1_1` (see deviations) | `java/Main.java` |
| `cp3` | `std/network` `fetch()` in a declared-typed `async fn ... : Promise<i64>` per request, waves joined with `await Promise.all(promises)` over a runtime-built array (see cp3 notes) | `cp3/src/index.cp3`, `cp3/package.json` |
| `goose` | - **omitted, see below** (no entry file) | - |

### Deviations / notes per language

* **cpp / rust - hand-framed clients.** Neither standard library has
  sockets-as-HTTP (C++ std has no sockets at all; Rust std has
  `TcpStream` but no HTTP). Both entries therefore write the request
  head by hand (`Connection: close`, one connection per request),
  parse the response head for status and `Content-Length`, read
  exactly that many body bytes, and compare byte-for-byte. C++ uses
  Winsock2 headers on Windows exactly like the existing cpp network
  entries (`-lws2_32`), BSD sockets elsewhere.
* **java - pinned to HTTP/1.1.** `HttpClient` defaults to HTTP/2;
  against this HTTP/1.1 mock the default produced h2c-upgrade
  attempts and, in isolated diagnosis, `ConnectException` /
  `ClosedChannelException` failures (97 errors / 28.5 s in one diag
  run at REQUESTS=6000). `.version(HttpClient.Version.HTTP_1_1)` is
  the whole fix - the mock contract is HTTP/1.1 - after which Java
  matched with no errors (see verification record).
* **go - transport pool sized to the wave.** With the default
  `MaxIdleConnsPerHost` of 2 a 32-wave would still work (new
  connections are opened on demand), but pooling 32 connections per
  host is the idiomatic concurrent-client setting and matches the
  wave design. This is the one place a client configures its pool;
  JS and cp3 clients use their runtimes' defaults untouched.
* **cp3 - fetch notes.** The entry is the probe-proven natural
  spelling and nothing else: one `async function fetchOne(n: i64):
  Promise<i64>` doing `await fetch(url, {timeout: 10000})`, checking
  `res.status`, `await res.text()`, and exact body equality; waves
  collect `Promise<i64>[]` in a runtime array and `await
  Promise.all(promises)`. No `.then` reassignment chains are used
  (cp3 types those `Promise<unknown>`). This compiles and runs as
  written - no typing quirk blocked the declared-typed wave pattern.
  Two runtime facts shape cp3's behaviour (from
  `src/std/network/runtime/runtime_fetch.cpp`): fetch is
  **one request per connection** (`Connection: close`, no connection
  reuse), so a 2500-request rep is 2500 fresh connections from libuv,
  launched 32 at a time. Under heavy machine contention (parallel
  benchmark lanes saturating CPU and ephemeral ports) isolated
  diagnosis runs of the cp3 client at REQUESTS=6000 intermittently
  failed connects with the verbatim error
  `Error: std/network: could not connect to 127.0.0.1:<port>`
  (144 and 877 failures in two diag runs; failures began around
  n=203 in the first wave and spread). That is a burst-connect /
  TIME_WAIT pressure effect on the one-shot fetch transport, not a
  validation or typing failure - bodies that did arrive validated
  exactly. In the clean-machine final verification below cp3 matched
  fully. No retry or in-client pacing was added (the runner's fresh
  mock port per language is harness isolation between trials, not
  inside any measured client run): the workload is the workload, and
  connect failures are counted by the same ERR rule as every other
  language.
* **goose - omitted.** The vendored goose stdlib
  (`benchmarks/runner/goose/stdlib`: base64, binary, csv, dictionary,
  exception, json, math, os, regex, std, vec) has no http/tcp/socket
  client surface at all - there is no real HTTP/TCP client to write
  the entry against. Per the case rules goose is therefore omitted
  (in `runner.py`'s omit dict and here) rather than faked with a
  doomed `import net;` attempt file.

## Custom runner design

`benchmarks/runner/benchlib.py`'s `compute_case_main` cannot drive
this case: it has no way to own a long-lived mock server, and client
argv is static (the port here is ephemeral and known only after the
server binds). So `runner.py` is a custom driver following the
durable-checkpoint precedent - same state protocol
(`state:started`, `state:running-lang:<lang>`, `state:omit-lang:...`,
`state:skip-lang:...`, `state:done`, final `RESULT <json>`) and the
same RESULT payload shape as `compute_case_main`
(`task=network/http-client-concurrent`, `table=compute`, `header`,
`expected`, `rows`, `omits` with `kind: omit|skip`), rendering through
`benchlib.print_compute_table` unchanged.

Row shape mirrors `run_compute_trial` exactly:
`{language, build_ms, runs_ms, output, note, peak_rss_mb, binary_kb}`
plus `output_error` on output mismatch (with `runs_ms` cleared, like
the compute trial) and an extra `match` bool. Builds reuse benchlib
patterns (`try_cp3_build`, `run_command`, `up_to_date`,
`rust_target_args`, `stripped_size_kb`) into `benchlib.BUILD`
(`BENCH_CASE_CACHE/.bench-build` under the suite); runs are measured
with `benchlib.run_measured`. Args come from `benchlib._case_parser`
(`--reps` etc., forwarded by the suite).

Benchlib helper gaps hit (worked around inside `runner.py`, no
benchlib edits):

1. No runner-owned-server / dynamic-port support in
   `compute_case_main` (the reason this driver is custom at all).
2. `compute_build_spec`'s cpp argv omits `-lws2_32`, which this
   Winsock client needs on Windows; the runner's cpp build mirrors
   `prepare_new_server_entry`'s cpp argv instead.

## Run one by hand

Under the suite the case is driven exactly like every other custom
case (discovered by `run_suite.py`, env `BENCH_CASE_DIR` /
`BENCH_CASE_CACHE` / `BENCH_CP3C` / `PYTHONPATH=benchmarks/runner`,
cwd = the case cache copy). Standalone verification is the same
shape against a copy of the folder:

```bash
# from the repo root; <copy> is a scratch copy of this case folder
BENCH_CASE_DIR=<copy> BENCH_CASE_CACHE=<copy> \
BENCH_CP3C=<repo>/build/windows-release/bin/cp3c.exe \
PYTHONPATH=<repo>/benchmarks/runner \
python <copy>/runner.py --reps 1
```

(Windows PowerShell: set the same variables in `$env:` form, run from
the copy directory.) Each client entry also runs standalone against
any server implementing the contract above, e.g.
`node js/main.mjs <port>`, `python python/main.py <port>`,
`<built cp3 exe> <port>` - port is `argv[1]` in every entry
(default 8080 where a default makes sense).

## Verification record (2026-12-10, standalone temp-copy runner, `--reps 1`)

Method: the case folder was copied to a scratch temp directory, the
runner was executed there with `BENCH_CASE_DIR`/`BENCH_CASE_CACHE`
set to the copy, `BENCH_CP3C` to `build/windows-release/bin/cp3c.exe`
(cp3c 0.3.1) and `PYTHONPATH` to `benchmarks/runner`, `--reps 1`. The
temp copy (and all build artifacts) was deleted afterwards; the real
case folder contains sources only. No suite run was performed.

Result: clean `state:started` ... `state:done` + `RESULT` line,
runner exit 0, and - scoped to this run's own processes (the machine
runs unrelated user/benchmark processes, which were left alone) - no
lingering python process referencing the temp folder and no listener
left behind: the mock server lives in the runner process and is shut
down in `finally` before `state:done`.

Historical record at the previous REQUESTS=5000 (superseded by the
2500 adjustment above; the suite rerun at 2500 is what results.md
records):

| language | stdout | match | wall (1 rep) | build |
| --- | --- | --- | --- | --- |
| cpp | `5000\nfold=387457500` | yes | 59797 ms | 5360 ms |
| rust | `5000\nfold=387457500` | yes | 27067 ms | 1160 ms |
| go | `5000\nfold=387457500` | yes | 2563 ms | 79940 ms |
| js | `5000\nfold=387457500` | yes | 2227 ms | - |
| python | `5000\nfold=387457500` | yes | 5921 ms | - |
| java | `5000\nfold=387457500` | yes | 5043 ms | 1744 ms |
| cp3 | `5000\nfold=387457500` | yes | 5377 ms | 46820 ms |
| goose | omitted (no client in vendored stdlib) | - | - | - |

Caveats, honestly scoped: this machine was concurrently running
other benchmark lanes during verification, so wall times (and the
isolated cp3/java diagnostics described above) are load-dependent -
the same binaries measured 3-10x apart between runs (e.g. cpp
21.7 s at REQUESTS=6000 in the first, quieter verification; go build
19.6 s there vs 79.9 s here). The output match is exact in every
language in the final run, which is the gate this case cares about;
the timings in the table are a record of that run, not a performance
claim. Toolchain on this machine: g++ 16.1.0 (MinGW-w64 UCRT), rustc
1.95.0 (`x86_64-pc-windows-gnu` target via benchlib's
`rust_target_args()` probe), Go (see run), Node (see run), OpenJDK
21.0.11, Python 3.14.5, cp3c 0.3.1 (`build/windows-release`).

## Results

_Updated 2026-12-12T16:48:19 by `python benchmarks/runner/run_benchmark.py --only http-client-concurrent --reps 1 --seconds 3 --latency 20 --warmup 10`._

```text
  * http-client-concurrent  expected = 2500
fold=96853750 | outbound concurrent HTTP client: 2500 GET /item requests in waves o..
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  js          815.1    815.1   815.1    -  3.58x faster    125.6        -
  cpp        1172.4   1172.4  1172.4    -  2.49x faster      6.7       57
  go         1182.9   1182.9  1182.9    -  2.47x faster     57.6     6290
  rust       1467.7   1467.7  1467.7    -  1.99x faster      6.3      858
  java       1946.6   1946.6  1946.6    -  1.50x faster    199.2        5
  python     2024.5   2024.5  2024.5    -  1.44x faster     24.4        -
  cp3        2918.8   2918.8  2918.8    -      baseline     21.8     8138
    +  output verified: 7/7 match oracle '2500\nfold=96853750'

gate: BIG WARN (fix this): http-client-concurrent: cp3 2919 ms is 2.49x cpp (1172 ms), tripwire 1.20x
gate: BIG WARN (fix this): http-client-concurrent: cp3 2919 ms is 1.99x rust (1468 ms), tripwire 1.20x
gate: BIG WARN (fix this): http-client-concurrent: cp3 2919 ms is 2.47x go (1183 ms), tripwire 1.00x
gate: BIG WARN (fix this): http-client-concurrent: cp3 2919 ms is 3.58x js (815 ms), tripwire 1.00x
gate: BIG WARN (fix this): http-client-concurrent: cp3 2919 ms is 1.44x python (2025 ms), tripwire 1.00x
gate: BIG WARN (fix this): http-client-concurrent: cp3 2919 ms is 1.50x java (1947 ms), tripwire 1.00x
```
