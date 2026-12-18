---
title: Concurrency
---
`std/concurrency` is the import door for CP3's threading facilities. It brings together three different tools that are often confused: **workers** (`Worker` / `Thread`), which run whole programs on separate threads; **`parallel.*`**, a synchronous pool for CPU-bound number work; and **`SharedResource`**, which lets several callers deliberately share *one* underlying object — a connection, a pool, a device handle — without sharing mutable program state between threads.

Import the names you need from `"std/concurrency"`:

```ts
import { SharedResource, Worker, Thread } from "std/concurrency";
```

Import `Worker`, `Thread` and `parallel` exactly as spelled, without an alias: those spellings are recognised by the compiler by name, so `Worker as W` or `parallel as p` is **not** recognised as the worker/parallel construct (a no-go pinned by the `std_concurrency_aliased_*` test cases; the cascading `CP3401` diagnostics never mention aliasing). The same two names are also available through the compatibility specifier `"std/worker"` (`import { Worker, Thread } from "std/worker"`), and both `Worker` (`new Worker(...)`) and `parallel.*` work with no import at all — the import never changes their meaning. `SharedResource`, by contrast, is reached only through `"std/concurrency"`, and its recognition is binding-aware: an aliased import (`SharedResource as SR`) is recognised too.

| Facility | Import | Where the work runs | Asynchronous? |
| --- | --- | --- | --- |
| `Worker` / `Thread` | `"std/concurrency"`, `"std/worker"`, or ambient (no import) | A separate OS thread with its own event loop and its own module state | No — workers communicate by typed messages (`postMessage` / `request`) |
| `parallel.*` | Ambient spelling (no import needed); an exact-name import is also accepted | A native thread pool, for the duration of one synchronous call | No — the calling thread blocks; pool threads have no event loop |
| `SharedResource<T>` | `"std/concurrency"` only | The underlying object `T` lives on a dedicated runtime owner thread; each caller's handle stays on the caller's loop | Yes — creation returns a promise, and forwarded-call completion is delivered on the caller's loop |

## Workers (`Worker` / `Thread`)

A worker is a separate compilation unit running on its own thread with its own module state. Nothing is shared with the main side: every message value crosses by copy, delivery is FIFO, and a throw inside the worker surfaces as an `"error"` event rather than a crash.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Worker` | `new Worker(path)` / `new Worker(entry)` | A static `.cp3` file path string, or an inline entry arrow `(thread: Thread<In, Out>) => { ... }` | A worker handle | Starts a worker. Main side: `postMessage(value)`, `on("message", listener)`, `on("error", listener)`, `await request(value)`, `terminate()`. Worker side: `thread.on("message", listener)`, `thread.postMessage(value)`. |
| `Thread` | `Thread<In, Out>` (type position only) | `In` = main→worker payload type, `Out` = worker→main; `undefined` in a direction means no values travel that way | — (a type name, not a runtime value) | The single annotation that types the worker's channel. It appears only on the worker entry arrow's parameter. |

Worker payloads are copyable values (numbers, strings, booleans, arrays, records, enums, and unions of those): handles and functions cannot cross, and module-level variables are *not* shared between the main thread and a worker. The full worker rules — entry shape, payload checks, and termination — are in [Worker modules](/language/12-modules-and-imports/01-importing-and-exporting-modules) and [Import-free constructors](/standard-library/12-collections); there is no separate worker API page, and the import forms above are the whole door.

## `parallel.*` — the bounded pool (ambient spelling, documented here)

`parallel` is documented with `std/concurrency`, not as a language builtin (the old language-apis `parallel` page is now a pointer here). The spelling needs no import, and an exact-name import never turns it into a callable object or namespace value — the compiler recognises the `parallel.for` / `parallel.reduce` / `parallel.run` spellings by exact name, directly. It distributes CPU-bound work across a pool of native threads, synchronously: the calling thread blocks for the duration of one call, closures run on pool threads without an event loop, and results are returned to the calling thread. The induction variable `i` has the signed index width (`isize`); arithmetic on it typically needs an explicit cast (`(i as f64)`).

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `parallel.for` | `parallel.for(range: Range, body: (i: isize) => undefined): undefined` | A `start..end` range (half-open: includes `start`, excludes `end`) and a counter body | `undefined` | Runs the body once per counter value, possibly concurrently on different pool threads. |
| `parallel.reduce` | `parallel.reduce(range: Range, initial: U, body: (acc: U, i: isize) => U): U` | A range, a starting value, and a combining function | `U` | Folds a whole range into one answer, returning values to the calling thread instead of writing shared state. |
| `parallel.run` | `parallel.run(...closures: (() => T)[]): T[]` | Any number of no-argument synchronous functions, all returning the same kind | `T[]` | Runs each function on the pool and collects results in argument order. |

```ts
const sum = parallel.reduce(0..n, 0, (acc, i) => acc + (i as f64) * (i as f64));
```

Safety contract, enforced by the checker:

- Closures are synchronous only — an `async` closure is refused (`CP3912`); pool threads have no event loop to drive an `await`.
- Closures cannot *write* captured state (`CP3902`); unsynchronised shared mutation is refused (`CP3901`). An indexed write through `parallel.for`'s own induction variable is the blessed exception. Results must be returned rather than written to shared state.
- `parallel.run` closures take no parameters and may not be generic; all must return the same kind (`CP3904`).
- The `parallel.reduce` accumulator must be a value type (a number, string, bool, array, record, enum, or a union of those), never a class instance, handle, promise, or function (`CP3913`).
- Unknown members are rejected (`CP3305`), wrong argument counts are `CP3403`, and the first argument of `for`/`reduce` must be a `start..end` range.

The teaching treatment (when to use the pool, when not to, worked examples) is in the Concurrency chapter's [`parallel` subchapter](/standard-library/25-concurrency/parallel/index.md) — the Workers pages hand off to it from [Worker messages, lifecycle, and retention](/standard-library/25-concurrency/03-workers-lifecycle.md). Reach for `parallel.*` when independent pieces of *computation* can run side by side and be combined on the calling thread — not when the pieces must share one live object or one connection. That second job is `SharedResource`'s.

## `SharedResource<T>` — one underlying object, many handles

A `SharedResource<T>` handle is a worker-local wrapper around an underlying object `T` (a connection pool, a client connection, a device handle, …). `T` itself never moves and is never touched from a caller's thread: it lives on a dedicated runtime **owner thread**. Each caller holds its own independent handle; calling a method on a handle forwards the call to `T` on the owner thread, and the completion returns to the *caller's* loop, so `await handle.method(...)` resumes where the caller already runs. Application code never shares mutable globals or objects between workers — a `SharedResource` handle is the deliberate, narrow exception. The only other sanctioned crossings are narrow single-operation features such as `ConcurrentMap` (see the [collections chapter](/standard-library/12-collections/05-bitset-and-concurrent-map.md)). Numeric shared memory is an explicit separate mechanism provided by imported `SharedArrayBuffer`, `SharedArray<T>` and `Atomics`; the ambient typed-array buffer remains non-shared.

### Creating a handle

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `SharedResource.create` | `SharedResource.create(factory, methods?, cleanup?): Promise<SharedResource<T>>` | A factory (below) and an optional methods object (below) | `Promise<SharedResource<T>>` | Always creates a **new, independent** `T`. No de-duplication: every `create()` call gets its own underlying object, however similar its arguments look. |
| `SharedResource.getOrCreate` | `SharedResource.getOrCreate(key, factory, methods?, cleanup?): Promise<SharedResource<T>>` | A key string, a factory, optional methods object and optional cleanup function | `Promise<SharedResource<T>>` | Returns a handle to the **one shared** `T` for its identity — `(package, type, key)` — creating it exactly once if it does not exist yet (see 'Identity and keys' below). |

| Parameter | Form | What it is |
| --- | --- | --- |
| `factory` | `() => T` or `async () => T` (a named function value of either shape also works) | Builds the underlying object. It runs **once, on the dedicated owner thread** — never on the first caller's thread — so anything the factory opens (a socket, a connection) is born on the owner thread and stays there. An `async` factory's own `await`s also run on the owner thread's loop. The factory takes no parameters. |
| `methods` | An optional object of adapter functions, e.g. `{ close: (resource) => resource.release(), quit: (resource) => ..., custom: (resource) => ... }` | Defines **worker-local** methods on the handle (next section). Each adapter receives the handle itself as its first argument. |
| `cleanup` | `(resource: T) => undefined` or an async function returning `Promise<undefined>` | Runs once on the owner's thread when the last handle and pending operation are gone. The runtime awaits asynchronous cleanup before disposal; throwing or rejecting still leads to disposal. Pass `undefined` for `methods` to omit adapters. |
| `key` | A string (`getOrCreate` only) | The package author's identity string for the shared object. Package and type are derived by the compiler automatically (see Identity) — the author supplies *only* this string. |

`T` is **inferred** from the factory: for a synchronous factory it is the factory's return type, and for an `async` factory it is the type the returned promise resolves to. There is no explicit type argument — writing one is rejected (`CP3401`); write `SharedResource.getOrCreate(key, () => new RedisPool(...))` and let inference carry `T`. The returned promise settles on the **caller's** loop, whichever thread created the resource or finished the factory.

For a resource requiring protocol shutdown, pass a cleanup callback as the last argument. For example:

```ts
const pool = await SharedResource.getOrCreate(
  key,
  factory,
  undefined,
  async (resource: Pool): Promise<undefined> => {
    await resource.disconnect();
    return undefined;
  },
);
```

The callback sees the underlying object rather than a worker-local handle. A failed factory must clean up any objects it allocated before publishing. See [Release and owner cleanup](/standard-library/25-concurrency/shared-resource-practice/finalizing.md).

### The handle

Each caller receives its own handle object, local to that caller (main thread, server loop, or worker). Handles to one shared `T` are independent objects: releasing one never disturbs another.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `release` | `release(): undefined` | — | `undefined` | Gives up this handle's claim on the underlying `T` immediately (see Lifecycle). Owner cleanup may still be pending. Idempotent: releasing twice — or releasing after the handle was already accounted for — is safe and does nothing the second time. |
| Forwarded method | `resource.<method>(...args)` | Whatever `T`'s method takes | That method's result — a `Promise` whose completion is delivered on the caller's loop when the method is `async` | Forwards the call to the underlying `T` **on the owner thread**. `T` is only ever touched there, so the package's own object needs no cross-thread locking of its own state (its protocol scheduling still matters — see Responsibilities). |
| Adapter method | Any name from the `methods` object, e.g. `resource.close(...)`, `resource.quit(...)` | Whatever the adapter function takes, after the handle it is given | Whatever the adapter returns | A **worker-local** method defined on the handle by the package. The adapter runs on the caller's side and composes the handle's own operations — forwarding `T` methods and `release()` — into the vocabulary the package wants to expose. |

The canonical adapters are `close` and `quit`:

```ts
const pool = await SharedResource.getOrCreate(key, factory, {
  close: (resource) => resource.release(),   // "I am done with my handle"
  quit: (resource) => resource.shutdown(),   // package-defined, forwarded to T
});
```

The `close` adapter simply releases *this* handle. The `quit` adapter is package-defined: the body above forwards to a method named `shutdown` on the underlying `T` (where `resource.shutdown()` runs on the owner thread) — a package whose protocol has a polite goodbye (a Redis `QUIT`, a socket shutdown) exposes it this way instead of leaking `T`'s method names. Custom adapters follow the same shape: they receive the handle, run locally, and may forward `T` methods, call `release()`, or combine both.

Using a handle after `release()` is an error: forwarded calls on a released handle reject rather than silently touching a resource that may already have been destroyed, and adapters must not be used on a released handle either.

### Which types can be shared, and what forwards (v1 boundary)

`T` must be a **handle type**: a user class, a native-binding handle/class, or a std nominal handle type (the `std/network` transport sockets, `Buffer`/typed arrays, collections handles such as `Map`/`Set`, `Date`, `Stopwatch`, text codecs, `URL`/`URLSearchParams`, `EventEmitter`, `RegExp`, …). Primitives, strings, arrays, records, unions/options, functions, enums, promises, and `SharedResource<T>` itself are rejected — a shared resource is a native-backed handle whose operations are serialised on its owner thread, not a plain value. There is no user-facing registration spelling in v1.

Forwarding has a precise v1 boundary:

- A **user-class method** of `T` forwards to the owner thread, sync or async (plain parameters only — rest and `ref` parameters do not forward).
- A **native-binding method** of `T` forwards with value parameters only (a native handle's `isNull` forwards as a null check, with no arguments).
- **Std nominal** `T` methods (for example a bare `TcpSocket`'s own methods) do **not** forward in v1 — such types acquire, release, and take adapters, but their methods stay local: wrap the std object in your own user class — as the TCP sketch below does — and forward the wrapper's methods instead.
- Bare member reads off a handle (a `T` field, a bound method value) are not supported in v1: call the method, or `release()` the handle. Optional calls (`handle?.method()`) likewise.
- `SharedResource.create` / `getOrCreate` must be called directly in v1 (bound statics are not supported).
- An exception thrown inside a forwarded method — sync throw, or an async method's rejection on the owner thread — **rejects the caller's promise**; it does not surface on the owner thread or crash the caller.

### Adapter typing rules

- Each adapter is a function `(resource, ...args) => ...`; its first parameter is the handle itself, contextually typed `SharedResource<T>` — leave it unannotated in an inline adapter (an annotation must accept that type).
- Parameters *after* the first must be annotated; their types become the handle method's parameter types. No rest parameters, no computed keys, no spread in the `methods` object.
- Adapters are usually inline arrows; a binding-held object whose fields are all functions also works, but then each adapter's first parameter must be annotated `SharedResource<T>` explicitly (a binding-held object gets no contextual handle type).
- An adapter **wins** over every other member of the same name — including `release` and `T`'s own methods. Name an adapter `release` and you have replaced the built-in.
- A handle carrying adapters has a distinct type (`SharedResource<T, Adapters>` in the type model): annotating it as bare `SharedResource<T>` does not type-check in v1. Let inference carry the handle type.

### Lifecycle

| Stage | What happens |
| --- | --- |
| First `getOrCreate` for an identity | The first caller claims the identity and its factory executes — once — on a dedicated runtime owner thread. Concurrent callers for the same `(package, type, key)` wait; their factories never run. |
| Factory succeeds | The resource is ready. Every waiting caller (and every later caller) receives its **own independent handle** to the **same** underlying `T`. |
| Factory fails | The factory throws, or its promise rejects: **all current waiters reject** with that failure, no handle is delivered, and nothing is retained. |
| Next request after a failure | Retries from scratch: the factory runs again. A failure is never cached. |
| `create()` at any time | Always independent: a brand-new `T` on its own owner thread, never shared with any `getOrCreate` identity and never waited on by anyone. |
| `release()` | Atomically decrements the reference count. Releasing again is a no-op (idempotent). |
| Pending operations | A forwarded call already in flight **retains** the resource until it completes, even if every handle is released meanwhile — destruction waits for in-flight work. |
| Forgotten `release()` on a live thread | Dropping the last copy of a handle on a live thread (scope exit) releases its claim normally — a forgotten `release()` does not pin the resource forever. |
| Thread exits still holding a handle | **Leaks until process exit (known v1 limitation):** no thread-exit accounting exists, because handles legitimately migrate across threads. Release (or drop) handles before the holding thread/loop exits; do not rely on worker exit to reclaim them. |
| Last release | When the count reaches zero (and no operation is pending), `T` is destroyed **exactly once, on its owner thread**, and its registry entry is removed. Any supplied cleanup runs on the owner and settles before disposal. |
| After destruction | The registry does not keep resources alive indefinitely: a later `getOrCreate` for the same identity creates a fresh `T` (the factory runs again). |

### Identity and keys — who decides sharing

`getOrCreate` sharing is keyed by the triple **`(package, type, key)`**:

- **Package** and **type** are derived by the compiler automatically. The package half is the `name@version` of the nearest `package.json` above the calling file (a standalone file with no manifest above it falls back to `<unit>@0.0.0`), and the type half is the stable spelling of `T`. Package authors never write either half.
- **Key** is the one string the package author supplies.
- The runtime **hashes** the `(package, type, key)` identity and keeps only the digest. A key may therefore carry credentials (a URL with a password, an auth token): the plaintext is never logged and never retained by the registry.

Because package and type are part of the identity, equal key strings only collide when they should:

| Situation | Same resource? |
| --- | --- |
| Same package, same type, same key | Yes — one shared `T`, factory ran once |
| Same key string in a different package (for example `redis-cp3` vs `custom-redis`) | **No** — package is part of the identity |
| Same key string, different type in the same package (for example a `RedisPool` vs a `RedisSubscriber`) | **No** — type is part of the identity |
| Same package name, type, and key, but a different package **version** | **No** — a version bump is a different identity |

What goes *into* the key string is the package author's responsibility:

- **Include** everything that makes the underlying object the same object: its address, its credentials/auth identity, its database or tenant selection.
- **Exclude** tuning that does not change identity: concurrency limits, timeouts, retry counts. Two callers asking for the same server with different `concurrency` values must produce the **same** key (the first-created resource is the shared one); two callers naming different databases must not.
- **Canonicalise equivalent spellings** in the package's own key builder, so different spellings of the same endpoint (host-name case, a default port written out or omitted, an explicit `/0` database) produce one identical key string. The runtime compares keys byte-for-byte after hashing — it cannot know that two spellings mean the same server.

### Responsibilities — runtime vs package author

Sharing one live object across callers splits cleanly in two. The runtime guarantees the *sharing mechanics*; the package guarantees the *protocol* running inside the shared object.

| CP3 runtime owns | Package author owns |
| --- | --- |
| Creating the shared object **once** per identity — no duplicate creation | The protocol itself: request scheduling and ordering on the owner thread |
| Simultaneous initialisation: concurrent first callers wait instead of racing the factory | Matching each response to the request that asked for it |
| Premature destruction: the reference count (and pending-operation pins) keep `T` alive while anyone holds a handle or has work in flight | Socket-write safety: serialising writes to the underlying connection so concurrent forwarded calls never interleave bytes |
| Destroying `T` exactly once, on its owner thread, when the last handle is released | The key string: including address/auth/database, excluding concurrency/timeouts, and canonicalising equivalent spellings |
| Correct completion delivery — every forwarded call's result returns to **its own caller's** loop, never a neighbour's | Keeping the underlying object's methods safe to call from the owner thread (its state is confined there, but its protocol invariants are the package's) |

### Worker-local handles, not shared globals

A `SharedResource` handle is a small local wrapper. The underlying object stays on its owner thread. In an [HTTP Worker cluster](/standard-library/25-concurrency/06-http-worker-clusters.md), each worker keeps its own globals, counters, and caches. If the package needs one connection pool for the entire cluster, every worker calls `getOrCreate` with the same key and receives its own handle to that pool.

## Examples

### A package offering a shared client: `createClient(url, { concurrency, shared })`

Application code never touches `SharedResource` directly — the package owns the factory, the key, and the adapters. The `shared` option picks the door: `true` shares one underlying pool process-wide, `false` creates an independent one.

```ts
// Application code
const client = await createClient("redis://127.0.0.1:6379/0", { concurrency: 16, shared: true });
const reply = await client.ping();  // forwarded T method, completed on this loop
await client.quit();                // package adapter (see below)
client.close();                     // this handle's release() — other holders unaffected
```

Inside the package, the same surface is built from `SharedResource`:

```ts
import { SharedResource } from "std/concurrency";

class RedisPool {
  url: string;
  size: f64;

  constructor(url: string, size: f64) {
    this.url = url;
    this.size = size;
  }

  async ping(): Promise<string> {
    // Package protocol: send PING on an owned connection, await its reply.
    return "PONG";
  }

  async disconnect(): Promise<undefined> {
    // Package protocol: polite shutdown of the owned connections.
    return undefined;
  }
}

function redisKey(url: string): string {
  // The package's canonical key: address + auth + database, with equivalent
  // spellings normalised here. Concurrency and timeouts stay out of the key.
  return url;
}

// Deliberately not `async`: the wrapper returns the SharedResource promise directly.
export function createClient(url: string, options: { concurrency: f64; shared: bool }) {
  const factory = () => new RedisPool(url, options.concurrency);
  if (options.shared) {
    return SharedResource.getOrCreate(redisKey(url), factory, {
      close: (resource) => resource.release(),
      quit: (resource) => resource.disconnect(),
    });
  }
  return SharedResource.create(factory, {
    close: (resource) => resource.release(),
    quit: (resource) => resource.disconnect(),
  });
}
```

Every loop or worker that calls `createClient` with `shared: true` and the same canonical key receives its own handle to the one pooled `RedisPool`; the pool is built exactly once, on its owner thread, however many callers arrive at the same moment. `client.close()` on any one handle only drops that handle's claim — the pool survives until the *last* holder releases (or drops its handle on a live thread), and is then destroyed once, on the owner thread. (A thread that exits still holding handles leaks those claims until process exit — see Lifecycle; release before exit.)

### A custom TCP protocol client (sketch)

A package built on raw sockets ([`std/network`](./network.md)) uses the same shape. The factory runs on the owner thread, so the socket and all protocol work stay there. The wrapper keeps the socket local to its constructor and stores a typed function that closes over it.

```ts
import { connectTcp } from "std/network";
import { SharedResource } from "std/concurrency";

class LineConnection {
  writeLine: (request: string) => bool;

  constructor(host: string, port: f64) {
    const socket = connectTcp(host, port);
    this.writeLine = (request: string): bool => socket.write(request + "\n");
  }

  async call(request: string): Promise<bool> {
    // The forwarded method runs on the owner loop.
    return this.writeLine(request);
  }
}

export function createClient(host: string, port: f64) {
  const key = "tcp://" + host + ":" + `${port}`; // canonical address; no tuning knobs
  return SharedResource.getOrCreate(key, () => new LineConnection(host, port), {
    close: (resource) => resource.release(),
  });
}
```

This sketch shows ownership and forwarding. Add connection handling, response matching, write serialisation, and framing for a complete client. These are the package author's side of the Responsibilities table; the runtime side — one connection per `(package, type, key)`, no duplicate connects from concurrent callers, exactly-once destruction — is inherited from `getOrCreate`.

### `release()`, `close()`, and `quit()`

```ts
import { SharedResource } from "std/concurrency";

class Service {
  async ping(): Promise<string> { return "PONG"; }
  async stop(): Promise<undefined> { return undefined; } // protocol shutdown, on the owner thread
}

const service = await SharedResource.create(() => new Service(), {
  close: (resource) => resource.release(),
  quit: (resource) => resource.stop(),
});

await service.ping();   // forwarded to Service.ping on the owner thread
await service.quit();   // worker-local adapter -> forwarded Service.stop()
service.close();        // worker-local adapter -> release() this handle
service.release();      // second release: idempotent, a safe no-op
```

`create` is used here because this caller wants its own independent `Service`; with `getOrCreate` the same adapters sit on handles that share one underlying object.

## Shared memory

Import `SharedArrayBuffer`, `SharedArray` and `Atomics` from `std/concurrency`.

| Surface | Signature or result |
| --- | --- |
| Shared backing | `new SharedArrayBuffer(byteLength)`; read-only `byteLength` |
| Typed view | `new SharedArray<T>(buffer, byteOffset?, length?)`; read-only `length` |
| Read/write | `Atomics.load(view, index)`; `Atomics.store(view, index, value)` |
| Read-modify-write | `Atomics.add/sub/and/or/xor/exchange(view, index, value)` |
| Conditional write | `Atomics.compareExchange(view, index, expected, replacement)` |

Views support signed and unsigned 8-, 16-, 32-, and 64-bit integers. Operations are sequentially consistent. Store returns the stored value; modifications return the previous value; load returns the current value. See [Shared arrays and atomic operations](/standard-library/25-concurrency/07-atomics.md).

## Message ports and broadcast

| Surface | Signature |
| --- | --- |
| Paired endpoints | `new MessageChannel<In, Out>()`; `port1: MessagePort<In, Out>`, `port2: MessagePort<Out, In>`; one type gives symmetric channels. |
| Port | `postMessage(value: Out): bool`, `on("message", listener)` (takes `In`), `on("error", listener)` (takes a string), `close(): undefined`, `transfer(): MessagePort<In, Out>` |
| Broadcast | `new BroadcastChannel<T>(name)`; `postMessage(value: T): undefined`, the two listener events, and `close()` |

See [Message ports and broadcast channels](/standard-library/25-concurrency/08-message-ports.md) for transfer ownership and process-local broadcast semantics.

## Related pages

- [Concurrency teaching chapter](/standard-library/25-concurrency/) — the mental model, workers done right, `SharedResource` in depth, and choosing between loops, workers, `parallel`, and shared handles
- [parallel](../language-apis/parallel.md) — moved: this page is now the canonical `parallel.*` signature home; that page is a pointer
- [Network](./network.md) — raw sockets a shared protocol client is typically built on, and the multi-loop server whose loops need `SharedResource` to share deliberately
- [HTTP Worker clusters](/standard-library/25-concurrency/06-http-worker-clusters.md) — one server per worker, isolated module state, and a common listening port
- [Worker modules](/language/12-modules-and-imports/01-importing-and-exporting-modules) — the worker construct behind `Worker` / `Thread`
- [Import-free constructors](/standard-library/12-collections) — the ambient `Worker` / `Thread` names
