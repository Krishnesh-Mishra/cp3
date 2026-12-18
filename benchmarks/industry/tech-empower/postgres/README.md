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
  `randomnumber` a random integer in `1..10000`.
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
  cp3 install https://github.com/Krishnesh-Mishra/postgres-cp3   # if .cp3/packages/postgres is missing
  cp3c build src/index.cp3                                        # in cp3/
  <built-exe> <port>
  ```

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
python runner.py --selftest --lang go
# quicker smoke test:
python runner.py --selftest --lang js --seconds 2 --latency 50 --warmup 10 --concurrency 4
```

Via the suite:

```sh
python benchmarks/runner/run_benchmark.py --only tech-empower/postgres
```

Suite flags come from `benchlib._case_parser()` (`--seconds`,
`--concurrency`, `--latency`, `--warmup`, …).

### Per-route measurement

Measurement is **per route**: for each language the runner builds and
boots the entry **once**, verifies the four Postgres routes, then
emits **one row per (language, route)** — `language=<lang>`,
`variant="postgres-<route>"` with route ∈ `db|queries|fortunes|updates`:

- **Readiness/boot**: poll `GET /db` after seeding until it returns
  200 (30 s budget). The measured `boot_ms` is stamped on **every**
  row of that language (`runs_boot_ms=[boot_ms]` likewise).
- **Latency `p50`/`p95`**: `--latency` sequential requests on `/db`,
  measured **once per language** and reused on all four of its rows
  (so the p50/p95 columns are identical across a language's rows);
  latency errors are counted on the `db` row only.
- **Throughput `rps`/`requests` (per route)**: each route is driven
  for `--seconds` seconds **per route** at `--concurrency` —
  `/db`, `/queries?queries=20`, `/fortunes`, `/updates?queries=20`
  (so a language's throughput pass lasts `4 × --seconds` in total,
  plus per-route warmups). `rps`/`requests`/`errors` on a row belong
  to its own route; verification errors are attributed to their route
  by path prefix. A warmup burst (`--warmup`) hits the route about to
  be measured. Builds, `binary_kb`, attempts and peak RSS are shared
  by (identical on) the language's four rows.

`benchlib.print_server_table` consumes these rows unchanged: every
row carries `language`, `variant`, `build_ms`, `boot_ms`, `p50`,
`p95`, `rps`, `requests`, `errors`, `peak_rss_mb`, `binary_kb`,
`note`, `attempts`, `successful_runs`, `runs_rps` and `runs_boot_ms`.

### Load measurement (`rps`)

Throughput is measured with [k6](https://grafana.com/docs/k6/latest/)
when available, because the Python `http.client` thread generator is
GIL/connection-churn bound and unreliable for throughput numbers.
Per route, the runner runs [`load/k6.js`](load/k6.js) as:

```sh
k6 run --quiet \
  --env BASE_URL=http://127.0.0.1:<port> \
  --env ROUTE=<route> \
  --env QUERIES=20 \
  --env VUS=<--concurrency> \
  --env DURATION=<--seconds>s \
  --summary-export <tempfile>.json load/k6.js
```

(`QUERIES=20` is passed only for the `queries` and `updates` routes.)
with a timeout of `--seconds + 120` s. It then parses the
summary-export JSON — `metrics.http_reqs` (`count` / `duration` or
`rate` → that route row's `rps` and `requests`) and
`metrics.http_req_failed` (`rate × count` → that row's load errors) —
and appends `load=k6` to the row note. A non-zero k6 exit whose
summary still parses (e.g. the script's `http_req_failed: rate==0`
threshold tripping) is used the same way, with its failed requests
counted as errors. Only `rps`/`requests` come from k6: the rows'
`p50`/`p95` remain the shared sequential Python `/db` latency.

`load/k6.js` is a constant-VU scenario (`executor: "constant-vus"`,
`exec: "runRoute"`) driven entirely by env vars: `BASE_URL`
(default `http://127.0.0.1:8080`), `ROUTE` (`db|queries|fortunes|updates`,
default `db`), `VUS` (default `20`), `DURATION` (default `"10s"`) and
`QUERIES` (default `20`, used for the `queries`/`updates` routes).
Its checks are cheap sanity checks (status 200 plus a per-route body
check); correctness verification of the four routes stays in
`runner.py`.

If k6 is missing or its run/summary fails, the runner logs
`load: k6 not available/failed (<diag>); using python load` to stderr
and falls back to the Python closed-loop thread load on that route's
path — never crashing the trial for a loadgen failure.

Install k6 from the [grafana/k6 releases](https://github.com/grafana/k6/releases)
(page) or your package manager, put it on `PATH`, or point the runner
at a specific binary with the `K6_PATH` environment variable
(`K6_PATH` wins over `PATH`). The runner never downloads k6 itself.
The Python fallback is used automatically when neither is available.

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
  the runner still attempts the per-language builds and emits one
  build-only row per route annotated `docker unavailable: …`, then
  exits 0 with its single `RESULT` line instead of crashing without
  one. When the daemon is down at entry the runner also tries to
  auto-start Docker (Docker Desktop / service) and, at teardown,
  shut it down again only if this run started it and no container
  outside the baseline captured at readiness is running then; a
  daemon that was already running is never shut down.

## Deviations / known blockers

- **cp3** uses the third-party `postgres` package
  ([`Krishnesh-Mishra/postgres-cp3`](https://github.com/Krishnesh-Mishra/postgres-cp3),
  an async libpq client) with a shared connection pool
  (`poolCreate`/`poolQuery`/`poolQueryParams`); handlers never share
  a live connection. Its `/fortunes` sorts in PostgreSQL with
  `ORDER BY message COLLATE "C"` (byte order).
- **cpp, rust, go, js, java** are standard-library-only: no
  PostgreSQL driver is used. Each implements a minimal hand-written
  PostgreSQL wire-protocol client supporting **trust
  (AuthenticationOk) and cleartext-password authentication only**
  (no MD5, SCRAM, or TLS). Connections come from a bounded pool
  (max 16) added for this case; one checkout serves a request's
  sequential queries. They sort fortunes in application code
  (bytewise string compare), which produces the same order as the
  cp3 entry's `COLLATE "C"`.
- **postgres-cp3 v0.4.0:** `cp3 install
  https://github.com/Krishnesh-Mishra/postgres-cp3` installs the latest release.
  Use v0.4.0 with CP3 v0.4.1 and refresh an existing installation before building.
