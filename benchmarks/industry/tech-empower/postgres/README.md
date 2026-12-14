# TechEmpower (PostgreSQL) — `tech-empower/postgres`

TechEmpower FrameworkBenchmarks-style server case: six GET routes, the
database-backed ones served from a real PostgreSQL seeded by
[`seed.sql`](seed.sql). Entries exist in `cp3/`, `cpp/`, `rust/`, `go/`,
`js/` and `java/`. Every entry listens on `127.0.0.1:<port>` where the
port is `argv[1]` (JavaScript: `process.argv[2]`), default `8080`.

## Routes

| Route | Status | Content-Type | Body |
| --- | --- | --- | --- |
| `GET /plaintext` | 200 | `text/plain` | Exactly `Hello, World!` (no trailing newline requirement beyond the exact text) |
| `GET /json` | 200 | `application/json` | Exactly the object `{"message":"Hello, World!"}` |
| `GET /db` | 200 | `application/json` | One random world row: `{"id":<1..10000>,"randomNumber":<1..10000>}` |
| `GET /queries?queries=N` | 200 | `application/json` | JSON array of N random world rows (same shape as `/db`); N clamped to `1..500` (missing/invalid/`<1` → 1, `>500` → 500) |
| `GET /fortunes` | 200 | `text/html; charset=utf-8` | HTML table (`<table><tr><th>id</th><th>message</th></tr>…<tr><td>id</td><td>message</td></tr>…</table>`); all 12 seeded fortunes **plus** one added at request time, `{id: 0, message: "Additional fortune added at request time."}`, i.e. 13 rows; messages HTML-escaped and sorted ascending by message |
| `GET /updates?queries=N` | 200 | `application/json` | Like `/queries` (N clamped `1..500`), but each returned world is first persisted with a **new random** `randomNumber` (`UPDATE world SET randomnumber=… WHERE id=…`); the returned `(id, randomNumber)` is the new stored value |

The runner verifies all six routes per language: exact plaintext
body + `text/plain`, exact JSON object + `application/json`, `/db`
shape/ranges, `/queries` at `5 → 5`, `0 → 1` and `9999 → 500`, the
13-row sorted `/fortunes` table containing id `0`, and — for
`/updates?queries=3` — that a returned `(id, randomNumber)` matches
the value actually stored in PostgreSQL (checked with
`docker exec … psql -Atc "SELECT randomnumber FROM world WHERE id=…"`).
Verification and load failures are counted in the row's `errors`.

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
points them at its container's mapped host port:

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

Measurement per language: boot time until `GET /plaintext` answers
(30 s budget), the six-route verification above, a warmup burst on
`/plaintext`, then closed-loop throughput (`--concurrency` threads
for `--seconds` seconds on `/plaintext` → `rps`) and `--latency`
sequential requests on `/json` → `p50`/`p95` ms. Suite flags come
from `benchlib._case_parser()` (`--seconds`, `--concurrency`,
`--latency`, `--warmup`, …).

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
  the runner still attempts the per-language builds and emits rows
  annotated `docker unavailable: …`, then exits 0 with its single
  `RESULT` line instead of crashing without one.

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
  (no MD5, SCRAM, or TLS), opening **one connection per HTTP
  request** and running that request's queries sequentially on it.
  They sort fortunes in application code (bytewise string compare),
  which produces the same order as the cp3 entry's `COLLATE "C"`.
- **Known upstream blocker (cp3 row may not build yet):** the
  `postgres-cp3` **v0.2.0 release pak is `formatVersion` 1**, which
  cp3 0.3.1 rejects as unsupported, and the package source also
  needs a native-mode migration before it can be rebuilt. Until
  upstream ships a rebuilt release, the cp3 row is expected to
  report a build diagnostic (`build failed: …`) rather than a
  measurement. This case does **not** claim the cp3 entry verified
  live; the other five entries are verified live against the seeded
  container.
