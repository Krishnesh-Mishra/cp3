---
title: "Worker messages, lifecycle, and retention"
---
The previous page built workers. This page runs them: how messages flow, how workers end, why handles are the hard part, and the supervisor pattern that turns individual workers into a cluster you control. It ends with a handoff — because the most common worker mistake is using workers for a job that belongs to the `parallel` pool.

## Finish a protocol request once

In a [`Thread<Protocol>` worker](./02-workers.md), `request.data` is the payload.
Call `request.return(value)` or `request.reject(error)` once. You can retain the
handle for later. A request kept in a queue stays pending. When a reply may already
have been sent through another reference, check `if (!request.settled)` immediately
before responding. Repeat the check after suspension. A second answer is an error.

Dropping the last handle without replying resolves an optional response to
`undefined`. A required response rejects instead. Await each request before
shutdown, individually or together with `await Promise.allSettled([first, second])`.

## Queue a request for later

Import `WorkerRequest` from `std/concurrency` and supply the same protocol as
`Thread`. Each entry in a `WorkerRequest<Batch>[]` array is a handle to one
pending or answered request. Copying the handle into another queue does not
create a second reply slot.

```ts
import console from "std/console";
import { Worker, Thread, WorkerRequest } from "std/concurrency";

interface Batch {
    request: f64;
    response: { doubled: f64 };
}

const batch = new Worker((thread: Thread<Batch>) => {
    const queue: WorkerRequest<Batch>[] = [];
    thread.onRequest((request) => {
        queue.push(request);
        queue.push(request);
        setTimeout(() => {
            while (queue.length > 0) {
                const item = queue[0];
                queue.shift();
                if (!item.settled) {
                    item.return({ doubled: item.data * 2 });
                }
            }
        }, 1);
    });
});

const answer = await batch.request(11);
console.log(answer.doubled);
await batch.close();
```

This prints `22` once. The first entry sends the answer. The second entry sees
`item.settled` set to `true` because both entries refer to the same request.
The worker owns the queue and can keep accepting other requests while this
timer is pending.

The compiler accepts a direct response in the handler when it can prove the
request is pending. For a handle taken from a queue or retained in a timer,
check `!item.settled` immediately before `return` or `reject`. If you suspend
between the check and the response, check again. CP3944 identifies the reply
that needs a fresh check. The runtime also rejects duplicate replies.

## Shut down a protocol worker

`await worker.close()` stops accepting work, invokes the single `thread.onClose`
handler and waits for its result. Without a handler the result is `undefined`.
`terminate()` skips that handler. Queued one-way messages can be discarded on
shutdown. Use a request when the creator needs proof of completion.

## Two-type channel lifecycle

The remaining examples use `Thread<In, Out>`. Its channel-based round trip
differs from the explicit request handler in a protocol worker.

## Definitions

1. **The handle surface** (creator side): `postMessage(v)` (fire-and-forget send), `on("message", listener)` (receive stream), `on("error", listener)` (failure events), `await request(v)` (round trip), `terminate()` (stop). Worker side mirrors with `thread.on("message", listener)` and `thread.postMessage(v)`.
2. **Streaming vs round trip.** Streaming (`postMessage` + `on`) sends values without awaiting a reply; each side processes them in its own time. A round trip (`await w.request(v)`) sends one value and awaits the worker's reply — the natural shape for "compute this, hand me the answer".
3. **`terminate()`** ends the worker. It is idempotent: calling it twice is safe.
4. **Retention** is keeping a handle alive for as long as its worker should live. Because handles are owning and move-only, retention — not spawning — is the real design problem of worker programs.

## Talking: streaming and round trips

```ts
// Streaming: three sends, replies arrive in order on the listener.
const w = new Worker("./impl.cp3"); // impl doubles each value (previous page)
w.postMessage(1);
w.postMessage(2);
w.postMessage(3);
w.on("message", (msg) => {
  console.log(`${msg}`); // 2, then 4, then 6
});
```

```ts
// Round trip: send one value, await one reply.
console.log(`${await w.request(14)}`); // 28
w.terminate();
```

Three properties deserve emphasis because designs silently depend on them:

1. **FIFO, both directions.** Messages arrive in send order, and replies to streamed sends arrive in send order. There is no reordering to design around — and no parallelism hiding inside one channel: one channel processes one message at a time on the receiving loop, in order. (The suite's FIFO case pins streamed order end-to-end.) If you need concurrent processing, workers plural — one channel per worker, scaling by count.
2. **Queued until heard.** Messages sent before a listener exists wait in the channel queue rather than being lost. Spawning order (send-then-subscribe vs subscribe-then-send) is therefore not a correctness cliff, though subscribing first remains good hygiene.
3. **Copies, always** (previous page). Streaming one huge record per message moves bytes per message; the channel is for coordination and values, not a bulk pipe. Keep payloads small and shaped.

Multiple listeners may subscribe to `"message"` on one handle; each receives every value. Use that deliberately (one listener for metrics, one for routing) or not at all — listener fan-out is also an easy place to double-process.

## Errors are events, not crashes

A throw inside the worker surfaces on the creator side as an `"error"` event carrying the failure text, rather than crashing the creator. A `request` in flight when the worker throws **rejects** instead of hanging. This split is the supervisor's whole job: the creator decides policy — terminate the failed worker, restart it, or carry on degraded — in its `"error"` listener. A supervisor with no `"error"` listener has no policy; a failed worker then sits as a zombie handle that *implies* a live worker to every later `request`, which is how clusters develop mysterious permanent timeouts. Log the error, terminate (or restart) in the listener, and keep exactly one spawn site so the policy lives in exactly one place.

## Lifecycle: start, run, drain, terminate

- **Start** is immediate: `new Worker(...)` starts the worker; there is no `.start()`. Startup is observable if you design for it — the supervisor example has each worker send a one-value startup ping, and the supervisor logs "worker N started" per ping. "Which workers are alive" should be answerable from logs at any moment.
- **Run** is the steady state: messages flow, the worker's own loop serves its own work (its HTTP server, its handlers), and the channel — in a well-shaped cluster — carries coordination, not request traffic. The example's channel carries exactly one ping; your cluster's channel should carry coordination (ready, draining, draining-done), while the port distributes traffic directly among the workers' own servers.
- **Drain** is graceful shutdown, and it is *your* protocol over the channel, not a built-in drain verb: on shutdown, the supervisor posts a drain message; the worker stops accepting new work, finishes in-flight work, replies "ready to stop"; only then does the supervisor `terminate()`. The example documents this seam explicitly — its demo workers need no drain (a counter demo has no in-flight state to lose when the process ends), and graceful per-worker drain belongs in the app file behind a channel message. Sketch of the shape, over a string channel:

```ts
// Worker side (app entry): stop accepting, finish, say so.
thread.on("message", (msg) => {
  if (msg === "drain") {
    // Close the listener, finish in-flight handlers, then:
    thread.postMessage("ready");
  }
});
```

```ts
// Supervisor side: ask, wait for the acknowledgement, then terminate.
worker.on("message", (msg) => {
  if (msg === "ready") {
    worker.terminate();
  }
});
worker.postMessage("drain");
```

- **Terminate** is hard stop: `terminate()` ends the worker now, idempotently. Use it for failed workers (error policy), drained workers (after the ready reply), and process teardown. Note the asymmetry: `terminate()` after a successful drain loses nothing; `terminate()` *instead of* draining loses every in-flight request on that worker — its pinned connections die with it.
- **Exit by handle destruction** is the trapdoor under everything: destroying the handle terminates the worker. That is exactly why retention (next section) matters — a handle that dies early takes its worker with it, silently.

## Retention: the pitfall that eats clusters

A worker handle is owning and move-only. Destroying it terminates its worker. Two consequences follow, both enforced by the checker and verified against runtime behaviour:

- **Handles cannot be stored in containers.** An annotated array of workers (`Worker[]`) or a class field of handle type is a compile error (`CP3401`: an array cannot hold elements of that type; a field has no representation). There is no "just push it into a list" spelling, and no workaround spelling either — this is a representation limit, documented as such in the example: "When/if the language permits container-stored handles, this file is the one place that simplifies — a deliberate seam."
- **Closure- and loop-local capture does not retain.** A handle captured only by a closure, or held only in a loop iteration's local, dies when that scope ends — silently taking its worker with it. The failure symptom is distinctive and nasty: workers spawn and ping at startup, then go quiet one scope-exit later; the cluster looks alive from the supervisor's logs until the moment it isn't, and every later request to a silently-dead worker stalls or fails far from the cause. A cluster written as "spawn in a loop, keep handles in closures" spawns workers that die at iteration end.

### The sanctioned pattern: suspended frames (`spawnAndHold`)

The retention mechanism the language *does* provide is the **suspended async frame**: hold each handle inside an `async` function that awaits its own continuation, so the handle lives exactly as long as the frame is suspended — for a supervisor, the process lifetime. `examples/server-multithreaded/src/cluster.cp3` is the reference implementation; copy its shape rather than reinventing retention:

```ts
// The shape of the retention pattern (from examples/server-multithreaded).
async function spawnAndHold(remaining: usize, index: usize): Promise<undefined> {
  if (remaining > 0) {
    const workerIndex: usize = index;
    const worker = new Worker("../app.cp3");
    worker.on("message", (msg) => {
      console.log(`worker ${workerIndex} started (ping ${msg})`);
    });
    worker.on("error", (err) => {
      console.error(`worker ${workerIndex} error: ${err}`);
      worker.terminate();
    });
    await spawnAndHold(remaining - 1, index + 1); // suspend: this frame (and handle) lives on
  } else {
    const never: Promise<undefined> = new Promise<undefined>(() => {});
    await never; // leaf frame: suspend forever
  }
  return undefined;
}
```

Each level of recursion suspends holding one handle; the leaf suspends forever. The supervisor process ends by signal (the example registers one `SIGINT`/`SIGTERM` handler), not by this promise resolving. Practical corollaries: keep exactly one spawn site per cluster; log the startup ping per worker; terminate a failed worker in its `"error"` listener (or restart it there, if your policy says so) rather than letting a zombie handle imply a live worker.

For a *fixed, small* number of workers, the same principle without recursion: hold each handle in a top-level `await`-suspended frame (or a module-level async main that never returns) for the lifetime you need. The rule is not "use recursion"; the rule is "the handle's frame must outlive the worker's welcome".

## The supervisor/cluster pattern

`examples/server-multithreaded` is the worked example this chapter points at for every cluster question — run it, copy it (`cp3c create server-multithreaded myapp`), and read its README for operations; this page settles the architecture, not the manual. Its shape generalises:

```text
src/index.cp3                 supervisor (runs once)
  |  decides the worker count (argv, else os.cpus())
  v
src/cluster.cp3         editable cluster wrapper
  |  spawns N workers, retains handles (spawnAndHold),
  |  one shutdown handler, startup/error logging
  v
  +-- Worker 0: src/app.cp3   own thread, loop, module state,
  |                           HTTP server, per-worker clients
  +-- Worker 1: src/app.cp3   (identical, independent)
  +-- ...
```

Three files, three responsibilities: the supervisor decides *how many* (one numeric argv value, else `os.cpus()`, minimum 1); the wrapper owns *orchestration* (spawn, retain, shut down — one signal handler registered exactly once); the app file is the program developers actually write, running once per worker, with its channel carrying a startup ping and, in a draining design, drain coordination. HTTP traffic never crosses the worker channel in the example — each worker's own `createServer()` listens on the common port, and the port distributes connections among them. Copy that shape: your cluster's channel carries coordination, not request traffic.

Each worker builds a single-loop `createServer()`. The supervisor owns the count, readiness handling, restart policy, and draining. See [HTTP Worker clusters](./06-http-worker-clusters.md) for the port, state, and migration details.

## Isolation, verified

Two workers started from the same entry file do not share module state — chapter 1 demonstrates it with independent counters, and the suite pins the pattern (`worker_all_all`: sequential requests to one worker count `1, 2` on its own island). The operational consequence for clusters: everything per-worker in the app file — caches, counters, clients — is *per worker*, multiplied by the worker count. That is the design working as intended (isolation, failure containment), and its costs are the decision guide's arithmetic: memory, startup replay, and connection fan-out all scale with the count.

## Common pitfalls

1. **Storing handles in arrays/fields, or trusting loop-local capture to retain them.** The first fails loudly (`CP3401`); the second fails silently at scope end — workers ping at startup, then vanish. Retain in suspended frames (`spawnAndHold`), at one spawn site.
2. **No `"error"` listener (no failure policy).** A throwing worker then lingers as a zombie handle; later `request`s stall far from the cause. Log, terminate-or-restart in the listener.
3. **`terminate()` as the shutdown plan.** Hard stop loses in-flight work and pinned connections. Drain over the channel first (stop accepting → finish → ready → terminate); terminate immediately only for failed workers.
4. **Sending request traffic over the channel.** Channels carry coordination and values; HTTP traffic belongs on the port, distributed among workers' own servers. A channel in the data path serialises your cluster through one loop.
5. **Assuming one channel parallelises.** FIFO, one message at a time per channel. Parallelism-by-worker means N workers with N channels.
6. **Aliasing the import / capturing enclosing state / sending live objects.** Entry-side pitfalls from the previous page apply unchanged at every spawn site in the cluster.

## Recap

1. Streaming (`postMessage`/`on`) for flows, `await request` for round trips; FIFO both ways; pre-listener messages queue, never drop.
2. Worker throws surface as `"error"` events and reject in-flight `request`s — the creator's listener is the failure policy; install one.
3. Lifecycle: spawn starts immediately → run (channel = coordination) → drain over the channel → `terminate()` (idempotent) ends it; destroying the handle ends it too.
4. Handles are owning/move-only and container-unstorable (`CP3401`); loop-local/closure capture dies at scope end. Retain in suspended frames — the `spawnAndHold` recursion from `examples/server-multithreaded` is the reference pattern.
5. Supervisor → cluster wrapper → app is the reference cluster shape; `cp3c create server-multithreaded myapp` copies it, and its README is the operations manual.
6. Isolation is the design: per-worker state, multiplied costs, contained failures.

## A handoff: CPU-bound bursts are not Workers

Everything above is about *whole programs* with lifecycles — state, clients, servers, coordination over time. There is a second threading job that looks similar from a distance and is entirely different up close: **a synchronous burst of arithmetic** — "sum these squares", "score these ten thousand rows", "run these eight independent computations and give me the results" — with no program, no state, and no lifecycle of its own. Workers are the wrong tool for that job: spawning a managed program to do arithmetic you'll finish in milliseconds is ceremony without benefit, and a worker channel moves copies through a queue where a direct return value would do.

That job belongs to **`parallel.*`** — the bounded native pool documented in this chapter's [`parallel` subchapter](./parallel/index.md). Reach for workers when work needs a *life elsewhere*; reach for `parallel` when work needs *arithmetic done elsewhere, briefly, and handed back*. The decision guide ([Choosing the right tool](./05-choosing-a-tool.md)) draws the full boundary; the `parallel` subchapter teaches the pool itself.

## Next step

The [`parallel` subchapter](./parallel/index.md) teaches the pool for CPU-bound bursts. After it, [SharedResource basics](./04-shared-resource.md) — the one mechanism that shares a *live object* across loops: identity, keys, lifecycle, and why the fan-out math in the decision guide changes when twenty workers hold one pool instead of twenty.
