# TechEmpower (Cache) — `tech-empower/cache`

TechEmpower FrameworkBenchmarks-style **cache** case: the single
`cached-queries` route, served from **Redis** with a **PostgreSQL**
cache-miss fallback. Each entry first looks up `world:<id>` in Redis;
on a miss it reads the row from PostgreSQL (seeded by
[`seed.sql`](seed.sql)) and populates the cache. Redis errors are
treated as misses, never as request failures. Entries exist in `cp3/`,
`cpp/`, `rust/`, `go/`, `js/` and `java/` (plus the `cpp-drogon`,
`rust-axum`, `go-gin` and `js-express` framework variants). Every entry
listens on `127.0.0.1:<port>` where the port is `argv[1]`
(JavaScript: `process.argv[2]`), default `8080`.

This folder is one of three sibling cases split from the original
six-route PostgreSQL case:

- [`../postgres/`](../postgres/) — the full six-route case against PostgreSQL.
- [`../plain/`](../plain/) — the database-free (`/plaintext`, `/json`) case.
- `cache/` (this folder) — `/cached-queries` only, against Redis + PostgreSQL.

## Route contract

| Route | Status | Content-Type | Body |
| --- | --- | --- | --- |
| `GET /cached-queries?queries=N` | 200 | `application/json` | JSON array of N world objects `{"id":<1..10000>,"randomNumber":<1..10000>}`; each `id` is random in `1..10000`; `randomNumber` is the Redis-cached value for `world:<id>` when present, otherwise the PostgreSQL `world.randomnumber` for that id (which is then written to Redis as `world:<id>`) |
| anything else | 404 | — | `not found` / empty body (entry-dependent) |

`queries` handling: missing/invalid/`<1` → `1`, `>500` → `500`
(clamped to `1..500`). A database failure on the miss path yields a
500 (the cp3 entry returns `{"error":"database error"}`; the other
entries return an empty 500 body).

There are deliberately **no** `/plaintext`, `/json`, `/db`, `/queries`,
`/fortunes` or `/updates` handlers in this case: requests to them fall
through to the 404 fallback above.

## Verification (runner)

Per language the runner checks, against the live server:

- `/cached-queries?queries=5` → 200, `application/json`, a list of
  length 5 whose elements are shape-valid (`id` and `randomNumber`
  integers in `1..10000`);
- a repeat `/cached-queries?queries=5` call → still length 5 and
  shape-valid (cached values persist across calls — that is expected);
- **Redis cross-check**: `docker exec <redis-container> redis-cli GET
  world:<id-of-first-returned-row>` must equal the `randomNumber`
  returned for that row;
- clamp: `/cached-queries?queries=0` → length 1;
- 404 fallback: an unknown path → 404.

Verification and load failures are counted in the row's `errors`.

## Seed data (`seed.sql`)

Applied inside the throwaway PostgreSQL container before any language
runs (re-running it drops and recreates both tables):

- `world(id, randomnumber)` — 10,000 rows, ids `1..10000`, each
  `randomnumber` set to `1 + (id * 7919 + 37) % 10000`. This is the table the
  cache-miss path reads.
- `fortune(id, message)` — the 12 standard TechEmpower fortunes. Kept
  from the original seed; this case does not serve `/fortunes`.

Unquoted identifiers fold to lowercase, so the column is
`world.randomnumber` in PostgreSQL even though the JSON key is
camelCase (`randomNumber`). The runner clears its private Redis database before each verification, then seeds all 10,000 keys before warmup. It requires 20 hits per timed response and zero misses.

## Environment variables

Entries read PostgreSQL settings from the environment and Redis
settings from `CP3_REDIS_*`; the runner points them at its containers'
mapped host ports:

| Variable | Default | Meaning |
| --- | --- | --- |
| `CP3_PG_HOST` | `127.0.0.1` | PostgreSQL host |
| `CP3_PG_PORT` | `5432` | PostgreSQL port |
| `CP3_PG_DB` | `helloworld` | database |
| `CP3_PG_USER` | `postgres` | user |
| `CP3_PG_PASSWORD` | `postgres` | password (the runner's container uses trust auth, so it is not consulted there) |
| `CP3_REDIS_HOST` | `127.0.0.1` | Redis host |
| `CP3_REDIS_PORT` | `6379` | Redis port |
| `PORT` | `8080` | listen port fallback where supported; `argv[1]` (`process.argv[2]` for JS) wins |

The cp3 entry additionally honours `CP3_PG_CONNINFO` when set (a libpq
conninfo string), falling back to the variables above.

## Per-language build / run

The runner builds into `benchlib.BUILD` (the suite's per-case build
dir) and records `build_ms` / `binary_kb` (stripped size where
applicable). Equivalent manual commands, from this folder:

- **cp3** — needs both the `postgres` and `redis` packages first:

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
`go-gin`, `js-express`, with `variant` set to `drogon` / `axum` /
`gin` / `express` respectively; base rows keep `variant: cache`).
All variants receive the same `CP3_PG_*` and `CP3_REDIS_*` environment
and the same `/cached-queries` verification / measurement as the base
entries.

| Entry | Stack | Build command | Run command |
| --- | --- | --- | --- |
| `cpp-drogon` (`cpp/drogon/`) | C++ / Drogon HTTP + ORM (libpq) + blocking RESP Redis client | `cmake -S cpp/drogon -B <build>/tech-empower-cpp-drogon-build -DCMAKE_PREFIX_PATH=<drogon-prefix>` then `cmake --build <build>/tech-empower-cpp-drogon-build --config Release` | `<build>/tech-empower-cpp-drogon-build/Release/tech-empower-cpp-drogon <port>` (the `Release/` subdir is generator-dependent; the runner locates the exe under the build dir) |
| `rust-axum` (`rust/axum/`) | Rust / Axum + Tokio + sqlx | `cargo build --release --manifest-path rust/axum/Cargo.toml` with `CARGO_TARGET_DIR=<build>/tech-empower-rust-axum-target` (Windows GNU-host form below) | `<build>/tech-empower-rust-axum-target/release/tech-empower-rust-axum <port>` (under `x86_64-pc-windows-gnu/release/` for the Windows GNU form) |
| `go-gin` (`go/gin/`) | Go / Gin + pgx (`pgxpool`) | `go build -o <build>/tech-empower-go-gin .` (in `go/gin/`) | `<build>/tech-empower-go-gin <port>` |
| `js-express` (`js/express/`) | Node / Express + cluster + `pg` Pool | `npm install --omit=dev` (in `js/express/`, only when `node_modules/express` is missing) | `node js/express/main.mjs <port>` |

Notes:

- **cpp-drogon** requires a Drogon install discoverable by CMake
  (`DrogonConfig.cmake` under `DROGON_PREFIX` / benchlib's
  `DROGON_PREFIX` / a `CMAKE_PREFIX_PATH` entry / a standard vcpkg
  `installed/x64-windows` prefix; the runner also searches
  `installed/x64-mingw-static`). Install with
  `vcpkg install drogon[postgres]:x64-windows` — the `postgres`
  feature pulls in `libpq` and the ORM, which `DbClient::newPgClient`
  needs. On this (MinGW, no-MSVC) machine the verified prefix is
  `C:\Users\Krishnesh\dev\vcpkg\installed\x64-mingw-static`
  (`drogon[postgres]:x64-mingw-static`); see `cpp/drogon/CMakeLists.txt`
  for the guarded workarounds that prefix needs. If no Drogon prefix
  is found the row still reports the fast build failure
  (`build failed: drogon not installed (DrogonConfig.cmake not found;
  install with: vcpkg install drogon:x64-windows)`) without invoking
  cmake.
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
`CP3_PG_PORT=<mapped PG port>`, `CP3_PG_DB=helloworld`,
`CP3_PG_USER=postgres`, `CP3_PG_PASSWORD=postgres`,
`CP3_REDIS_HOST=127.0.0.1` and `CP3_REDIS_PORT=<mapped Redis port>`
in the entry's environment.

## Running it

Standalone, one language (prints `state:…` lines and exactly one
`RESULT <json>` line on stdout; progress goes to stderr):

```sh
./cp3dev bench industry --case tech-empower/cache -- --selftest --lang go
# quicker smoke test:
./cp3dev bench industry --case tech-empower/cache -- --selftest --lang js --seconds 2 --warmup 10 --concurrency 4
```

Via the suite:

```sh
./cp3dev bench industry --only tech-empower/cache
```

### Measurement

The shared [k6 driver](../../../../../scripts/benchmarks/industry/http_load.js) measures `/cached-queries?queries=20`.
Each route gets its own warmup and constant-VU load. Throughput and latency
come from that same timed load. k6 is required. Set K6_PATH or put k6 on PATH.
The runner rotates the entry order between rounds and boots a new server
for each trial. It reports the medians of the trial RPS, p50 and p95 values
only when every trial passes. See the [suite methodology](../../../README.md)
for validation gates and interpretation.

## Docker lifecycle

Two containers per runner invocation, both removed afterwards:

- PostgreSQL: `cp3-te-pg-<pid>-<random4>` (`postgres:17`), seeded.
- Redis: `cp3-te-redis-<pid>-<random4>` (`redis:7-alpine`), started
  only after PostgreSQL is up and seeded, on the same daemon.

For each, the runner first checks that exact (unique) name does not
already exist and aborts that container's setup if it does (without
removing anything). Started as:

```sh
docker run -d --name <pg-name> -p 127.0.0.1:<free-port>:5432 \
  -e POSTGRES_HOST_AUTH_METHOD=trust -e POSTGRES_DB=helloworld \
  -e POSTGRES_USER=postgres postgres:17
docker run -d --name <redis-name> -p 127.0.0.1:<free-port>:6379 \
  redis:7-alpine
```

Readiness: PostgreSQL is polled with `docker exec <pg-name>
pg_isready -U postgres -d helloworld` (up to ~90 s), then seeded with
`docker cp seed.sql <pg-name>:/tmp/seed.sql` followed by
`docker exec <pg-name> psql -U postgres -d helloworld -v ON_ERROR_STOP=1 -f /tmp/seed.sql`
(with a short retry, since `pg_isready` can succeed against the
entrypoint's temporary init server). Redis is polled with
`docker exec <redis-name> redis-cli PING` until it answers `PONG`
(up to ~90 s).

In a `finally` block the runner runs `docker rm -f <exact name>` for
**both** containers it created (captured, non-failing, logged to
stderr only) — **and nothing else**. No other container is created,
stopped, or removed; any unrelated containers on the machine are
untouched. The conditional daemon shutdown is unchanged and applies
once, after both removals: Docker is shut down again only if this
run started it at entry (it was down, then became ready) and no
container outside the baseline running set captured at readiness is
running then. A daemon that was already running at entry is never
shut down.

If the docker CLI/daemon is unavailable (or startup/seed fails for
either container), the runner emits failed rows annotated `docker unavailable: …`, then exits 0 with
its single `RESULT` line instead of crashing without one.

## Deviations / known blockers

- **CP3** uses worker-local facades over one shared PostgreSQL pool and one shared Redis pool. The supervisor resolves the worker count before starting workers. Each pool has that many slots in total. Set `CP3_WORKERS` to override the logical CPU count for all entries. Set `CP3_BENCH_PACKAGE_DIR` to a directory containing the local `postgres.cp3pak` and `redis.cp3pak` to test unpublished builds. Otherwise the runner uses the pinned published versions.
- **cpp, rust, go, js, java** (stdlib entries) are
  standard-library-only: no PostgreSQL or Redis driver is used. Each
  implements a minimal hand-written PostgreSQL wire-protocol client
  supporting **trust (AuthenticationOk) and cleartext-password
  authentication only** (no MD5, SCRAM, or TLS), with a bounded
  connection pool (max worker count, one checkout per request), and a minimal
  inline-command RESP client for Redis (`GET`/`SET` only, with up to the worker count).
- **cpp-drogon**: PostgreSQL comes from Drogon's ORM `DbClient` pool
  (libpq). This Drogon install was built without hiredis, so Redis
  uses a minimal blocking RESP client (up to the worker count);
  see the comment in `cpp/drogon/main.cpp`. Redis errors are misses.
- **rust-axum**: PostgreSQL via sqlx (lazy pool, max worker count); Redis via a
  minimal inline-command RESP client over a tokio `TcpStream`, up to the worker count.
- **go-gin**: PostgreSQL via pgxpool (max worker count); Redis via a minimal
  inline-command RESP client over `net.Conn`, up to the worker count.
- **js-express**: PostgreSQL via the industry `pg` package `Pool`
  (one connection per cluster worker); Redis via `node-redis` with one client per worker.
