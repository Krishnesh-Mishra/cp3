---
title: "SharedResource practice"
---
## What this sub-chapter is

The [SharedResource basics](../04-shared-resource.md) page teaches the mechanism: one underlying object `T` on a dedicated owner thread, many worker-local handles, identity as a `(package, type, key)` triple, reference-counted lifetime, and methods adapters such as `close` and `quit`. The [concurrency reference page](../../../api-reference/standard-library/concurrency.md) is the lookup contract for the same surface.

This sub-chapter is the practice companion. It assumes the basics and answers the builder's questions that follow them: *how do I write the protocol inside the shared object?*, *how do I share one expensive child process without writing a package at all?*, and *how do I offer `shared: true` in a package of my own without building a subtly wrong sharer?*

Read in order:

| Page | Question it answers |
| --- | --- |
| [A custom TCP protocol client](./custom-tcp.md) | How do you build a length-prefixed request/response protocol from raw sockets, split it into a pool head and per-connection state, and drive it correctly from twenty loops at once? |
| [One child process, many workers](./child-process-coordinator.md) | How do you give every worker exactly one shared external process — a CLI tool, a model process, a legacy broker — with a queue you design yourself? |
| [Offering `shared: true` in your package](./package-authoring.md) | What must be true of your native resource before sharing is safe, how do you build the canonical key and the factory, and what is your testing checklist before you ship it? |
| [Release and owner cleanup](./finalizing.md) | How do you shut down a protocol resource exactly once, after its last handle and pending operation? |

## The core idea, in one screen

Restate chapter 3 from the builder's seat:

- **One underlying resource.** `SharedResource.getOrCreate(key, factory, methods?, cleanup?)` creates the underlying object `T` **exactly once** per `(package, type, key)`, on a dedicated runtime **owner thread**. Concurrent first callers wait; their factories never run. A factory that throws (or whose promise rejects) fails every waiter and is **evicted** — the next call retries from scratch.
- **Many worker-local handles.** Every caller receives its own independent handle, local to its loop or worker. Releasing one handle never disturbs another. The reference count (plus pins for operations already in flight) keeps `T` alive; the **last** release destroys `T` exactly once, on its owner thread.
- **The runtime owns single-init, refcount, and completion routing.** A forwarded method call runs on the owner thread and its completion is delivered to **its own caller's** loop — never a neighbour's. `await handle.method(...)` resumes where the caller already runs.
- **The package owns the protocol.** Framing, request scheduling, response matching, write serialisation, error and timeout policy, and the contents of the key string are the package author's job. If two callers' bytes interleave on the wire, that is a protocol bug in the package, not a sharing bug in the runtime.

That split is the whole design. Everything in this sub-chapter is the right-hand column, applied three times.

```ts
import { SharedResource } from "std/concurrency";

class Service {
  async ping(): Promise<string> { return "PONG"; }
  async stop(): Promise<undefined> { return undefined; } // protocol shutdown, on the owner thread
}

const service = await SharedResource.create(() => new Service(), {
  close: (resource) => resource.release(),   // "I am done with my handle"
  quit: (resource) => resource.stop(),        // package-defined, forwarded to T
});

await service.ping();   // forwarded to Service.ping on the owner thread
await service.quit();   // worker-local adapter -> forwarded Service.stop()
service.close();        // worker-local adapter -> release() this handle
service.release();      // second release: idempotent, a safe no-op
```

Four details in that snippet carry the rest of the sub-chapter:

- `T` (`Service`) is **inferred from the factory**. There is no explicit type argument; writing one is rejected. A synchronous factory contributes its return type; an `async` factory contributes the type its promise resolves to.
- The factory takes **no parameters** and runs on the **owner thread**. It may capture plain configuration (URLs, numbers, strings) from the first caller — but anything it builds must be built there, where it runs. Captured live state from the first caller's loop is read on the wrong thread and then frozen in for everyone.
- **Adapters** (`methods`) are worker-local methods on the handle. Each receives the handle itself as first argument; parameters after the first must be annotated. An adapter wins over every other member of the same name, including `release`. A handle carrying adapters has a distinct type — let inference carry it; do not annotate it as a bare `SharedResource<T>`.
- `close` releases *this* handle only. `quit` performs the protocol's goodbye on `T` and leaves lifetime to the reference count. They are different verbs and must never be conflated.

## The two hazards this sub-chapter exists to prevent

### Hazard 1: touching a protocol object from a foreign loop

A socket, a connection pool, or a child-process pipe is a **single-threaded protocol object**: it is born on one loop, its callbacks are posted to that loop, and its writes must be issued from that loop's thread. Handing the raw object to another loop — through a global, a captured closure, a worker message (which cannot carry it anyway), or a "careful" shared variable — puts unsynchronised concurrent access on top of it. The historical symptoms are wedged loops, interleaved writes, and outright crashes: the best-known lesson is the foreign-loop write crash, where issuing a socket write (`uv_write` underneath) from a thread other than the socket's own loop wedged a client that had worked perfectly from one loop. The custom TCP page takes that lesson as its cautionary core, because it is the reason the owner thread exists.

`SharedResource` is the fix, not a workaround: the object is born on the owner thread inside the factory, every forwarded call executes there, and completions are routed home by the runtime. The builder's counterpart obligation is to write the protocol so that **no `await` separates a scheduling decision from the write that acts on it** — the owner loop can only serialise what you keep synchronous.

### Hazard 2: the factory capturing the first caller's world

The factory runs once, on the owner thread, for all callers. If it closes over the first caller's cache, counter, client, or callback, that state does not become shared — it becomes **wrong**: read from the wrong thread, mutated by nobody, and served to everyone. Package factories capture only primitives (host, port, credentials, sizes) and build every live object inside the factory body. The child-process page shows the same rule applied to a spawned process: the spawn happens inside the coordinator, on the owner thread, because that is the loop its output events will be posted to.

## When to reach for SharedResource — and when not to

| Your situation | Reach for | Why |
| --- | --- | --- |
| Many loops/workers must converge on **one live pool or client** (one Redis pool behind 20 loops), and a package author controls the protocol | **`SharedResource`** via the package's `shared: true`, or `getOrCreate` in your own code | One owner-thread object, per-caller handles, reference-counted lifetime — the multiplier problem disappears |
| You are **building** that protocol (custom TCP, a device, a broker client) and need it safe from many loops | **`SharedResource`**, with the pool head as `T` and your framing/scheduling inside it | The runtime gives single-init and completion routing; you write framing, FIFO matching, and write serialisation once, on one thread |
| Exactly **one expensive external process** must serve all workers, and there is no package | **`SharedResource.create`** around a coordinator class that owns the child (next-but-one page) | The child handle and its queue live on the owner thread; workers submit jobs through handles |
| Each loop's work is self-contained and connections are cheap, or per-loop isolation is a feature | **A plain per-loop client** (no sharing) | Twenty pools of size 1 may be exactly right; sharing buys nothing when the resource is not scarce |
| The thing being shared is **mutable application state** (counters, sessions, leader state) that every loop must observe as one | **An external store** (Redis/PostgreSQL) reached through clients | `SharedResource` shares a protocol object, not program state; data that must be globally one belongs outside the process semantics |
| The work is pure arithmetic to be combined by returning values | **`parallel.*`** | Bounded synchronous pool; no live objects involved |
| A computation needs its own lifecycle and talks by messages | **A worker** (`new Worker(...)`) | Whole-program isolation; typed FIFO channel; its own clients and state |

The arithmetic that usually forces the decision is connection counting. Unshared, totals are **workers × per-worker pool size**: 20 workers × a PostgreSQL pool max of 16 is up to **320** potential connections, most idle. Redis at `concurrency: 1` per worker is 20 — gentler, same shape. A shared pool collapses the multiplier to one pool. Run that arithmetic before scaling loops, and verify it afterwards against the server (`CLIENT LIST` / `INFO clients`; `pg_stat_activity`).

Three questions, in order, decide most cases:

1. **Is the shared thing a live protocol object, or application data?** Live object → `SharedResource` is the only door. Application data → external store.
2. **Is the resource scarce or multiplication-priced?** A server-side connection cap, one model process in memory, one licensed broker seat → share it. A cheap local socket per loop → plain clients are simpler.
3. **Can the protocol be made safe on one thread?** `SharedResource` serialises calls onto the owner thread, but *your* scheduling invariants (FIFO matching, atomic write+enqueue) must hold within single synchronous stretches of owner-thread code. If your protocol fundamentally needs concurrent unserialised access to one connection's internals, give it more connections (a pool) rather than more bravery.

## The map in full: who owns what

| Concern | Runtime (`SharedResource` core) | You (package author / coordinator author) |
| --- | --- | --- |
| Creating `T` once per `(package, type, key)` under concurrent first calls | ✅ | — |
| Factory failure: reject all waiters, evict, retry next time | ✅ | Choose sync vs async factory honestly (see below) |
| Reference count; last release destroys `T` once, on the owner | ✅ | Call `release()` (or a `close` adapter) on every handle path, before a holding thread exits |
| Completion of a forwarded call returns to its own caller's loop | ✅ | — |
| Key contents: address/auth/database in; concurrency/timeouts out; equivalent spellings canonicalised | — | ✅ |
| Framing, scheduling, response matching, write serialisation | — | ✅ |
| Error/timeout/desync policy for the protocol inside `T` | — | ✅ (the runtime only routes the rejection home) |
| Events: worker-local adapter state, per-handle subscriptions | — (adapters run on the caller's side) | ✅ |

One row deserves emphasis because it is the most common builder mistake: **the runtime routes completions, but it does not match responses to requests.** A forwarded async method that writes bytes and awaits a reply is still your code awaiting your reply — the runtime guarantees that *your method's* promise settles on your loop, not that the bytes you read off the socket belong to the request you wrote. Matching is the protocol's job, and on a shared connection it is the whole job.

## Factory shape: the decision every page here repeats

| Factory | When it is honest | What failure looks like |
| --- | --- | --- |
| **Synchronous** `() => T` | Construction cannot fail asynchronously: the object is a pool head, a queue, a coordinator shell. (For `connectTcp`, the socket returns immediately and outcomes arrive as events — a sync factory is honest only if the design also handles a connect that later fails, inside `T`.) | A throw in the factory rejects every waiter; nothing is retained; the next call retries |
| **Async** `async () => T` | Readiness must be proven before handles are handed out: connect handshake completed, child process announced itself ready, login done. The factory's own `await`s run on the owner loop. | A rejection does the same — all waiters reject, entry evicted, retry next time |

Either way: the factory runs **once**, on the owner thread, and the returned promise settles on **each caller's** loop. `create` (independent `T` per call, fresh key per invocation) versus `getOrCreate` (one `T` per identity) is the second fork, decided by whether callers must converge.

## Three worked decisions

**Decision 1 — one Redis pool behind a 20-loop server.** The supervisor starts 20 workers; each worker's loop needs Redis. Unshared arithmetic: 20 loops × `concurrency: 1` = 20 connections (fine), but the moment a handler does parallel commands (`Promise.all`) and someone raises per-loop concurrency to 8, the bill is 160. With the package's `shared: true`: one pool, sized once, every loop's handle onto it, `close()` per loop at shutdown. The application decision is one word (`shared: true`); the package authoring — canonical key, factory, adapters — is [the third practice page](./package-authoring.md).

**Decision 2 — one model process for every worker.** A supervisor spawns 12 workers; each needs inference from a model process that takes 40 seconds and 2 GB to load. Spawn-per-worker: 12 loads, 24 GB, startup roulette — likely impossible. Coordinator (second practice page): one child, one owner-thread queue, `submit(job)` through handles, late replies dropped by token. The decision was forced by scarcity (question 2 above), and the protocol work is a queue you design yourself.

**Decision 3 — cheap per-loop sockets, no sharing.** Twenty loops each talk to a local length-prefixed service where connections cost nothing and per-loop isolation is a security feature. Plain per-loop clients: no shared object, no owner thread, no adapter surface. `SharedResource` would add machinery to protect a resource that needs no protection. This is the correct non-use — the practice pages build shared objects *when the arithmetic or the singleton demands it*, not by default.

## Vocabulary bridge

| Term | Means on these pages |
| --- | --- |
| **Owner thread** | The dedicated runtime thread where `T` lives; the factory runs there, forwarded calls execute there, destruction happens there |
| **Handle** | The per-caller wrapper you hold (`SharedResource<T>`, possibly with adapters); independent per loop/worker even when `T` is shared |
| **Identity** | The `(package, type, key)` triple; only the key string is yours to write |
| **Forwarded call** | `handle.method(...)` where `method` belongs to `T`: runs on the owner thread, completes on your loop |
| **Adapter** | A worker-local method from the `methods` object; receives the handle first; may forward `T` methods and/or call `release()` |
| **Release** | Giving up this handle's claim (`release()`, usually exposed as `close`); idempotent; last release destroys `T` once |
| **First-wins** | For one shared identity, the first successfully created `T` is the shared one; later callers' tuning differences do not fork or reconfigure it |

## Prerequisites and where things live

- **Basics:** [SharedResource in depth](../04-shared-resource.md) — identity, lifecycle, adapters, key design, pitfalls. This sub-chapter assumes it; it does not repeat it.
- **Contract:** [Concurrency reference page](../../../api-reference/standard-library/concurrency.md) — signatures in lookup form for `Worker`/`Thread`, `parallel.*`, and `SharedResource<T>`, including the v1 forwarding boundary (user-class and native-binding methods forward; std nominal methods such as a bare `TcpSocket`'s do not — wrap them in your own class).
- **Choosing mechanisms:** [Choosing the right tool](../05-choosing-a-tool.md) — loops vs workers vs `parallel` vs `SharedResource` vs external store, with the connection arithmetic.
- **Workers in practice:** the `examples/server-multithreaded` shape — a supervisor spawning N file workers, each with its own module state and event loop (`thread.postMessage(1)` startup ping, HTTP traffic never crossing the channel). That example is also the cautionary arithmetic: per-worker clients there are *deliberately* per-worker, and its comments do the `workers × per-worker size` sizing for Redis (`concurrency: 1`) and PostgreSQL (pool max 1) explicitly. `SharedResource` is the deliberate alternative to that default, for packages that offer it.
- **Sockets:** [TCP client](../../13-network/03-transport/01-tcp/01-tcp-client.md) and the [network reference page](../../../api-reference/standard-library/network.md) — `connectTcp` returns the socket immediately (not a promise), outcomes arrive as events, one handler per event, writes before `"connect"` are queued.
- **Child processes:** [Child processes and streams](../../03-process/02-child-processes-and-streams.md) and the [process reference page](../../../api-reference/standard-library/process.md) — `process.spawn(cmd, args[], options?)` returns a live handle at once and throws synchronously on launch failure; `exec` buffers to completion and rejects only on launch failure.

Imports used across this sub-chapter, collected in one place:

```ts
import { SharedResource, Worker, Thread } from "std/concurrency";
import { connectTcp, createTcpServer } from "std/network";
import console from "std/console";
import process from "std/process";
```

`Buffer` needs no import in these programs — it is the ambient byte-buffer constructor (`Buffer.alloc`, `Buffer.from`, `Buffer.concat`, `writeUInt32BE`/`readUInt32BE`, `subarray`, `toString`) used throughout the network and process chapters. Worker spellings must be imported exactly as written (aliased `Worker as W` is not recognised); `SharedResource` is recognised through its imported binding either way.

## Common pitfalls (the short list; each page has its own)

1. **Sharing the raw client instead of the handle.** A connected socket or pool object passed between loops is concurrent unsynchronised access to a single-threaded protocol object. There is no careful spelling of it. Per-loop clients, or a package offering genuine sharing, are the only doors.
2. **Capturing worker-local state in the factory.** The factory runs once, on the owner thread, for everyone. Capture primitives; build live objects inside.
3. **An `await` between deciding and writing.** Enqueue-then-write (or write-then-enqueue) must be one synchronous stretch on the owner thread, or another forwarded call runs in between and the pairing — and the FIFO — is lost.
4. **Baking tuning into the key.** `concurrency`, timeouts, and retries in the key string fork one intended pool into many. Identity is address/auth/database, canonicalised.
5. **Forgetting `release()` on a thread that exits.** Dropping a handle on a live thread releases its claim, but a thread that exits still holding handles leaks those claims until process exit (no thread-exit accounting in v1). Release before exit; `close` adapters exist to make that one word.
6. **Treating `quit` as `close`.** `quit` says the protocol goodbye on the shared `T` — for every holder. `close` drops only this handle. Choosing the wrong verb either kills the pool for everyone or leaks the goodbye.
7. **Using a handle after `release()`.** An error by contract. Release is the last thing a handle does.

## Recap

1. `SharedResource`: one `T`, created once on its owner thread; many independent worker-local handles; runtime owns single-init, refcount, and completion routing; you own the protocol and the key.
2. Reach for it when many loops must converge on one live, scarce protocol object; keep plain per-loop clients when the resource is cheap; use an external store when the shared thing is application data.
3. The two builder hazards are touching a protocol object from a foreign loop, and capturing the first caller's state in the factory. Both are prevented by the same discipline: build on the owner thread, keep scheduling+writing synchronous, match responses yourself.

## Next step

[A custom TCP protocol client](./custom-tcp.md) — the whole right-hand column of the table above, worked end to end on raw sockets: BE32 framing, per-connection FIFO matching, a round-robin pool head, the synchronous-vs-async factory fork, and the foreign-loop write lesson that explains why the owner thread exists.
