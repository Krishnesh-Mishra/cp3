---
title: "Concurrency"
---
Concurrency is the discipline of running several pieces of work at overlapping moments without letting them corrupt each other. In CP3 the question is never merely "how do I go faster?" — it is first "what runs where, and what may each piece touch?". This chapter answers those two questions in order, because in CP3 the second decides the first.

## What this chapter teaches, and where it sits

This is the standard library's threading chapter. `Worker`/`Thread`, `parallel.*`, and `SharedResource` are collected under one import door — `std/concurrency` (with `"std/worker"` as a compatibility alias for the worker half) — and taught here, in one place, in learning order. They are deliberately **not** taught as language builtins: the [global builtins chapter](/language/15-global-built-ins/index) lists only the ambient spellings and points here, and the [Asynchronous programming chapter](/language/13-async-programming/index) keeps a short pointer subchapter that draws the async-vs-parallel line. If you arrived from those chapters, you are in the right place; everything threading-related lives in the pages below, with exact signatures on the [concurrency reference page](/api-reference/standard-library/concurrency.md).

## The mechanisms at a glance

CP3 offers several mechanisms for overlapping work, plus the external-store pattern. They are not interchangeable flavours of one feature:

| Mechanism | What it is | What crosses | Taught in |
| --- | --- | --- | --- |
| **One event loop** (`createServer()`) | One thread running your whole program; `await` interleaves waiting work without preempting it | Nothing — there is only one loop | [The concurrency mental model](./01-mental-model.md) |
| **HTTP Worker cluster** | N event loops in one server process, one per OS thread, each running your whole application independently | Nothing by default — N loops means N copies of all module state | [HTTP Worker clusters](./06-http-worker-clusters.md) |
| **Workers** (`new Worker(...)`) | Whole programs on separate threads with their own loops, imports, and state, talking to their creator by typed messages | Deep-copied values, FIFO, in both directions | [Workers: file and inline entries](./02-workers.md) and [Worker messages, lifecycle, and retention](./03-workers-lifecycle.md) |
| **`parallel.*`** | A synchronous native thread pool borrowed for the duration of one call, for CPU-bound arithmetic | Return values only — closures return results to the calling thread and never write shared state | [The `parallel` subchapter](./parallel/index.md) of this chapter (see the learning map below) |
| **`SharedResource<T>`** | One underlying live object (a connection pool, a client) living on its own owner thread, reachable from many loops through small per-caller handles | Calls forwarded to the owner thread; completions return per caller. Handles never share program state | [SharedResource basics](./04-shared-resource.md), then the [practice walkthroughs](./shared-resource-practice/index.md) |
| **Message ports and broadcasts** | Paired transferable endpoints and named groups | Copied messages and explicit port transfers | [Message ports and broadcast channels](./08-message-ports.md) |
| **Shared arrays and atomics** | Shared typed integer backing accessed through atomic operations | The backing is retained by multiple workers | [Shared arrays and atomic operations](./07-atomics.md) |
| **External stores** (Redis, PostgreSQL, …) | Mutable application state that lives outside the process, reached by every loop through its own client | Whatever the store's protocol carries — the loops are clients, not sharers of memory | [Choosing the right tool](./05-choosing-a-tool.md) |

Each mechanism exists because the others cannot do its job. Loops and workers give you isolation but no sharing; `parallel` gives you shared computation but no live objects; `SharedResource` gives you one shared live object but no shared program state; an external store gives you genuinely shared *data* at the price of living outside the process. The chapter teaches the mental model first, then each mechanism inside that model, and ends with a decision guide for choosing between them when a real program needs several at once — which production programs usually do.

## Definitions

The chapter uses these terms with exactly these meanings:

1. **An event loop** is the runtime's scheduler for one thread: it runs your synchronous code, then queued microtasks, then due timers and I/O completions, then waits. One loop means one thread of execution for your code: handlers on the same loop never run at the same instant, so plain counters need no locks ([the server chapter's execution model](../13-network/02-server/index.md) states this precisely).
2. **A worker** is a separate OS thread with its own event loop and its own copy of module state. Values cross between a worker and its creator only as deep-copied messages.
3. **Module state** means everything declared at the top level of your files: globals, counters, caches, arrays built at startup, clients created at startup. It belongs to exactly one loop. Two loops replaying the same file produce two independent copies.
4. **An HTTP Worker cluster** starts N workers explicitly. Each worker creates one HTTP server and owns the connections it accepts.
5. **A channel** is the typed message path between a worker and its creator, declared once as `Thread<In, Out>` on the worker entry: `In` travels creator→worker, `Out` travels worker→creator, and `undefined` in a direction means no values travel that way.
6. **A payload** is a message value. Payloads are deep-copied value types — numbers, strings, booleans, arrays, records, enums, unions of those. Handles, sockets, promises, and functions cannot cross.
7. **An owner thread** (for `SharedResource`) is a dedicated runtime thread on which one underlying object lives for its entire life. Callers never touch that object directly; they hold handles and forward calls to it.
8. **A handle** is the small per-caller wrapper around a shared object, or the creator-side object of a worker. Worker handles are *owning and move-only*: while a handle lives in a suspended frame, its worker lives; when the handle is destroyed, the worker terminates. `SharedResource` handles are ordinary per-loop objects — the shared thing is the object behind them.
9. **Deep copy** crossing means a message value is copied into the receiving side's own memory. After the crossing, the two sides hold unrelated objects with equal contents — changing one never changes the other.

## Two safety rules for the whole chapter

**Rule one: nothing is shared unless a mechanism says so.** Module state, globals, caches, arrays, and connections belong to exactly one loop. The mechanisms that deliberately cross that boundary include: worker messages (copies), `parallel` results (returned values), `ConcurrentMap` single operations, `SharedResource` handles (calls, not state), external stores (their own protocols), transferable message ports, and explicitly shared numeric buffers. Everything else stays home — and there is no spelling, flag, or idiom that makes a plain CP3 variable shared across loops. When a design seems to need one, the answer is one of the rows in the table above, chosen honestly, or a redesign around an external store.

**Rule two: start at one loop.** Every multi-loop mechanism multiplies startup work (module initialisers replay per loop), memory (per-loop caches and buffers), and connection counts (clients created at module scope exist once per loop). Scale out only against a measured, CPU-bound reason. [Choosing the right tool](./05-choosing-a-tool.md) gives the checklist — connection math first — for deciding whether the reason is real before you pay for it.

A third distinction runs underneath both rules and prevents most beginner errors: **copies versus live objects**. Messages and `parallel` results move *copies of values*; they can never move a live connection, pool, or socket, because a live object is inherently tied to the thread and loop that opened it. If your design needs the *same live object* reachable from several loops, messages and pool results are the wrong tools by definition — that is `SharedResource`'s narrow job (chapter 4), and it is granted by the object's package, never improvised by hand.

## The learning map for this chapter

Read in order. Each page builds on the last, and the two practice-oriented subchapters can be read as worked companions to the basics pages before them.

1. [The concurrency mental model](./01-mental-model.md) — one loop, then N loops as N workers; per-loop module-state islands (counters, caches, arrays); pinned connections; the Node-cluster vs Go-goroutine analogy; when one loop is enough and what justifies more.
2. [Workers: file and inline entries](./02-workers.md) — the two spellings of `new Worker(...)`, the typed `Thread<In, Out>` entry contract, payload rules and deep-copy semantics, what cannot cross, and worked file/inline examples.
3. [Worker messages, lifecycle, and retention](./03-workers-lifecycle.md) — `postMessage`/`on` streaming vs `await request` round trips, FIFO delivery, error events, `terminate()` and shutdown draining, the handle-retention pitfalls (handles cannot be stored in containers; loop-local handles die), the suspended-frame `spawnAndHold` pattern, and the supervisor/cluster architecture from `examples/server-multithreaded`. Ends with a handoff: CPU-bound bursts are not workers — see the [`parallel` subchapter](./parallel/index.md).
4. [HTTP Worker clusters](./06-http-worker-clusters.md) — move the worker count into the supervisor, bind one endpoint, and plan worker-local state, readiness, and shutdown.
5. [**The `parallel` subchapter**](./parallel/index.md) — [`parallel.for`](./parallel/for.md), [`parallel.reduce`](./parallel/reduce.md), and [`parallel.run`](./parallel/run.md): the synchronous bounded pool for CPU-bound work, capture safety, and when *not* to use it. (Subchapter of this chapter; the Workers pages hand off to it explicitly.)
6. [SharedResource basics](./04-shared-resource.md) — deliberately sharing one live object: the `(package, type, key)` identity with automatic hashing, `create` vs `getOrCreate`, sync and async factories with `T` inference, owner-thread forwarding, `close`/`quit` adapters, the full lifecycle table, and the runtime-vs-package responsibilities split.
7. [**The SharedResource practice subchapter**](./shared-resource-practice/index.md) — worked package walkthroughs built on the basics: [a custom TCP protocol client](./shared-resource-practice/custom-tcp.md), [a child-process coordinator](./shared-resource-practice/child-process-coordinator.md), and [the package-authoring pattern](./shared-resource-practice/package-authoring.md). Read after the basics page; the [package authoring guide](/package-management/02-authoring-packages/03-sharing-a-resource.md) is the short checklist version for package authors.
8. [Choosing the right tool](./05-choosing-a-tool.md) — the decision guide across all mechanisms (single loop, Worker clusters, `parallel.run`/`reduce`, `SharedResource` singletons, external stores, child-process coordinators), each row with use-when and avoid-when, plus the scaling checklist and practical guidance on atomics and channels.

Additional mechanisms:

- [Message ports and broadcast channels](./08-message-ports.md) — transferable typed endpoints and process-local broadcasts.
- [Shared arrays and atomic operations](./07-atomics.md) — integer shared memory and atomic updates.
- [Release and owner cleanup](./shared-resource-practice/finalizing.md) — the cleanup callback after the last reference and operation finish.

## Prerequisites

Two earlier chapters are assumed. The [server chapter](../13-network/02-server/index.md) explains the single-loop HTTP execution model that chapter 1 builds on. The [collections chapter](../12-collections/05-bitset-and-concurrent-map.md) states the one place ordinary program state may be touched from several threads at the level of single operations (`ConcurrentMap`) — chapter 1 places that exception inside the wider model. Readers new to workers specifically should also skim the [modules chapter](/language/12-modules-and-imports/01-importing-and-exporting-modules) for the entry-file shape, since a file worker is a module with a default-exported entry arrow.

## Imports and the aliasing rule

The import door is `"std/concurrency"`; `"std/worker"` is a compatibility alias for the worker half:

```ts
import { SharedResource, Worker, Thread } from "std/concurrency";
```

Workers and `parallel` also work with no import at all (ambient spellings recognised by exact name). Import `Worker`, `Thread`, and `parallel` exactly as spelled, never aliased (`Worker as W` / `parallel as p` are not recognised constructs — pinned by the `std_concurrency_aliased_*` test cases, which fail with cascading diagnostics that never mention aliasing). `SharedResource` is the exception: its recognition follows the imported binding, so `SharedResource as SR` works. Every spelling in this chapter is specified signatures-first on the [concurrency reference page](/api-reference/standard-library/concurrency.md), which is the lookup companion to this chapter — keep it open while reading.

## Which question, which page

- "Why did my counter repeat small numbers across workers?" → [The concurrency mental model](./01-mental-model.md) (islands, pinned connections).
- "How do I spawn a worker, and what shape must its entry have?" → [Workers: file and inline entries](./02-workers.md).
- "My workers die after startup / I can't put handles in an array." → [Worker messages, lifecycle, and retention](./03-workers-lifecycle.md) (`spawnAndHold`).
- "How do I split CPU math across threads?" → the [`parallel` subchapter](./parallel/index.md), handed off from the end of [Worker messages, lifecycle, and retention](./03-workers-lifecycle.md).
- "Twenty loops, twenty pools — I need one pool." → [SharedResource basics](./04-shared-resource.md), then the [practice subchapter](./shared-resource-practice/index.md).
- "I author a package; should it offer `shared: true`?" → [Sharing one resource between loops](/package-management/02-authoring-packages/03-sharing-a-resource.md).
- "Which mechanism for *my* workload?" → [Choosing the right tool](./05-choosing-a-tool.md) (scenario table + scaling checklist; run the connection math there first).
- "Exact spelling/signature?" → [Concurrency reference](/api-reference/standard-library/concurrency.md).

## Recap

1. Concurrency in CP3 is first a question of placement: which loop runs what, and what each loop may touch.
2. Choose among: one loop, an HTTP Worker cluster, workers, `parallel`, `SharedResource` — plus external stores for genuinely shared data. The basics pages teach each inside one mental model; the practice subchapters work them; the decision guide chooses between them.
3. Nothing is shared unless a mechanism says so; start at one loop and scale out only against measurement.
4. Copies cross by message or return value. Transferable ports and atomic views provide explicit additional crossings; live resources use owner-forwarded handles.
5. The import door is `"std/concurrency"`; `Worker`/`parallel` also work ambiently, unaliased only, while `SharedResource` may be aliased.

## Next step

[The concurrency mental model](./01-mental-model.md) — how workers own module state and when one loop is enough.
