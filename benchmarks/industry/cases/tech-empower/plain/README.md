# TechEmpower (Plain) — `tech-empower/plain`

TechEmpower FrameworkBenchmarks-style server case, **plain variant**:
only the two database-free routes. There is **no database** in this
case — no PostgreSQL, no Redis, no Docker, no seeding. Every entry
needs no `CP3_PG_*` / `CP3_REDIS_*` environment and the cp3 entry
builds with **no `.cp3` packages installed**. Entries exist in
`cp3/`, `cpp/`, `rust/`, `go/`, `js/` and `java/`, plus framework
variants (`cpp-drogon`, `rust-axum`, `go-gin`, `js-express`). Every
entry listens on `127.0.0.1:<port>` where the port is `argv[1]`
(JavaScript: `process.argv[2]`), falling back to the `PORT`
environment variable, default `8080`.

The database-backed flavours of this case are the sibling folders
`../postgres/` (PostgreSQL-backed `/db`, `/queries`, `/fortunes`,
`/updates`) and `../cache/` (the same plus Redis-backed
`/cached-queries`). Those cases own their own `seed.sql`, Docker
lifecycle and `CP3_PG_*` / `CP3_REDIS_*` wiring; nothing of that
exists here.

## Routes

| Route | Status | Content-Type | Body |
| --- | --- | --- | --- |
| `GET /plaintext` | 200 | `text/plain` | Exactly `Hello, World!` |
| `GET /json` | 200 | `application/json` | Exactly the object `{"message":"Hello, World!"}` |
| anything else | 404 | — | (empty / `not found`) |

The runner verifies both routes per language: exact plaintext body +
`text/plain`, exact JSON object + `application/json`. Verification
and load failures are counted in the row's `errors`.

## Environment variables

| Variable | Default | Meaning |
| --- | --- | --- |
| `PORT` | `8080` | Listen port fallback; `argv[1]` (`process.argv[2]` for JS) wins |

That is all. No `CP3_PG_*`, no `CP3_REDIS_*`, no `CP3_PG_CONNINFO` —
the entries do not read any database settings (the runner strips any
inherited `CP3_PG_*` / `CP3_REDIS_*` variables from the server
environment defensively).

## Per-language build / run

The runner builds into `benchlib.BUILD` (the suite's per-case build
dir, with plain-specific output names so it never collides with the
postgres sibling's cached binaries in standalone mode) and records
`build_ms` / `binary_kb`. Equivalent manual commands, from this
folder:

- **cp3** — **no packages to install** (std/network only):

  ```sh
  cp3c check src/index.cp3        # in cp3/
  cp3c build src/index.cp3        # in cp3/
  <built-exe> <port>
  ```

- **cpp**:

  ```sh
  g++ -O2 -std=c++17 -pthread cpp/main.cpp -o tech-empower-plain-cpp   # + -lws2_32 on Windows
  ./tech-empower-plain-cpp <port>
  ```

- **rust**:

  ```sh
  CARGO_TARGET_DIR=<build>/tech-empower-plain-rust-target \
    cargo build --release --manifest-path rust/Cargo.toml
  <build>/tech-empower-plain-rust-target/release/tech-empower-plain-rust <port>
  ```

- **go**:

  ```sh
  go build -o tech-empower-plain-go .        # in go/
  ./tech-empower-plain-go <port>
  ```

- **js** (no build step; Node ≥ 18, standard library only):

  ```sh
  node js/main.mjs <port>
  ```

- **java**:

  ```sh
  javac -d tech-empower-plain-java-classes java/Main.java
  java -cp tech-empower-plain-java-classes Main <port>
  ```

### Framework variants

In addition to the standard-library entries above, the runner builds
and measures four framework variants (rows `cpp-drogon`, `rust-axum`,
`go-gin`, `js-express`, with `variant` set to `drogon` / `axum` /
`gin` / `express` respectively; base rows keep `variant: plain`).
All variants serve the same two routes and get the same verification
/ measurement as the base entries.

| Entry | Stack | Build command | Run command |
| --- | --- | --- | --- |
| `cpp-drogon` (`cpp/drogon/`) | C++ / Drogon HTTP | `cmake -S cpp/drogon -B <build>/tech-empower-plain-cpp-drogon-build -DCMAKE_PREFIX_PATH=<drogon-prefix>` then `cmake --build <build>/tech-empower-plain-cpp-drogon-build --config Release` | `<build>/tech-empower-plain-cpp-drogon-build/Release/tech-empower-plain-cpp-drogon <port>` (the `Release/` subdir is generator-dependent; the runner locates the exe under the build dir) |
| `rust-axum` (`rust/axum/`) | Rust / Axum + Tokio | `cargo build --release --manifest-path rust/axum/Cargo.toml` with `CARGO_TARGET_DIR=<build>/tech-empower-plain-rust-axum-target` (Windows GNU-host form below) | `<build>/tech-empower-plain-rust-axum-target/release/tech-empower-plain-rust-axum <port>` (under `x86_64-pc-windows-gnu/release/` for the Windows GNU form) |
| `go-gin` (`go/gin/`) | Go / Gin | `go build -o <build>/tech-empower-plain-go-gin .` (in `go/gin/`) | `<build>/tech-empower-plain-go-gin <port>` |
| `js-express` (`js/express/`) | Node / Express + cluster | `npm install --omit=dev` (in `js/express/`, only when `node_modules/express` is missing) | `node js/express/main.mjs <port>` |

Notes:

- **cpp-drogon** requires a Drogon install discoverable by CMake
  (`DrogonConfig.cmake` under `DROGON_PREFIX` / benchlib's
  `DROGON_PREFIX` / a `CMAKE_PREFIX_PATH` entry / a standard vcpkg
  `installed/x64-windows` prefix; the runner also searches
  `installed/x64-mingw-static`). Install with
  `vcpkg install drogon:x64-windows` (on this machine:
  `drogon:x64-mingw-static`, MinGW g++ / Ninja — there is no MSVC).
  The plain entry uses only Drogon's HTTP server, no ORM/DbClient.
  If no Drogon prefix is found the row still reports the fast build
  failure (`build failed: drogon not installed
  (DrogonConfig.cmake not found; install with: vcpkg install
  drogon:x64-windows)`) without invoking cmake.
- **rust-axum on Windows** needs a GNU-host rustup toolchain
  (`cargo +stable-x86_64-pc-windows-gnu build --release --target
  x86_64-pc-windows-gnu ...` with
  `CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER=gcc`), because its build
  scripts need a working host linker and the MSVC host `link.exe` may
  be missing. The runner uses that form automatically when
  `rustup toolchain list` shows a `*-x86_64-pc-windows-gnu`
  toolchain, and otherwise falls back to the benchlib rust target
  logic. Non-Windows: plain `cargo build --release`. The `sqlx`
  dependency remains in `Cargo.toml`/`Cargo.lock` (unused) so the
  lockfile stays consistent.
- **js-express** runs `npm install --omit=dev` automatically if
  `node_modules/express` is missing (in suite mode that is the cache
  copy); no `node_modules` are committed. The `pg` dependency is gone
  (unused in the plain entry).

## Running it

Standalone, one language (prints `state:…` lines and exactly one
`RESULT <json>` line on stdout; progress goes to stderr). **No Docker
is needed or invoked** — this runner contains no Docker code path at
all and works with Docker completely absent:

```sh
python runner.py --selftest --lang go
# quicker smoke test:
python runner.py --selftest --lang js --seconds 2 --latency 50 --warmup 10 --concurrency 4
```

Via the suite:

```sh
python benchmarks/industry/runner/run_benchmark.py --only tech-empower/plain
```

Measurement per language: boot time until `GET /plaintext` answers
(30 s budget), verification of `/plaintext` and `/json`, a warmup
burst on `/plaintext`, then throughput for `--seconds` seconds on
`/plaintext` at `--concurrency` → `rps`, and `--latency` sequential
requests on `/json` → `p50`/`p95` ms. Suite flags come from
`benchlib._case_parser()` (`--seconds`, `--concurrency`,
`--latency`, `--warmup`, …).

### Load measurement (`rps`)

Throughput is measured with [k6](https://grafana.com/docs/k6/latest/)
when available, because the Python `http.client` thread generator is
GIL/connection-churn bound and unreliable for throughput numbers.
The runner runs [`load/k6.js`](load/k6.js) as:

```sh
k6 run --quiet \
  --env BASE_URL=http://127.0.0.1:<port> \
  --env ROUTE=plaintext \
  --env VUS=<--concurrency> \
  --env DURATION=<--seconds>s \
  --summary-export <tempfile>.json load/k6.js
```

with a timeout of `--seconds + 120` s. It then parses the
summary-export JSON — `metrics.http_reqs` (`count` / `duration` or
`rate` → `rps` and the row's `requests`) and
`metrics.http_req_failed` (`rate × count` → load errors) — and
appends `load=k6` to the row note. A non-zero k6 exit whose summary
still parses (e.g. the script's `http_req_failed: rate==0`
threshold tripping) is used the same way, with its failed requests
counted as errors. Only `rps`/`requests` come from k6: the row's
`p50`/`p95` remain the sequential Python `/json` latency, preserving
row semantics.

`load/k6.js` is a constant-VU scenario (`executor: "constant-vus"`,
`exec: "runRoute"`) driven entirely by env vars: `BASE_URL`
(default `http://127.0.0.1:8080`), `ROUTE` (`plaintext|json`,
default `plaintext`), `VUS` (default `20`), `DURATION` (default
`"10s"`). Its checks are cheap sanity checks (status 200 plus a
per-route body check); correctness verification stays in
`runner.py`.

If k6 is missing or its run/summary fails, the runner logs
`load: k6 not available/failed (<diag>); using python load` to
stderr and falls back to the existing Python closed-loop thread
load on `/plaintext` — never crashing the trial for a loadgen
failure.

Install k6 from the [grafana/k6 releases](https://github.com/grafana/k6/releases)
(page) or your package manager, put it on `PATH`, or point the
runner at a specific binary with the `K6_PATH` environment variable
(`K6_PATH` wins over `PATH`). The runner never downloads k6 itself.
The Python fallback is used automatically when neither is available.

## Docker

None. The plain case has no database, so the runner starts no
containers, seeds nothing, and never probes or starts a Docker
daemon. It works with Docker completely absent (no `docker:` lines
are ever printed).

## Deviations / known notes

- **cp3** is stdlib-only (`std/network`); the `postgres` and `redis`
  packages used by the sibling cases are not imported and do not need
  to be installed (`cp3 install` is never run by this runner).
- **cpp, rust, go, js, java** are standard-library-only in this case:
  no hand-written PostgreSQL wire client, no RESP client, no pools —
  just the two static routes over each language's built-in HTTP
  server/stack.
- **cpp-drogon** is Drogon HTTP only (no ORM); **rust-axum** keeps
  its (now unused) `sqlx` dependency for lockfile consistency;
  **go-gin** has no pgxpool; **js-express** has no `pg` dependency.
