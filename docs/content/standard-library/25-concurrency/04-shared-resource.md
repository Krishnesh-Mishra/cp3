---
title: "SharedResource basics"
---
Chapter 1 said nothing is shared unless a mechanism says so. This page teaches the mechanism that says so for *live objects*: `SharedResource<T>`. If your program runs twenty workers on twenty event loops, and those twenty loops all need the same Redis connection pool, there are exactly two honest shapes: twenty separate pools (the decision guide does that arithmetic, and it is ugly), or **one** pool that every loop reaches through its own handle. `SharedResource` is the second shape, engineered so that the sharing is narrow, typed, and lifetime-correct.

The reference contract for this surface — signatures in lookup form — lives on the [concurrency reference page](/api-reference/standard-library/concurrency.md); this page teaches the reasoning, the lifecycle, and the authoring rules around it. (`SharedResource` is reached only through `import { SharedResource } from "std/concurrency"`; unlike `Worker`/`parallel` it has no ambient spelling. Its aliased import *does* work — see below.)

## Definitions

1. **The underlying object `T`** is the live thing being shared: a pool, a client connection, a device handle. It is created once per identity and lives on a dedicated runtime **owner thread** for its whole life. Callers never touch it directly.
2. **A handle** is the small worker-local wrapper a caller receives. Each caller (loop, worker, main thread) holds its own independent handle to the same `T`. Handles are ordinary per-loop objects (chapter 1 islands) — the *shared* thing is `T`, behind the runtime's forwarding.
3. **An identity** is the triple `(package, type, key)`. Two `getOrCreate` calls share one `T` exactly when all three agree. Package (`name@version` from the nearest `config/package.json` above the calling file, with a stable `<unit>@0.0.0` fallback for standalone files) and type (the stable spelling of `T`) are derived by the compiler automatically; the author supplies only `key`.
4. **`T` inference.** There is no explicit type argument — writing one is rejected (`CP3401`). `T` is inferred from the factory: a synchronous factory contributes its return type; an `async` factory contributes the type its promise resolves to.
5. **An adapter** is a worker-local method defined on the handle by a `methods` object at creation. It receives the handle as its first argument and composes forwarded calls and `release()` into the vocabulary the package wants (`close`, `quit`, …).
6. **Reference counting.** Every handle holds one claim on `T`. Releasing decrements; pending operations pin `T` until they complete; at zero claims and zero pending work, `T` is destroyed exactly once, on its owner thread.

## Why sharing is needed: the twenty-worker pool problem

Start from the multiplication every multi-loop program pays. With W loops each creating its own clients at module scope, total connections are **W × per-worker pool size**: 20 workers × a PostgreSQL pool max of 16 is up to **320** potential connections — most of them idle, all of them billed against the server's limits, and discovered eventually by the server's `max_connections` at the worst possible moment. Redis is gentler (concurrency 1 per worker: 20 connections, not 320), but the shape is the same: the fan-out multiplies everything you did not mean to multiply.

`SharedResource` collapses the multiplier for the objects a package designates as shareable: 20 workers × `getOrCreate` with one identity = **one** pool, built once, on its owner thread, with twenty handles onto it. The loops still share no *program state* (counters, caches, arrays remain islands, chapter 1); they share one *runtime-managed object* whose protocol is written to be driven from many callers. That narrowness is the entire design: sharing is a property of specific objects, granted by their packages, never a general weakening of isolation — and never something application code improvises by passing a live client between loops (see Pitfalls).

## Creating handles: `create` versus `getOrCreate`

| Call | Sharing | When to use it |
| --- | --- | --- |
| `SharedResource.create(factory, methods?, cleanup?)` | **None.** Every call builds a brand-new, independent `T` on its own owner thread. No de-duplication, however similar the arguments look. | This caller wants its own unshared instance (a private connection, a per-tenant object). |
| `SharedResource.getOrCreate(key, factory, methods?, cleanup?)` | **One per identity.** Concurrent callers for the same `(package, type, key)` wait for the first factory and then each receive their own handle to the same `T`. | Loops/workers that must converge on one shared pool/client. |

Both return `Promise<SharedResource<T>>`, settling on the *caller's* loop whichever thread ran the factory. Both execute the factory **once, on the owner thread** — never on the first caller's thread — so anything the factory opens (a socket, a connection) is born on the owner thread and stays there. An `async` factory's own `await`s likewise run on the owner thread's loop. The factory takes no parameters; an arrow of either shape or a named function value works. Adapters are written in arrow form (`close: (resource) => resource.release()`).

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

`T` here is `Service`, inferred from `() => new Service()`. Write `SharedResource.getOrCreate(key, () => new RedisPool(...))` and let inference carry the type — there is no explicit type argument to write, and the compiler derives the type half of the identity from the factory for you. (The factory may also be a named function of either shape, and the `SharedResource` import itself may be aliased — `SharedResource as SR` — unlike `Worker`/`parallel`: this construct's recognition follows the imported binding, because the binding is what carries the constructor.)

Methods on `T` are *forwarded*: `handle.method(...)` runs on the owner thread, and the completion returns to the caller's loop, so `await handle.method(...)` resumes where the caller already runs. The package's own object therefore needs no cross-thread locking of its state (it is confined to one thread) — but its *protocol* invariants (request scheduling, response matching, write serialisation) remain the package author's problem, as the responsibilities table below states. An exception inside a forwarded method — a sync throw, or an async method's rejection on the owner thread — **rejects the caller's promise**: failure travels back to the caller, never silently on the owner thread.

### Factory discipline: capture configuration, build everything else

Because the factory executes **once, on the owner thread, for all callers**, it may capture only plain configuration (URLs, numbers, strings). Everything it needs it must build where it runs. The concrete failure: a factory that closes over the *first caller's* loop-local state — its counter, its cache, a client it opened, a socket belonging to that loop — reads that state on the wrong thread and then freezes the consequences into the shared object for every caller. Symmetrically, a factory that opens a socket from a per-caller variable (host chosen by caller 1) silently makes caller 1's choice everyone's object — which is precisely what the key is for: identity-varying inputs belong in the key (below), where they split identities instead of being captured by whoever raced first.

A cleanup callback is optional after the methods object. Pass `undefined` for methods when you want only cleanup. It receives the underlying object on its owner thread and can perform sync or async shutdown once all handles and pending operations are gone. See [Release and owner cleanup](./shared-resource-practice/finalizing.md).

## Which types can be shared, and what forwards (the v1 boundary)

Two checks happen at compile time, and both are refusals rather than runtime surprises.

First, **`T` must be a handle type**: a user class, a native-binding handle/class/record, or a std nominal handle type (the `std/network` transport sockets, `Buffer`/typed arrays, collections handles such as `Map`/`Set`, `Date`, `Stopwatch`, text codecs, `URL`/`URLSearchParams`, `EventEmitter`, `RegExp`). Primitives, strings, arrays, records, unions/options, functions, enums, promises, and `SharedResource<T>` itself are rejected (`CP3401`) — a shared resource is a native-backed handle whose operations are serialised on its owner thread, not a plain value. There is no user-facing registration spelling in v1; a type the checker cannot recognise as a handle is rejected here.

Second, **forwarding has a precise v1 boundary**:

- A **user-class method** of `T` forwards to the owner thread, sync or async (plain parameters only — rest and `ref` parameters do not forward).
- A **native-binding method** of `T` forwards with value parameters only (a native handle's `isNull` forwards as a null check, with no arguments).
- **Std nominal** `T` methods (for example a bare `TcpSocket`'s own methods) do **not** forward in v1 — such types acquire, release, and take adapters, but their methods stay local: wrap the std object in your own user class and forward the wrapper's methods instead. (The practice subchapter's [custom-TCP walkthrough](./shared-resource-practice/custom-tcp.md) is exactly that wrapping shape.)
- Bare member reads off a handle (a `T` field, a bound method value) are not supported in v1: call the method, or `release()` the handle. Optional calls (`handle?.method()`) likewise, as are bound statics (`const c = SharedResource.create` — call it directly).

## Identity: the `(package, type, key)` triple, and collisions

Sharing is decided by identity, and identity is a triple. Package and type come from the compiler (the declaring package — spelled `name@version` from the nearest `config/package.json` above the calling file, with the `<unit>@0.0.0` fallback for standalone files — and the factory's result type); the author writes only the key string. The runtime hashes the triple and keeps only the digest — a key may carry credentials (a URL with a password, an auth token); the plaintext is never logged and never retained by the registry. (You must still never log key strings yourself: hashing protects the registry, not your own logs.)

Because package and type are part of the identity, equal key strings collide only when they should. Fix one key string, `"1234"`, and vary the rest:

| Situation (all with key `"1234"`) | One shared `T`? |
| --- | --- |
| Same package, same type, same key | **Yes** — one `T`, factory ran once |
| `redis-cp3` vs `custom-redis` (different packages) | **No** — package is part of the identity |
| A `RedisPool` vs a `RedisSubscriber` (same package, different types) | **No** — type is part of the identity |
| Same package/type/key, different package **version** | **No** — a version bump is a different identity |

The consequences are pleasant: two independently-authored Redis packages can each use the key `"1234"` for their own pools without ever merging them; a package can share a pool and a subscriber under the same key string without cross-talk; and upgrading a dependency never silently adopts a stale resource built by the old version. Collisions cost a duplicate pool (correct, if wasteful); the dangerous direction — two different objects forced into one identity — is structurally excluded by the triple.

## Lifecycle: who builds, who waits, who destroys

The supervisor and file workers that import the same module use the same compiled class definition. Their ordinary module state is thread-local. This allows a supervisor and its workers to acquire the same shared resource identity and execute its methods on the owner thread.

The full contract, stage by stage. Read it as the spec every handle obeys:

| Stage | What happens |
| --- | --- |
| First `getOrCreate` for an identity | The first caller claims the identity; its factory executes **once**, on the dedicated owner thread. Concurrent callers wait; their factories never run. |
| Factory succeeds | Every waiting caller (and every later caller) receives its **own independent handle** to the same `T`. |
| Factory fails | Throw or rejection: **all current waiters reject** with that failure, no handle is delivered, nothing is retained. |
| Next request after a failure | Retries from scratch — the factory runs again. A failure is **never cached**. |
| `create()` at any time | Always independent: a new `T` on its own owner thread, never shared, never waited on. |
| `release()` | Immediately releases this handle's reference; the owner may still run cleanup. **Double-release is safe**: releasing twice is a no-op the second time. |
| Pending operations | A forwarded call in flight **retains** `T` until it completes, even if every handle is released meanwhile. Destruction waits for in-flight work. |
| Forgotten `release()` on a live thread | Dropping the last copy of a handle (scope exit on a live loop) releases its claim normally — forgetting `release()` does not pin the resource forever. |
| Thread exits still holding a handle | **Leaks until process exit (known v1 limitation).** There is no thread-exit accounting — handles legitimately migrate across threads, so the runtime cannot tell "exited still holding" from "stored for later use". Release or drop handles before the holding thread/loop exits; never rely on worker exit to reclaim them. |
| Last release | Count reaches zero (and no operation pending): `T` is destroyed **exactly once, on its owner thread**, and its registry entry is removed. A supplied cleanup callback settles on the owner thread before disposal. |
| After destruction | The registry does **not** keep resources alive: a later `getOrCreate` for the same identity creates a fresh `T` (factory runs again). |
| Use after `release()` | Forwarded calls on a released handle **reject** rather than silently touching a resource that may already be destroyed; adapters must not be used on a released handle either. |

Three rows carry the design's character. *Failure rejects everyone and caches nothing* — a transient connect failure does not poison the identity for the process lifetime; the next caller retries cleanly, which is why a flaky first connect is a retry, not a restart. *Pending-then-release ordering* — releasing your handle mid-request does not yank the object out from under the in-flight call; the pin outlives the handle. *Registry amnesia* — the registry is a rendezvous point, not a cache; once the last claim goes, the identity is forgotten and the next caller pays a fresh factory. `release()` is therefore cheap to call defensively (idempotent), and forgetting it is survivable *while the holding thread lives* (dropping the handle releases the claim) — but a thread that exits still holding handles leaks those claims until process exit, and neither fact excuses using a released handle, which is an error by contract.

## Adapters: `close`, `quit`, and custom verbs

Packages rarely expose raw `T` method names to applications. They expose *adapters* — the `methods` object passed at creation — which define worker-local methods on the handle. Each adapter receives the handle itself as first argument and runs on the caller's side; it may forward `T` methods (executed on the owner thread), call `release()`, or combine both.

The canonical pair:

| Adapter | Definition | Meaning |
| --- | --- | --- |
| `close: (resource) => resource.release()` | `resource.release()` | "I am done with *my handle*." Other holders are unaffected; `T` survives until the last release. |
| `quit: (resource) => resource.disconnect()` | package-defined, e.g. `resource.disconnect()` / `resource.stop()` | A polite protocol goodbye forwarded to `T` (a Redis `QUIT`, a socket shutdown). The package chooses the forwarded verb; the adapter hides `T`'s name. |

Custom adapters follow the same shape — receive the handle, run locally, forward and/or release — under three typing rules. Only the first parameter (the handle) is inferred contextually, as the plain `SharedResource<T>`; every parameter after it **must be annotated**, because its type becomes the handle method's parameter type. An adapter **wins** over any other member of the same name, including `release` and `T`'s own methods — an adapter named `release` replaces the built-in. And a handle carrying adapters has a distinct type: annotating it as bare `SharedResource<T>` does not type-check, so let inference carry the handle type (exactly as the examples above do).

The discipline to maintain: `close`-family adapters release *this* handle only, never pretend to destroy the shared object; `quit`-family adapters perform the protocol's goodbye on `T` and leave lifetime to the reference count — so `await client.quit()` says goodbye but does **not** release your handle; `close()` afterwards still does. (On a shared handle, offer `quit` only when the goodbye is safe for every holder — a goodbye that shuts `T` down kills the pool for all of them.) Application code then reads naturally — `client.close()` relinquishes, `await client.quit()` says goodbye — without knowing which side of the boundary each verb executes on.

## Responsibilities: runtime versus package author

Sharing one live object splits cleanly in two. The runtime guarantees the *sharing mechanics*; the package guarantees the *protocol* inside the shared object. Neither side can do the other's job:

| CP3 runtime owns | Package author owns |
| --- | --- |
| Creating `T` **once** per identity — no duplicate construction under concurrency | The protocol itself: request scheduling and ordering on the owner thread |
| Simultaneous initialisation: concurrent first callers wait instead of racing the factory | Matching each response to the request that asked for it |
| Premature destruction: reference count + pending-operation pins keep `T` alive while anyone holds a handle or has work in flight | Socket-write safety: serialising writes so concurrent forwarded calls never interleave bytes |
| Destroying `T` exactly once, on its owner thread, at last release | The key string: address/auth/database **in**, concurrency/timeouts **out**, equivalent spellings canonicalised |
| Completion delivery: every forwarded call's result returns to **its own caller's** loop | Keeping `T`'s methods safe to call from the owner thread (state is confined there; protocol invariants are the package's) |

The boundary is the lesson: if two callers' bytes interleave on the wire, that is a protocol bug in the package, not a sharing bug in the runtime; if two pools are built for one identity, that is a runtime bug, and the package cannot fix it. When something goes wrong, first ask which column the symptom lives in.

## Key design: what must be in the key, and what must not

The key is the one string the author writes, and its contents decide whether sharing is correct. Two rules, then the canonicalisation trap:

**Include everything that makes the object the same object:** its address, its credentials/auth identity, its database or tenant selection. Two callers naming different databases must produce different keys — they are different objects sharing a host string, and merging them would cross tenants.

**Exclude tuning that does not change identity:** concurrency limits, timeouts, retry counts. Two callers asking for the same server with different `concurrency` values must produce the *same* key (the first-created resource is the shared one; the second caller's tuning knob is, for a shared object, simply not a second object). Baking `concurrency: 16` into the key would silently fork one pool into many — the exact fan-out `SharedResource` exists to prevent.

**Canonicalise equivalent spellings in the package's own key builder.** The runtime compares keys byte-for-byte after hashing; it cannot know that two spellings mean the same endpoint. The conninfo/URL traps are perennial:

- Host case: `redis://REDIS.example` vs `redis://redis.example` — same server, different bytes.
- Default port written or omitted: `redis://127.0.0.1:6379/0` vs `redis://127.0.0.1/0` — same server, different bytes.
- Explicit default database: `.../0` vs no database segment at all — same logical selection, different bytes.
- Connection strings (conninfo) with parameters in different orders, or with a tolerated default spelled out vs omitted — same destination, different strings.

The fix belongs to the package: parse the endpoint once, normalise case/defaults/ordering, and emit one canonical key (address + auth + database, nothing else). Applications then cannot accidentally fork the pool by spelling the same server two ways — and if they could, the failure mode is wasteful duplicates, never merged strangers, because identity comparison is exact.

## From the application side: `shared: true`

Application code never touches `SharedResource` directly — the package owns the factory, the key, and the adapters, and offers a `shared` option to pick the door: `true` shares one underlying pool process-wide via `getOrCreate`; `false` (or omitting it) creates an independent one via `create`. Redis- and PostgreSQL-style clients expose exactly this shape:

```ts
// Application code — one pool behind every loop, deliberately.
const client = await createClient("redis://127.0.0.1:6379/0", { concurrency: 16, shared: true });
const reply = await client.ping();  // forwarded method, completed on this loop
await client.quit();                // package adapter: polite protocol goodbye
client.close();                     // this handle's release(); other holders unaffected
```

Inside the package, the same surface is assembled from the primitives above: the factory builds the pool from the URL and concurrency, the key is the package's canonical endpoint string (address + auth + database; concurrency stays out — see *Key design*), `close` maps to `release()` and `quit` forwards to the pool's disconnect. Every loop calling with `shared: true` and the same canonical key receives its own handle to the one pooled object — built exactly once, on its owner thread, however many callers arrive at the same moment. The application-side rule is then short: use `shared: true` when the underlying service is meant to be one pool per process, and `close()` your handle when your loop's work is done (the pool itself dies only when the *last* holder releases or drops its handle on a live thread). Package authors: the [authoring guide's sharing page](/package-management/02-authoring-packages/03-sharing-a-resource.md) is the checklist version of everything on this page, plus the counting-server test harness that proves a package's sharing works.

## What sharing is not

- **Not shared program state.** Counters, caches, and arrays stay per-loop (chapter 1). Twenty handles onto one pool share the pool; they share nothing else.
- **Not shared memory.** This mechanism forwards object methods. For integer shared-memory coordination use [Shared arrays and atomic operations](./07-atomics.md).
- **Not a hand-shared client.** A raw socket/pool passed between loops by hand is the pitfall below; `SharedResource` exists precisely so packages can offer the safe version instead.

## Common pitfalls

1. **Sharing a raw client across threads.** Handing a connected socket/pool object from one loop to another (through a global, a message, a closure) puts a single-threaded protocol object under concurrent, unsynchronised access from several loops. The failure shapes are wedged event loops (a loop blocked awaiting a reply whose request/response pairing another loop interleaved), corrupted/interleaved protocol bytes on the wire, and outright crashes in the client code — and they present intermittently, because they need two loops' calls to overlap. There is no safe spelling of hand-sharing. The fix is never "be careful": it is per-loop clients (previous pages) or a package that offers genuine sharing through `SharedResource` (this page).
2. **The factory capturing worker-local state.** The factory executes on the owner thread, once, for all callers. State captured from the first caller's loop (its counter, its cache, a client it opened, a host it chose per-caller) is read on the wrong thread and then frozen into the shared object for everyone. Capture only plain configuration (URLs, numbers, strings); let the factory build everything it needs, where it runs; put per-caller identity in the key.
3. **Forgetting `release()`.** Survivable while the holding thread lives — dropping the handle releases the claim — but untidy: the resource lives until the last claim goes, holding its connections. Worse, a thread that *exits* still holding handles leaks those claims until process exit (no thread-exit accounting in v1): release or drop handles before a worker/loop exits. `close()` adapters exist to make that one word.
4. **Expecting globals to share.** A module-level `let pool = ...` is one pool *per loop* (chapter 1). If you wanted one pool per process, the global was never the mechanism; `getOrCreate` is.
5. **Baking tuning into the key.** `concurrency`, timeouts, retries in the key string fork one intended pool into many. Identity is address/auth/database; tuning is not identity.
6. **Non-canonical keys.** Equivalent spellings (host case, default port, explicit `/0`, conninfo ordering) fork the pool wastefully. Normalise in the package's key builder; the runtime compares bytes.
7. **Using a handle after `release()`.** Forwarded calls reject and adapters must not be touched — the object may already be destroyed. Release is the last thing a handle does.
8. **Expecting `create()` to de-duplicate.** It never does. If callers must converge, `getOrCreate` with one canonical key is the only door.

## Recap

1. `SharedResource<T>`: `T` lives once, on its owner thread; callers hold independent handles; forwarded calls execute on the owner, completions (and exceptions, as rejections) return per caller. `T` inferred from the factory; no explicit type argument.
2. `create` always builds anew; `getOrCreate(key, factory, methods?, cleanup?)` converges on one `T` per `(package, type, key)` — package/type automatic (manifest-derived), key author-written and hashed (credentials safe in the registry; still never log keys).
3. Eligibility + forwarding v1: handle types only; user-class and native Value-param methods forward, std-nominal methods do not (wrap them); bare reads, bound statics, optional calls, rest/ref params are no-go.
4. Lifecycle: first caller builds once, waiters wait; failure rejects all and retries next; release decrements (idempotent); pending ops pin; last release destroys exactly once on the owner; registry forgets; use-after-release fails; thread-exit holding leaks until process exit.
5. Adapters define worker-local verbs: `close` releases this handle; `quit` forwards a polite goodbye and does not release. Runtime owns sharing mechanics; the package owns protocol and key.
6. Keys: address/auth/database in; concurrency/timeouts out; equivalent spellings canonicalised, or the pool forks.

## Next step

The [practice subchapter](./shared-resource-practice/index.md) of this chapter works the basics end-to-end in real packages — [a custom TCP protocol client](./shared-resource-practice/custom-tcp.md), [a child-process coordinator](./shared-resource-practice/child-process-coordinator.md), and [the package-authoring pattern](./shared-resource-practice/package-authoring.md) — and the [concurrency reference page](/api-reference/standard-library/concurrency.md) is the signatures companion. Then [Choosing the right tool](./05-choosing-a-tool.md) — the decision guide across loops, workers, `parallel`, `SharedResource`, and external stores, with the connection arithmetic to run before you scale.
