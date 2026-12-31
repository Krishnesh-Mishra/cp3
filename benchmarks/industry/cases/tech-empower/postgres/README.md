# TechEmpower (PostgreSQL) — `tech-empower/postgres`

TechEmpower FrameworkBenchmarks-style server case restricted to the
database-backed routes, served from a real PostgreSQL seeded by
[`seed.sql`](seed.sql). Entries exist in `cp3/`, `cpp/`, `rust/`, `go/`,
`js/` and `java/`, plus the framework variants `cpp-drogon`,
`rust-axum`, `go-gin` and `js-express`. Every entry listens on
`127.0.0.1:<port>` where the port is `argv[1]` (JavaScript:
`process.argv[2]`), default `8080`.

This is one of three sibling TechEmpower cases split by backing
store:

- **`plain/`** — the database-free routes `GET /plaintext` and
  `GET /json`.
- **`postgres/`** (this folder) — the PostgreSQL-backed routes
  `/db`, `/queries`, `/fortunes`, `/updates`.
- **`cache/`** — the Redis-backed route `GET /cached-queries`.

Only the four Postgres routes below are served here; everything else
(including `/plaintext`, `/json` and `/cached-queries`) falls through
to the 404 fallback.

## Routes

| Route | Status | Content-Type | Body |
| --- | --- | --- | --- |
| `GET /db` | 200 | `application/json` | One random world row: `{"id":<1..10000>,"randomNumber":<1..10000>}` |
| `GET /queries?queries=N` | 200 | `application/json` | JSON array of N random world rows (same shape as `/db`); N clamped to `1..500` (missing/invalid/`<1` → 1, `>500` → 500) |
| `GET /fortunes` | 200 | `text/html; charset=utf-8` | HTML table (`<table><tr><th>id</th><th>message</th></tr>…<tr><td>id</td><td>message</td></tr>…</table>`); all 12 seeded fortunes **plus** one added at request time, `{id: 0, message: "Additional fortune added at request time."}`, i.e. 13 rows; messages HTML-escaped and sorted ascending by message |
| `GET /updates?queries=N` | 200 | `application/json` | Like `/queries` (N clamped `1..500`), but each returned world is first persisted with a **new random** `randomNumber` (`UPDATE world SET randomnumber=… WHERE id=…`); the returned `(id, randomNumber)` is the new stored value |
| anything else | 404 | — | `not found` fallback (empty/text body by entry) |

The runner verifies the four routes per language: `/db` shape/ranges,
`/queries` at `5 → 5`, `0 → 1` and `9999 → 500`, the 13-row sorted
`/fortunes` table containing id `0`, and — for `/updates?queries=3` —
that a returned `(id, randomNumber)` matches the value actually stored
in PostgreSQL (checked with
`docker exec … psql -Atc "SELECT randomnumber FROM world WHERE id=…"`).
Verification failures are attributed to the failing route's row (see
"Per-route measurement"); load/latency failures count as that row's
`errors`.

## Seed data (`seed.sql`)

Applied inside the throwaway container before any language runs
(re-running it drops and recreates both tables):

- `world(id, randomnumber)` — 10,000 rows, ids `1..10000`, each
  `randomnumber` set to `1 + (id * 7919 + 37) % 10000`.
- `fortune(id, message)` — the 12 standard TechEmpower fortunes
  (ids `1..12`).

Unquoted identifiers fold to lowercase, so the columns are
`world.randomnumber` / `fortune.message` in PostgreSQL even though
the JSON keys are camelCase (`randomNumber`).

## Environment variables

Entries read PostgreSQL settings from the environment; the runner
points them at its container's mapped host port. This case uses only
the `CP3_PG_*` variables (plus `PORT`):

| Variable | Default | Meaning |
| --- | --- | --- |
| `CP3_PG_HOST` | `127.0.0.1` | PostgreSQL host |
| `CP3_PG_PORT` | `5432` | PostgreSQL port |
| `CP3_PG_DB` | `helloworld` | database |
| `CP3_PG_USER` | `postgres` | user |
| `CP3_PG_PASSWORD` | `postgres` | password (the runner's container uses trust auth, so it is not consulted there) |
| `PORT` | `8080` | listen port fallback where supported; `argv[1]` (`process.argv[2]` for JS) wins |

The cp3 entry additionally honours `CP3_PG_CONNINFO` when set
(a libpq conninfo string), falling back to the variables above.

## Per-language build / run

The runner builds into `benchlib.BUILD` (the suite's per-case build
dir) and records `build_ms` / `binary_kb` (stripped size where
applicable). Equivalent manual commands, from this folder:

- **cp3** — needs the `postgres` package first (see Deviations):

  ```sh
  cd cp3
  cp3c install
  cp3c build src/index.cp3
  <built-exe> <port>
  ```

  The runner restores `cp3/config/lock.json` and builds in `cp3/.cp3/`. When
  `CP3_BENCH_PACKAGE_DIR` is set, the runner prints the isolated project
  path under the case build directory. Inspect that project's `config/lock.json`
  and `.cp3/` to see the local dependencies and generated files.

- **cpp**:

  ```sh
  g++ -O2 -std=c++17 -pthread cpp/main.cpp -o tech-empower-cpp   # + -lws2_32 on Windows
  ./tech-empower-cpp <port>
  ```

- **rust**:

  ```sh
  CARGO_TARGET_DIR=<build>/tech-empower-rust-target \
    cargo build --release --manifest-path rust/Cargo.toml
  <build>/tech-empower-rust-target/release/tech-empower-rust <port>
  ```

- **go**:

  ```sh
  go build -o tech-empower-go .        # in go/
  ./tech-empower-go <port>
  ```

- **js** (no build step; Node ≥ 18, standard library only):

  ```sh
  node js/main.mjs <port>
  ```

- **java**:

  ```sh
  javac -d tech-empower-java-classes java/Main.java
  java -cp tech-empower-java-classes Main <port>
  ```

### Framework variants

In addition to the standard-library entries above, the runner builds
and measures four framework variants (rows `cpp-drogon`, `rust-axum`,
`go-gin`, `js-express`; row `variant` is still `postgres-<route>` per
route — see below). All variants receive the same `CP3_PG_*`
environment and the same four-route verification / measurement as the
base entries.

| Entry | Stack | Build command | Run command |
| --- | --- | --- | --- |
| `cpp-drogon` (`cpp/drogon/`) | C++ / Drogon HTTP + ORM (libpq) | `cmake -S cpp/drogon -B <build>/tech-empower-cpp-drogon-build -DCMAKE_PREFIX_PATH=<drogon-prefix>` then `cmake --build <build>/tech-empower-cpp-drogon-build --config Release` | `<build>/tech-empower-cpp-drogon-build/Release/tech-empower-cpp-drogon <port>` (the `Release/` subdir is generator-dependent; the runner locates the exe under the build dir) |
| `rust-axum` (`rust/axum/`) | Rust / Axum + Tokio + sqlx | `cargo build --release --manifest-path rust/axum/Cargo.toml` with `CARGO_TARGET_DIR=<build>/tech-empower-rust-axum-target` (Windows GNU-host form below) | `<build>/tech-empower-rust-axum-target/release/tech-empower-rust-axum <port>` (under `x86_64-pc-windows-gnu/release/` for the Windows GNU form) |
| `go-gin` (`go/gin/`) | Go / Gin + pgx (`pgxpool`) | `go build -o <build>/tech-empower-go-gin .` (in `go/gin/`) | `<build>/tech-empower-go-gin <port>` |
| `js-express` (`js/express/`) | Node / Express + `pg` Pool + cluster | `npm install --omit=dev` (in `js/express/`, only when `node_modules/express` is missing) | `node js/express/main.mjs <port>` |

Notes:

- **cpp-drogon** requires a Drogon install discoverable by CMake
  (`DrogonConfig.cmake` under `DROGON_PREFIX` / benchlib's
  `DROGON_PREFIX` / a `CMAKE_PREFIX_PATH` entry / a standard vcpkg
  `installed/x64-windows` prefix; the runner also searches
  `installed/x64-mingw-static`). Install with
  `vcpkg install drogon[postgres]:x64-windows` — the `postgres` feature
  pulls in `libpq` and the ORM, which `DbClient::newPgClient` needs.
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
  logic. Non-Windows: plain `cargo build --release`.
- **js-express** runs `npm install --omit=dev` automatically if
  `node_modules/express` is missing (in suite mode that is the cache
  copy); no `node_modules` are committed.

In every case the runner sets `CP3_PG_HOST=127.0.0.1`,
`CP3_PG_PORT=<mapped container port>`, `CP3_PG_DB=helloworld`,
`CP3_PG_USER=postgres`, `CP3_PG_PASSWORD=postgres` in the entry's
environment.

## Running it

Standalone, one language (prints `state:…` lines and exactly one
`RESULT <json>` line on stdout; progress goes to stderr):

```sh
./cp3dev bench industry --case tech-empower/postgres -- --selftest --lang go
# quicker smoke test:
./cp3dev bench industry --case tech-empower/postgres -- --selftest --lang js --seconds 2 --warmup 10 --concurrency 4
```

Via the suite:

```sh
./cp3dev bench industry --only tech-empower/postgres
```

### Measurement

The shared [k6 driver](../../../../../scripts/benchmarks/industry/http_load.js) measures `/db`, `/queries?queries=20`, `/fortunes` and `/updates?queries=20`.
Each route gets its own warmup and constant-VU load. Throughput and latency
come from that same timed load. k6 is required. Set K6_PATH or put k6 on PATH.
The runner rotates the entry order between rounds and boots a new server
for each trial. It reports the medians of the trial RPS, p50 and p95 values
only when every trial passes. See the [suite methodology](../../../README.md)
for validation gates and interpretation.

## Docker lifecycle

- One container per runner invocation, named
  `cp3-te-pg-<pid>-<random4>`. The runner first checks that exact
  name does not already exist and aborts docker setup if it does.
- Started as:

  ```sh
  docker run -d --name <name> -p 127.0.0.1:<free-port>:5432 \
    -e POSTGRES_HOST_AUTH_METHOD=trust -e POSTGRES_DB=helloworld \
    -e POSTGRES_USER=postgres postgres:17
  ```

- Readiness is polled with `docker exec <name> pg_isready -U postgres
  -d helloworld` (up to ~90 s), then seeded with
  `docker cp seed.sql <name>:/tmp/seed.sql` followed by
  `docker exec <name> psql -U postgres -d helloworld -v ON_ERROR_STOP=1 -f /tmp/seed.sql`.
- In a `finally` block the runner runs `docker rm -f <exact name>`
  (captured, non-failing, logged to stderr only) — **and nothing
  else**. No other container is created, stopped, or removed; any
  unrelated containers on the machine are untouched.
- If the docker CLI/daemon is unavailable (or startup/seed fails),
  the runner emits one failed row per route annotated `docker unavailable: …`, then
  exits 0 with its single `RESULT` line instead of crashing without
  one. When the daemon is down at entry the runner also tries to
  auto-start Docker (Docker Desktop / service) and, at teardown,
  shut it down again only if this run started it and no container
  outside the baseline captured at readiness is running then; a
  daemon that was already running is never shut down.

## Deviations / known blockers

- **CP3** uses worker-local facades over one shared PostgreSQL pool. The supervisor resolves the worker count before starting workers. Each pool has that many slots in total. Set `CP3_WORKERS` to override the logical CPU count for all entries. Set `CP3_BENCH_PACKAGE_DIR` to a directory containing the local `postgres.cp3pak` to test unpublished builds. Otherwise the runner uses the pinned published versions.
- **cpp, rust, go, js, java** are standard-library-only: no
  PostgreSQL driver is used. Each implements a minimal hand-written
  PostgreSQL wire-protocol client supporting **trust
  (AuthenticationOk) and cleartext-password authentication only**
  (no MD5, SCRAM, or TLS). Connections come from a bounded pool
  (max worker count) added for this case; one checkout serves a request's
  pipelined statements. Each statement has a separate simple-query frame
  and ReadyForQuery response. Like CP3, they add the request-time fortune and
  sort the full list in application code.
- **Go Gin** pipelines parameterized statements with a separate Sync per
  execution. **CP3** uses the same protocol boundaries when the local
  PostgreSQL driver provides `queryMany`. The pinned driver sends queries
  serially. **Rust Axum** runs up to eight SQLx operations concurrently per
  request against its shared pool. This can use multiple connections.
- The runner uses **postgres-cp3 v0.4.0** and installs that release when
  needed. Its published native binding targets Windows x64.
