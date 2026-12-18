---
title: "The concurrency mental model"
---
This chapter states the single model every CP3 concurrency mechanism obeys. Mechanisms differ — workers, loops, pools, shared handles — but the geography underneath them never changes: **each piece of your program runs on exactly one event loop, each loop owns its module state outright, and nothing crosses between loops except through an explicit mechanism.** Learn the geography once and the individual tools become easy to place. This page goes slowly because every later misunderstanding in this chapter's territory is, at root, a misunderstanding of this page.

## Definitions

1. **One loop, one thread of your code.** A CP3 program runs on an event loop. While a handler runs, no other handler on the same loop runs — execution is sequential within the loop, interleaved only at `await` points. A handler that stops at an `await` yields the loop; the loop runs other ready work (another request's handler, a timer, a microtask) and resumes the paused handler when its awaited result arrives. This is why shared counters in single-loop server examples need no locks: there is nobody to race with, and it works because the loop is one thread.
2. **`await` interleaves; it never parallelises.** Two async tasks on one loop overlap their *waiting*, not their *computing*. If both handlers are burning CPU in synchronous code, they still run one after the other on that loop — there is exactly one thread. This is the boundary the [Asynchronous programming chapter](/language/13-async-programming/index) draws: async is pausable waiting on one loop; real parallelism needs another thread, which is what the rest of this chapter is about.
3. **Module state (per-loop islands).** Everything declared at module top level — `let counter = 0`, a cache `Map`, an array filled at startup, a route table, middleware state, a client created at startup — is initialised by running your module once per loop. Two loops therefore hold two counters, two caches, two arrays, two clients. They are islands: same shape, separate land. Nothing about the *shape* repeats is a bug; it is the definition of starting another loop.
4. **Replay.** Starting an additional loop re-runs your module-scope initialisers on that loop's thread. Registration code at top level (routes, listeners) is replayed the same way, which is why ordinary top-level code "just works" per loop — and why its cost is paid per loop: N loops pay N startup replays, N cache warm-ups, N sets of startup connections.
5. **A pinned connection.** A socket, once accepted or opened, belongs to the loop that owns it and never migrates. Every request on that connection is served by that loop for the connection's whole life — including a long-lived connection such as a WebSocket, whose every message is handled by the loop that accepted it, however busy that loop becomes. There is no work-stealing between loops and no rebalancing of established connections.
6. **A loop's module state is not merely "a copy" — it is independently live.** Two loops' caches fill independently, invalidate independently, and (if you built them from time- or load-dependent data) diverge immediately. Two loops' counters increment independently. If your mental picture is "mostly shared, occasionally stale", replace it now: the correct picture is "never shared, never stale, because never the same object".

## One HTTP server per worker

For a multi-core HTTP service, the supervisor starts workers explicitly. Each worker runs its own entry module and calls `createServer()` to build one HTTP server on its event loop. A cluster coordinates the listener so these servers can serve the same port. The application controls worker count, startup, and shutdown. See [HTTP Worker clusters](./06-http-worker-clusters.md) for the project layout.

Each worker initializes its own module variables. If 20 workers each declare a counter or a cache, the result is 20 counters and 20 caches. The shared listener distributes incoming connections, and each accepted socket remains with its worker. Use an external store for state every worker must observe, or a [shared resource handle](./04-shared-resource.md) for a live object that needs one owner.

Three consequences follow immediately, and each has a recognisable symptom when forgotten:

- **Distribution is by connection, not by request.** The OS/runtime hands each *new connection* to a loop; that loop then serves the whole connection. A client that opens one keep-alive connection and sends every request down it will be served by exactly one loop, however many loops exist. Load spread therefore depends on client connection behaviour (connection pooling, HTTP/1.1 keep-alive counts, HTTP/2 streams on one connection) — not on request count.
- **Warm-up repeats.** TLS session state, JIT-warmed paths (in native terms: warmed caches, lazy connections, filled indexes) exist per loop. The first requests after a deploy pay cold prices N times over, once per loop, on whichever loop the OS picks for each connection.
- **Failure isolation is per loop.** A loop wedged by a synchronous infinite loop or a blocking call stalls only its own pinned connections; other loops keep serving. This is a genuine benefit of the model — and the flip side of it: a bug that corrupts in-memory state corrupts one island at a time, which can make failures look intermittent ("works on retries") because retries land on different loops.

## The analogy that prevents the expensive mistake

Two famous models dominate concurrency advice, and CP3 implements exactly one of them:

- **Node's cluster mode:** one program, N processes, each with its own memory. They share a port and nothing else; to share data they talk through messages or through an external service (a database, Redis). A global counter in each process counts separately, and that is expected behaviour, not a bug. Operations advice for cluster mode — "sticky sessions or external session store", "expect per-process caches to diverge", "size connections per process" — all of it transfers to CP3 loops unchanged.
- **Go's goroutines:** many lightweight threads inside one process, all sharing one heap. A global counter is one counter; protection comes from locks, channels, and discipline, not from isolation. Advice written for goroutines ("guard the map with a mutex", "the global is shared, just synchronise it") does not transfer: in CP3 there is no shared heap for the mutex to guard.

**CP3 workers follow the isolation model of Node cluster.** Twenty CP3 workers run on threads inside one process. Each worker has its own globals and can exchange typed messages with the supervisor. The process boundary still matters for failures that bring down the native process.

The inverse error is equally expensive: assuming goroutine-style sharing and writing

```ts
let hits: f64 = 0;

app.get("/counter", (req, res) => {
  hits = hits + 1;
  res.json({ counter: hits });
});
```

then serving with four workers and wondering why sequential responses are `1, 1, 2, 1, 3, ...` instead of `1, 2, 3, 4, ...`. Nothing is broken and nothing raced. Each loop incremented its own `hits`, and the OS handed each new connection to whichever loop owned it. The signature of this misunderstanding is *small repeated numbers* — values that look like restarts, not corruption. The worked example program `examples/server-multithreaded` builds its whole demonstration on this observation: its `/counter` route exists to make per-worker islands visible under a supervisor-spawned cluster (the explicit-workers spelling of the same geography).

The array version of the same trap is quieter and worth naming, because arrays *feel* like they should be the shared structure: a module-level `let index: Item[] = []` filled once at startup exists once per loop — fine if each loop can build its own; a module-level array used as a *log* or *registry* ("every request appends, an admin route reads it back") silently becomes N partial logs, and the admin route reads whichever island its loop happens to hold. Past the first confusing incident, the fix is always the same diagnosis: the array is per-loop, so the shared thing must live in a sanctioned crossing (table below) or an external store.

## What "per loop" covers — and the sanctioned exceptions

Per-loop islands include, without exception: module-level variables of every type (numbers, strings, arrays, records, maps, sets), caches and indexes built at startup, route tables and middleware state, listener registrations, per-request scratch state that outlives a handler at module scope, and every client or socket created by module code. If two loops need the same *value*, each loop must obtain its own copy (recompute it, re-read it, re-connect) — or use one of the narrow sanctioned crossings:

| Crossing | What actually crosses | Taught in |
| --- | --- | --- |
| Worker messages | Deep-copied values, FIFO | [Workers: file and inline entries](./02-workers.md) |
| `parallel.*` results | Return values from pool closures, on the calling thread | The `parallel` subchapter of this chapter |
| `ConcurrentMap` operations | Single atomic operations on one guarded map | [BitSet and ConcurrentMap](../12-collections/05-bitset-and-concurrent-map.md) |
| `SharedResource` handles | Calls forwarded to one owner-thread object; results return per caller | [SharedResource basics](./04-shared-resource.md) |
| Message ports | Transferred typed endpoints or copied broadcasts | [Message ports and broadcast channels](./08-message-ports.md) |
| Atomic shared arrays | Deliberately shared backing for integer atomic operations | [Shared arrays and atomic operations](./07-atomics.md) |
| External services | Redis/PostgreSQL state, reached through per-loop connections | [Choosing the right tool](./05-choosing-a-tool.md) |

Notice what is absent from the table: "the global variable, somehow", "the array everyone appends to", "the client we created once at startup and pass around". There is no spelling that makes a plain CP3 variable shared across loops, and no idiom — globals, closures over module state, captured clients — that changes this: a closure captured on loop A is loop A's closure, forever. If your design needs one shared counter, one shared pool, or one shared cache, the answer is never a synchronised global; it is one of the rows above, chosen honestly ([Choosing the right tool](./05-choosing-a-tool.md) helps choose).

## Native handles are not program variables

One subtlety deserves its own paragraph, because it confuses the model in the opposite direction. Some objects are *process-global by design*: a native connection pool behind a handle, the listener sockets of a multi-loop server, the registry behind `SharedResource`. These are runtime machinery, created once per process, and they stay shared no matter how many loops replay your module code. Your *variables* are not shared; the runtime's *pools* may be.

The distinction matters most when you size things. A pool created inside module code is created once per loop (paying the pool's cost N times, in connections and memory), even if the underlying native pool implementation could have been shared. A pool reached through a sharing mechanism — a package's `shared: true` option over `SharedResource` — is created once, period. Chapter 4 of this chapter (SharedResource basics) is entirely about making that second sentence true deliberately, and the decision guide does the arithmetic: total connections are **workers × per-worker pool size** unless a sharing mechanism collapses the multiplier.

A related trap: **do not carry a live client across loops by hand.** Taking a connected socket or pool object created on loop A and using it from loop B (through a global, a captured closure, or a message) puts a single-threaded protocol object under concurrent, unsynchronised access from several loops. The historical failure shapes are wedged event loops (a loop blocked waiting on a reply that another loop's use has interleaved), interleaved/corrupt protocol bytes, and outright crashes. There is no safe spelling of hand-sharing; the fixes are per-loop clients (each loop creates its own) or a package that offers genuine sharing through `SharedResource`. The SharedResource basics page opens with this pitfall in full.

## When to add workers

Start at one loop. The reasoning is not conservatism for its own sake:

1. **One loop is already concurrent for I/O.** While one request awaits its body or its database reply, the loop serves others. Most servers are I/O-bound, and for I/O-bound work a second loop adds islands without adding throughput — the waiting was never the loop's fault.
2. **Islands have real costs.** Per-loop caches repeat work and memory; per-loop clients multiply connection counts (the decision guide's arithmetic); startup replays your initialisers N times; debugging a bug that appears on one loop in four is a different sport, because reproducing it means reproducing the loop assignment, which the OS controls.
3. **Scale-out is a measurement, not a hope.** Go multi-loop only with a measured CPU-bound handler profile — handlers whose synchronous computation, not waiting, is the bottleneck. If your handlers mostly await, fix the await (parallel queries, a missing index, a chatty protocol, a synchronous block hiding in a handler) before multiplying loops. A synchronous CPU block inside a handler is also worth naming here: it stalls its loop for *all* of that loop's pinned connections, await or no await — that is a `parallel`/worker-shaped problem (offload the computation), not a loop-count problem.

When the measurement does justify scaling, prefer the mechanism that matches the shape of the work: an explicit Worker cluster for multiple HTTP loops with supervised startup; `parallel` when only the arithmetic is heavy and everything else is I/O; `SharedResource` when the multiplication itself (connections, pools) is the problem. [Choosing the right tool](./05-choosing-a-tool.md) works through each of these with use-when/avoid-when rows.

## A worked isolation check you can run

The model is testable in thirty seconds, and testing it beats believing it. Two workers started from the same entry file each own their module state — the suite's worker tests pin this with per-worker counters, and the pattern generalises to any module-level state:

```ts
// Each inline worker declares `seen` inside its own entry execution.
// Two workers, same arrow shape, independent counters:
const a = new Worker((thread: Thread<f64, f64>) => {
  let seen: f64 = 0;
  thread.on("message", (data) => {
    seen = seen + 1;
    thread.postMessage(seen);
  });
});
const b = new Worker((thread: Thread<f64, f64>) => {
  let seen: f64 = 0;
  thread.on("message", (data) => {
    seen = seen + 1;
    thread.postMessage(seen);
  });
});

console.log(`${await a.request(0)}`); // 1 — a's counter
console.log(`${await a.request(0)}`); // 2 — a again
console.log(`${await b.request(0)}`); // 1 — b's own counter, not 3
a.terminate();
b.terminate();
```

If the third line printed `3`, the workers would be sharing state. It prints `1`, because `seen` in worker B's entry is a different variable that happens to share a name and a birthplace. (The suite's `worker_all_all` case pins exactly this shape, including sequential requests to one worker counting `1, 2` on its own island.) Whenever a design assumption about sharing feels uncertain, this is the experiment to run before building on it.

## Common pitfalls

1. **Expecting one global counter across loops.** It is N counters. Repeated small numbers in responses are the signature of this misunderstanding, not a race — and not a bug to file.
2. **Caching in a global and expecting other loops to hit it.** Each loop fills its own cache; a cold loop pays full price and a warm loop's entries are invisible elsewhere. Cache hit-rate metrics computed per loop will disagree by design.
3. **Using a module-level array/map as a shared registry or log.** N partial registries, N partial logs; the read-back route shows whichever island its loop holds. Shared mutable application state belongs in an external store (decision guide), not in a variable.
4. **Creating a client in one loop's code path and using it from another.** The client belongs to its creating loop; other loops create their own (per-loop clients), or share through `SharedResource` (basics page). Hand-sharing is the wedge/crash pitfall above.
5. **Assuming connections migrate to a less-loaded loop.** They are pinned for life. One chatty keep-alive client can load one loop while others idle — that is connection distribution, not a balancer bug.
6. **Assuming `await` parallelism is CPU parallelism.** Awaiting overlaps waits on one thread. CPU-saturated handlers need a thread mechanism (workers, `parallel`, or more loops), chosen by shape — next pages.
7. **Reaching for `threads` before measuring.** The islands surprise is the tuition fee everyone pays once; this chapter exists so you pay it here instead, in miniature, before it is paid in production.

## Recap

1. One loop runs your code sequentially; `await` interleaves waiting, never parallelises computing, within a loop.
2. N HTTP workers run N loops and N server instances, with independent module state and connections pinned to the accepting loop.
3. CP3 follows the Node-cluster model, not the Go-goroutine model: isolation by default, sharing only through explicit mechanisms.
4. Runtime pools/handles may be process-global by design; your variables never are — and live clients must never be hand-carried across loops.
5. Default to one event loop; scale out against a measured CPU-bound profile, with the checklist in the decision guide.

## Next step

[Workers: file and inline entries](./02-workers.md) — turning this geography into a tool you control: spawning whole programs on other threads, with typed channels, and keeping their handles alive.
