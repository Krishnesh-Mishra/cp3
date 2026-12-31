---
title: "Choosing the right tool"
---
The mechanism pages reduce, in practice, to one recurring decision: *the work I am about to write — where should it run, and what may it touch?* This page is the decision guide. It assumes the mental model, workers, `parallel`, and `SharedResource` basics are understood, and exists to be consulted at design time, when picking wrongly is still cheap. Every row below states both halves of the decision — use when, and avoid when — because the avoid column is where the expensive mistakes live.

## The decision guide

Ask what the work *is* before asking how fast it should go. Each row is a complete answer for one shape of work:

| Your work is… | Reach for | Use when | Avoid when |
| --- | --- | --- | --- |
| One program, mostly awaiting I/O (requests, queries, sockets) | **Stay single-loop** (`createServer()`) | Handlers spend their time waiting; one loop already interleaves awaiting requests; counters/caches need no locks | A measured CPU-bound handler profile saturates the loop — waiting is not the bottleneck, computing is |
| The same I/O-bound app, but a measured CPU-bound handler profile bottlenecks one loop | **More loops** — a supervisor starting N [HTTP workers](./06-http-worker-clusters.md) | Synchronous handler computation (not awaiting) is the demonstrated ceiling; the app is stateless-ish or its state is external/per-loop by design | Handlers mostly await (fix the await first); state must be one global (islands will diverge); connection math (below) already exceeds the server's limits |
| A self-contained computation/program with its own lifecycle, state, or clients, talking back by messages | **A worker** (`new Worker(file)` or inline) | The work needs its own imports, clients, routes, or failure isolation; communication is message-shaped values; it must outlive/start/stop independently | The work is a short CPU burst with no state (→ `parallel`); the worker would need your loop's live objects (they cannot cross); you cannot retain its handle for its lifetime (retention page) |
| Repeated jobs that reuse initialization | [`WorkerPool`](./09-worker-pools.md) | The same task runs on independent workers | The caller needs a conversation with one worker |
| Independent computations with positional results | [`parallel.run`](./parallel/run.md) | Each callback returns its own type | The callback itself needs to await or mutate ordinary shared state |
| Folding a range into one value (sum, product, max, count…) | **[`parallel.reduce`](./parallel/reduce.md)** | Independent steps over a range, combined by returning values; accumulator is a plain value type | The fold needs to write shared state per step (return-and-combine instead); the accumulator would be a handle/object with identity (rejected — `CP3913`) |
| Visiting/filling a range independently (per-index work, indexed writes) | **[`parallel.for`](./parallel/for.md)** | Each index independent; the one blessed shared write is `a[i] = …` through the loop's own induction variable | Output order matters (threads interleave); writes use a computed index (refused — `CP3901`); work awaits |
| Many loops that must converge on **one** live pool/client (one Redis pool behind 20 loops) | **`SharedResource`** via the package's `shared: true` (or `getOrCreate` in your own package) | The object is meant to be one per process; its protocol tolerates many callers serialised on one owner thread with per-caller completions | The protocol is stateful per consumer (Pub/Sub subscription, session/cursor state — see the authoring guide); callers need independent tuning that changes identity; the "shared" thing is actually application data (→ external store) |
| Shared mutable *application* state (counters, sessions, queues every loop must see as one) | **An external store** (Redis/PostgreSQL) reached through per-loop (or shared) clients | The state must be exactly one thing, visible identically everywhere, surviving loops and restarts | The state is merely a connection/efficiency concern (→ `SharedResource`); a per-loop cache would do (islands, happily) |
| Exactly one coordinator must own a long-lived child process across many loops (a daemon, a subprocess with stdio lifecycle) | **[One child-process coordinator](./shared-resource-practice/child-process-coordinator.md)** — a single owner (typically behind `SharedResource`, worked in the [practice subchapter](./shared-resource-practice/child-process-coordinator.md)) feeding many loop-local handles/adapters | One subprocess must exist once (its stdio/protocol state is singular), while many loops issue it work and consume results | Each loop needs its *own* child (per-loop processes are correct then — no coordinator); the child's protocol is request/response per caller with no shared stream state (an ordinary shared client may suffice) |

Read the table by exclusion, which is how it will actually be used. If the work awaits, every `parallel` row is excluded (pool threads have no loop). If the workers must see one another's variables, workers *and* loops are excluded (islands, chapter 1) — the state belongs in an external store, or in the one object a `SharedResource` package shares. If the thing being shared is a live connection or pool, messages and `parallel` results are excluded (copies and returns are not live objects) — `SharedResource` is the only door. If the work is a burst of arithmetic with no lifecycle, workers are excluded as ceremony — `parallel` is the door. And if nothing is measurably saturated, every multi-loop row is excluded by rule two of the chapter index: start at one loop.

Two combinations occur constantly in real programs and are worth naming: **loops + shared pool** (multi-loop server, `shared: true` clients — the SharedResource motivation arithmetic), and **loops + external store** when the shared thing is application data rather than a connection (the store is reached per loop; its own internal pooling is the store's business). The supervisor cluster is the explicit-workers spelling of the first combination's left half. A third, quieter combination: **one loop + `parallel`** for the handler that is 95% awaiting and 5% heavy synchronous math — offload the math to the pool, keep the awaiting on the loop, and never make the loop count carry a computation problem.

## The scaling checklist

Before multiplying loops or workers, run this list. Every item is a cost that scale-out always charges; the checklist exists to see the bill before signing.

### 1. Connection math (do it on paper, first)

Totals are always **workers × per-worker size**, unless a sharing mechanism collapses the multiplier:

| Resource | Per loop (starting point) | W loops, unshared | W loops via `shared: true` |
| --- | --- | --- | --- |
| Redis | `concurrency: 1` | W connections (20 → 20; not 320) | 1 pool for the process |
| PostgreSQL | pool max 1 | W pools, up to W connections (20 × max 16 → up to **320**) | 1 pool for the process |

Worked example, unshared, 20 workers: Redis at concurrency 1 → 20 connections (fine). PostgreSQL at pool max 16 → 20 pools × up to 16 = up to 320 connections, most idle, all counted by the server against `max_connections` — and the failure arrives as connection refusals under load, not at startup, because lazy pools only open what they use. The shared column is the same deployment with one pool: the multiplier collapses, and the per-process object is created once on its owner thread (basics page).

Guidance that survives contact with production: Redis `concurrency: 1` per loop is usually enough — the loop interleaves other requests while one command awaits, and handlers issue sequential commands; raise it only for measured parallel-command handlers (`Promise.all`/pipelining). PostgreSQL pool max 1 is the starting point for sequential per-request queries on one loop; raise only against measured latency or genuinely parallel queries. Then verify against the server (`CLIENT LIST` / `INFO clients`; `pg_stat_activity`) — eager vs lazy establishment and failures move actual counts from paper ones. Do this arithmetic *before* the first scale-out, on paper, with the real W and the real per-worker sizes; it is five minutes that prevents the 320-connection incident.

### 2. Startup and replication costs

- **Replayed initialisers.** Each loop/worker re-runs module-scope code: connecting clients, filling caches, compiling routes, warming lazy subsystems. N loops pay N times, at startup and at every restart — and a slow startup (large seed data, schema introspection) becomes N slow startups that must all finish before the deployment is whole.
- **Duplicated memory.** Per-loop caches, indexes, arrays, and buffers exist N times. A 200 MB working set per loop × 20 loops is 4 GB of process memory — a capacity decision, not a detail, and it must be made against the host's real limits before deploy, not discovered by the OOM killer after.
- **Duplicated warm-up.** Caches fill per loop; connection pools establish per loop; the first requests after deploy pay cold prices N times over, on whichever loop the OS picks — and pinned connections mean an unlucky client can ride a cold loop for the connection's whole life.
- **Observability.** "Works on my single loop" proves little about the twenty-loop deployment; per-loop numbers (repeated `/counter` values, uneven cache hits, one loop's pool exhausted while others idle) need per-loop eyes. If your metrics are process-global, they will average away exactly the divergences this chapter warns about.

### 3. State audit (the chapter-1 exercise)

List every module-level variable and client in the app. For each, answer: *per-loop island (fine), shared via a sanctioned crossing (name it), or must move to an external store?* Anything answered with a shrug becomes a production incident with a small integer attached. Counters that must be globally exact, sessions, leader state: external store. Caches that may diverge: islands, happily. Pools that must be one: `shared: true`. Arrays used as registries/logs: external store or per-loop redesign — never "the global".

### 4. The measurement gate

Scale out only against evidence: a CPU profile showing handler computation (not awaiting) saturating one loop; a latency breakdown attributing the wait to computation; a load test where one loop is the demonstrated ceiling. "It feels slow" routes to the await, not to the loop count. And measure the specific shape before choosing: if the saturation is one synchronous computation inside otherwise-awaiting handlers, `parallel` (or one worker) fits and loop-count does not; if it is total request throughput across many stateless handlers, loops fit. The mechanisms are not interchangeable doses of "more fast"; each multiplies a different thing.

### 5. When *not* to scale out

- Handlers are I/O-bound (awaiting dominates) — more loops multiply islands, not throughput.
- Correctness depends on one global counter/cache/registry that you cannot move to a store or a shared resource.
- The server's connection budget is already spoken for by the fan-out arithmetic above.
- Startup is heavy (large per-loop initialisation) and deployments/restarts are frequent — N replays turn deploys into events.
- The bottleneck is one synchronous computation in one handler — offload it (`parallel`/a worker); loop count leaves that handler exactly as slow on its pinned loop.

## Worked decisions

Three short applications of the table and checklist, in the order you would actually run them.

**Scenario A — "Slow API, add threads?"** A single-loop server is slow. Profile first (measurement gate): handlers spend 80% of wall time awaiting PostgreSQL replies issued one-per-request in a loop, and 5% in a synchronous JSON-shaping step. The avoid column fires immediately: more loops multiply islands while the wait remains, and the connection math (20 loops × pool max 16) is a liability in waiting. Correct sequence: issue the queries in parallel (`Promise.all`-style fan-out) and fix any missing index; only then re-profile. If a CPU-bound remainder remains, it is one synchronous step → `parallel` offload or one worker, not loop count. Loops enter only if a composed handler *profile* later shows computation saturating one loop.

**Scenario B — "Reports are slow: 50k rows aggregated per request."** The aggregation is CPU work over a range, results combined by summation, no state, no awaiting inside the math. Table rows: `parallel.reduce` (fold) fits exactly; a worker would be ceremony (a managed program per request-shaped burst); more loops would run the same slow handler on more threads while every loop still blocks on its own aggregation. Capture discipline applies: closures read the rows, return partials, never write shared state. Measure range size before believing the speedup — below a few thousand rows the pool overhead can lose.

**Scenario C — "20 workers, PostgreSQL pool max 16, DB is refusing connections."** The checklist's first section, on paper: 20 × 16 = up to 320 potential connections against a server limit far below that. Two honest fixes, in order: (1) right-size per-worker pools for sequential per-request queries (max 1–2 usually suffices on one loop — the loop interleaves other requests while a query awaits), bringing the unshared total to 20–40; verify with `pg_stat_activity`. (2) If one process-wide pool is genuinely the design (clients meant to be one per process), use the package's `shared: true` so the multiplier collapses to one pool. What never fixes it: catching the refusal and retrying harder, or hand-sharing one raw pool object across loops (the wedge/crash pitfall).

## Choosing a communication or shared-memory pattern

- [Message ports](./08-message-ports.md) connect two typed endpoints, including ports transferred to another worker.
- Broadcast channels distribute copied announcements to other endpoints in a named process-local group.
- [Atomics](./07-atomics.md) coordinate individual integer fields in explicitly shared storage. Use atomic read-modify-write operations for counters and flags.
- Use `SharedResource` or a message-owning worker for protocols with more complex invariants or loop-affine objects.

## Common pitfalls

1. **Scaling loops to fix I/O latency.** Awaiting work does not saturate a loop; more loops multiply islands while the wait remains.
2. **Skipping the connection arithmetic.** The 320-connection surprise is discovered by the database's `max_connections`, at the worst possible moment.
3. **Putting must-be-global state in a variable.** Islands diverge silently; choose the external store (or the one sanctioned shared object) deliberately.
4. **Using `parallel` for work that holds connections or awaits.** Neither survives pool threads; computation returns values, objects live elsewhere.
5. **Using a worker for a CPU burst (or the pool for a lifecycle).** A managed program per arithmetic burst is ceremony; a transient pool call for month-long stateful work is a category error. Match the mechanism to the shape (table above).
6. **Sharing by hand (globals, captured clients) instead of by mechanism.** The SharedResource page's first pitfall — raw clients across threads, wedged loops and interleaved bytes — is the expensive form of improvising what `SharedResource` exists to provide.
7. **Using separate atomic loads and stores for one increment.** Use a single atomic read-modify-write.

## Recap

1. One loop for awaiting work; more loops only against a measured CPU-bound profile (a supervisor's HTTP workers) — and check the avoid column first.
2. Workers for self-contained programs with lifecycles and message-shaped communication; `parallel.run`/`reduce`/`for` for returning arithmetic; `SharedResource` for one live shared object (never for Pub/Sub-style stateful protocols — per-caller connections there); external stores for shared mutable application state; one coordinator when exactly one child process must serve many loops.
3. Always run the checklist: connection math (workers × per-worker pools, verified against the server), startup/memory replication costs, state audit, measurement gate — including the explicit when-not-to-scale list.
4. Transfer message ports or broadcast events for communication; use imported shared-memory views and atomic operations for numeric coordination.

## Next step

The mechanisms are placed and chosen. The [concurrency reference page](/api-reference/standard-library/concurrency.md) is the lookup companion to this chapter — signatures for `Worker`/`Thread`, `parallel.*`, and `SharedResource` in table form — the [practice subchapter](./shared-resource-practice/index.md) works the shared-object patterns end to end, and the [server chapter](../13-network/02-server/index.md) is where multi-loop serving meets them in production shape.
