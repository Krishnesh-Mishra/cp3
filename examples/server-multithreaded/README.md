# server-multithreaded

A multicore HTTP server built the CP3 way: a supervisor spawns N
isolated workers, and every worker runs the same single-threaded
`std/network` application — its own event loop, its own HTTP server,
its own module state and its own external-service clients — on one
common port. There is no shared memory, no global counter, and no
special multithreading option in the HTTP server: parallelism is
ordinary worker composition that you can read and edit.

This example is the generated shape for server projects (see
`design.md` §2): a supervisor entry, an editable cluster wrapper, and
the worker application developers actually write routes in.

## Architecture

```text
src/index.cp3                 supervisor (runs once)
  |  decides the worker count, then:
  v
src/cluster/index.cp3         editable cluster wrapper
  |  createServer({ threads: N })
  |  spawns N workers, installs one shutdown handler,
  |  retains every worker handle for the process lifetime
  v
  +-- Worker 0: src/app.cp3   own OS thread, own event loop,
  |                           own module state, own HTTP server,
  |                           own Redis/PostgreSQL clients
  +-- Worker 1: src/app.cp3   (identical, independent)
  +-- ...
  +-- Worker N: src/app.cp3

All workers serve the SAME public port (PORT, default 8080).
The supervisor serves no requests and creates no app clients.
Shared state lives in external services (Redis/PostgreSQL), reached
through per-worker connections -- never through shared CP3 objects.
```

| File | Role |
|---|---|
| `src/index.cp3` | Supervisor entry. Computes the worker count (argv or `os.cpus()`) and calls `createServer({ threads })` from the cluster wrapper. Executes once. |
| `src/cluster/index.cp3` | Editable wrapper. Spawns the workers, retains their handles, installs the single SIGINT/SIGTERM shutdown handler, logs startup pings and worker errors. This is the file to customize orchestration in. |
| `src/app.cp3` | The worker application. The file you normally edit: routes, handlers, per-worker state and per-worker clients. Runs once **per worker**. |

## How to run

Requires `cp3c` on your `PATH` (the scripts in `package.json` call it
by that plain name, so a copied project works anywhere):

```sh
cp3c run src/index.cp3            # workers = os.cpus()
cp3c run src/index.cp3 -- 4       # workers = 4
PORT=9000 cp3c run src/index.cp3 -- 2    # common port 9000, 2 workers
```

On Windows (PowerShell):

```powershell
$env:PORT = "9000"
cp3c run src/index.cp3 -- 2
```

Worker count: the first numeric program argument
(`process.argv[1]` under `cp3c run` — verified by dumping `argv`:
`argv[0]` is the built program path, `argv[1]` is the first program
argument; this is not Node's `argv[2]` convention). With no numeric
argument, the count is `os.cpus()` with a minimum of 1.

Port: the `PORT` environment variable, default `8080`. Workers are
threads in the supervisor's process, so each worker reads the same
process environment and binds the common port.

Other commands (also in `package.json`):

```sh
cp3c check src/index.cp3    # type-check (npm script: verify)
cp3c build src/index.cp3    # build a native executable (script: compile)
cp3c dev src/index.cp3      # watch/rebuild dev loop (script: develop)
cp3c run src/index.cp3      # run (script: start)
```

### Creating a project from this example

`cp3c create` copies `examples/<example>` into a new project:

```sh
cp3c create server-multithreaded myapp
cd myapp
cp3c run src/index.cp3 -- 4
```

(The `create` command is listed in `cp3c help` of current builds:
`create <example> <name>` — "Copy examples/<example> to ./<name> as
a new project".) Until you run it, copy this folder by hand; editing
`examples/server-multithreaded` itself changes nothing in an
already-created copy.

## Routes

| Route | Response |
|---|---|
| `GET /` | `{"service":"server-multithreaded","status":"ok"}` |
| `GET /healthz` | `{"status":"ok"}` |
| `GET /counter` | `{"counter":n}` — `n` increments **this worker's** counter |
| anything else | `404 {"error":"not found","path":"..."}` |

```sh
curl localhost:8080/healthz
curl localhost:8080/
curl localhost:8080/counter
curl localhost:8080/counter
```

## State isolation: `/counter` is the demo

`/counter` increments a **module-level** variable in `src/app.cp3`.
Every worker runs that file independently, so each worker has its own
counter starting at 0:

- With **1 worker**, sequential hits return `1, 2, 3, ...`.
- With **N workers**, a hit served by worker *k* returns worker *k*'s
  own small count. Repeated values across workers (e.g. several
  `{"counter":1}`) are the isolation evidence — there is no global
  sequence, and no locking, because nothing is shared.

The same rule covers everything else module-level in `app.cp3`:
caches, pools and clients are created once **per worker**. A client
created inside a request handler would be remade per request — avoid
that. A client created only in the supervisor does not exist in
workers, and a connected client must never be deep-copied into
another worker (messages deep-copy values; sockets and pending
promises stay with their owning worker).

> **Windows distribution caveat (verified 2026-12-15):** on Windows,
> N workers all bind the common port successfully (no bind conflict)
> and every request is answered, but sequential new connections were
> observed to be routed to a single listener — `/counter` returned a
> monotonic `1, 2, 3, ...` even with 2 and 4 workers running. In
> other words: the bind works, per-connection *distribution* across
> workers does not (yet) on this platform with the current
> `std/network`. Full multicore distribution on Windows depends on
> the common-port listener work in `std/network` (SO_REUSEPORT-style
> distribution where the OS supports it); until that lands and is
> proven, treat N>1 on Windows as "workers running, one effectively
> serving sequential connections", not as measured scaling. The
> `/counter` isolation demo shows distribution where the platform
> distributes.

## Connection-count math (per-worker clients)

Totals are always **workers × per-worker size**. The supervisor adds
none.

| Resource | Per worker (starting point) | Total with W workers |
|---|---|---|
| Redis | `concurrency: 1` | W connections (20 workers → 20, not 320) |
| PostgreSQL | pool max 1 | W pools, up to W connections (20 × max 16 → up to 320) |

Guidance:

- **Redis `concurrency: 1` is the default and usually enough.** The
  worker's single event loop interleaves other requests while one
  command awaits its reply, and handlers normally issue sequential
  commands. Keep the option in the client configuration so it can be
  raised for handlers that issue many parallel commands
  (`Promise.all` / pipelining) — most of the time you won't need to.
- **PostgreSQL pool max 1** is the starting point for sequential
  per-request queries on a single loop. Raise it only when measured
  query latency or genuinely parallel queries per request justify
  it. Total capacity is workers × pool max; 20 workers × pool 16 =
  320 potential connections is wasteful unless actually needed.
- Actual live connections also depend on eager vs lazy connection
  establishment and failures; verify with `CLIENT LIST` / `INFO
  clients` (Redis) or `pg_stat_activity` (PostgreSQL) when it matters.

This demo intentionally contains no database code — the counter shows
the same isolation with plain module state. When you add clients, add
them at module scope in `src/app.cp3` (per worker), never in
`src/index.cp3` or the cluster wrapper.

## Worker API notes (what the code relies on)

- `Worker` is an **ambient global** — there is no
  `import { Worker } from "std/worker"`. `new Worker("../app.cp3")`
  starts a worker thread immediately; there is no `.start()`.
- A file worker must **default-export** an arrow whose parameter is
  annotated `thread: Thread<In, Out>` (`src/app.cp3`). Module-level
  state in a worker file is re-initialized per worker.
- The worker path literal resolves **beside the file containing the
  `new Worker(...)` site**: in `src/cluster/index.cp3`,
  `"../app.cp3"` is `src/app.cp3`.
- Handles are owning and move-only. They cannot be stored in arrays
  or class fields (checker: CP3401), and a handle captured only by a
  closure does not survive its loop-local scope. The cluster wrapper
  therefore holds each handle in a **suspended async frame**
  (`spawnAndHold` recursion in `src/cluster/index.cp3`) for the
  process lifetime — the one place to simplify if/when handles become
  container-storable.
- Workers communicate only by deep-copied messages on the
  `Thread<In, Out>` channel. This example uses one startup ping per
  worker; HTTP traffic never crosses the channel. Edit
  `src/cluster/index.cp3` and `src/app.cp3` together to add your own
  coordination messages (e.g. a graceful-drain command).

## Shutdown

One supervisor-level handler (`process.on("SIGINT" | "SIGTERM", ...)`
in `src/cluster/index.cp3`, registered once) runs on Ctrl+C/SIGTERM;
the runtime then ends the process (130/143). Workers are threads in
the supervisor process — not child processes — so they end with it
and cannot be orphaned. Verified by terminating the process tree
after runs at N=1, 2 and 4 and confirming no program processes remain.

For graceful drain in a real app: stop accepting new connections in
each worker, let in-flight requests finish within a bounded
deadline, close its clients, then exit — orchestrate that from an
async worker-side message handler in `src/app.cp3`; signal listeners
themselves are synchronous and get no async grace period.

## Customizing

- **`src/app.cp3`** — routes, handlers, middleware, per-worker
  clients and caches. Everything here runs N times (once per worker).
- **`src/cluster/index.cp3`** — worker count enforcement, readiness
  logging, restart-on-error policy (currently: terminate the failed
  worker), shutdown forwarding, worker messaging. Keep exactly one
  spawn site and never destroy a live handle.
- **`src/index.cp3`** — how the count is chosen (argv vs `os.cpus()`),
  startup logging. Keep the app itself out of this file.

## Status / verification notes

Verified on Windows (2026-12-15) against a `cp3c` build including
P1.5 (`87699b2a` "feat(cli): resolve Worker sites in imported units":
graph-wide site scan, containing-folder resolution, bare `<name>.hpp`
worker-header include) using the final wrapper form
(`src/index.cp3` → `src/cluster/index.cp3` → `src/app.cp3` workers,
literal `"../app.cp3"`):

- `cp3c check` exits 0 for `src/index.cp3`, `src/cluster/index.cp3`
  and `src/app.cp3`.
- N=1: `/healthz` and `/` HTTP 200; `/counter` returned
  `1, 2, 3, 4` sequentially.
- N=2 and N=4: every worker listened on the same port (no bind
  conflicts), `/healthz` 8/8 HTTP 200; `/counter` monotonic
  (`1..8` at N=2, `1..12` at N=4) — single-listener routing, see the
  Windows caveat above. Per-worker isolation is therefore real in
  the code (separate counters) but not observable through sequential
  connections until connection distribution works.
- Shutdown: process-tree termination at every N left zero orphan
  `index.exe` processes.

(Before P1.5 landed, only entry-unit worker sites were scanned and
node-folder-relative header includes broke this layout; both are
fixed by the commit above — no example-side workaround remains.)
