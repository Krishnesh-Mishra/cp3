---
title: "Offering shared: true in your package"
---
## Definition

Application code should never touch `SharedResource` directly. Your package is the author of the factory, the canonical key, and the adapters; the application merely picks a door:

```ts
const client = await createClient("redis://127.0.0.1:6379/0", { concurrency: 16, shared: true });
const reply = await client.ping();  // forwarded T method, completed on this loop
await client.quit();                // package adapter: polite protocol goodbye
client.close();                     // this handle's release() — other holders unaffected
```

This page is the authoring checklist behind that snippet: when sharing is safe for your native resource, how to build the key/factory/adapters, and the tests and publishing gates that prove the sharing is real. The basics it builds on are in [SharedResource in depth](../04-shared-resource.md); the full contract is the [concurrency reference page](../../../api-reference/standard-library/concurrency.md), and the protocol internals are the previous two pages ([custom TCP](./custom-tcp.md), [child-process coordinator](./child-process-coordinator.md)).

## Step 0: the shareability decision (before any code)

`shared: true` is a promise: *many loops, one underlying object, correct for everyone.* Not every native resource can keep that promise. Run every row; a single "no" on a row that matters for your resource means shared mode is either rejected or reshaped (separate type, checkout model) — see the right-hand column.

| Question | Yes → sharing viable | No → reshape |
| --- | --- | --- |
| Is the resource **pool-shaped** — many independent operations multiplexed under your scheduling, with no per-caller session state? | A pool head scheduling connections/concurrency slots is exactly the shareable shape. | Session-shaped resources (below) need a different model. |
| Does any operation carry **connection-bound state**: an open transaction, a Pub/Sub subscription, a prepared-session cursor, a selected database on a raw connection, auth state established once per connection? | Keep that state *inside* per-connection state owned by the pool head, invisible to callers. | **Reject shared for that API, or split the type.** A shared transaction handle is a correctness hole: two loops' writes interleave inside one transaction. Subscriptions are the classic case — a `Subscriber` is a *different type* (`RedisPool` vs `RedisSubscriber` have different type identities, hence different registry entries even under one key string): expose `createSubscriber(...)` as its own factory/type, never as a mode of the shared pool. Transactions: expose checkout (`acquire()` a dedicated client from the pool), never a shared tx handle. |
| Can **every** public operation be scheduled and matched by your protocol code on one thread? | Owner-thread serialisation + your FIFO/token matching covers it. | Operations needing truly concurrent unsynchronised access to one connection belong on separate connections (a pool), not on a braver shared object. |
| Is the resource **scarce or multiplication-priced** (server connection caps, per-process seats)? | Sharing earns its complexity; document the arithmetic. | If per-loop instances are cheap and isolation is valuable, default to unshared and let `shared` be opt-in — or don't offer it. |
| Can the object be **destroyed exactly once** at last release, with a real goodbye (`disconnect`) for `quit`? | Lifecycle maps cleanly onto refcount + adapter verbs. | If your resource cannot be shut down politely or idempotently, `quit` semantics become a lie; reconsider. |

Default posture: **`shared` defaults to off** (independent instance per caller). Sharing is an explicit application choice with process-wide consequences; a package that defaults into it will surprise exactly the users who needed isolation.

## The canonical key

Identity is `(package, type, key)`. Package (`name@version` of the nearest `config/package.json`) and type (the factory result type's stable spelling) are compiler-derived — including the pleasant consequences that two different packages, or a pool and a subscriber in the same package, never collide even under equal key strings, and that a version bump never adopts a stale resource. **You write only `key`.** The runtime hashes the triple (SHA-256, length-prefixed) and retains only the digest: credentials may ride in the key without the registry keeping plaintext — but *you* must still never log key strings or URLs ever.

| Component | In the key? | Rule |
| --- | --- | --- |
| Address (host, port, socket path) | ✅ | Canonicalised (below) |
| Auth identity (user, credential identity, TLS identity that selects a distinct server/tenant) | ✅ | Identity, not tuning. Hashing makes carrying secrets in the key safe from the registry; your logs are still your problem |
| Database / tenant / namespace selection | ✅ | Different database = different object; never merge tenants |
| Protocol-shaping choices that make a *different object* (pool vs subscriber → different **type**, not key) | via `T` | Use distinct types for distinct roles; identity separates them for free |
| `concurrency`, pool size | ❌ | Tuning. First-created resource wins; a second caller's value does not fork it |
| Timeouts, retry counts, queue bounds | ❌ | Tuning, same reason |
| Per-caller callbacks, loggers, instrumentation hooks | ❌ | Worker-local concerns; they cannot be part of a shared identity (and must not be captured into the factory — next section) |

**Canonicalisation is your job; the runtime compares bytes.** Equivalent spellings of one endpoint must collapse in your key builder, or the pool forks wastefully (never dangerously — exact comparison means strangers never merge, only duplicates appear):

- Host case: `redis://REDIS.example` ≡ `redis://redis.example` → lowercase the host.
- Default port written or omitted: `redis://127.0.0.1:6379/0` ≡ `redis://127.0.0.1/0` → always spell the effective port.
- Explicit default database: `.../0` ≡ no database → always spell the effective selection.
- Conninfo/URL parameter order and tolerated defaults spelled out vs omitted → parse once, emit sorted canonical fields.

Rule of thumb for key review: *two keys are equal iff the underlying object must be the same object.* If you cannot state the equivalence in one sentence, the builder is not finished.

**First-wins policy, stated plainly:** concurrent and later callers for one identity share the **first** successfully created resource. Callers who pass different tuning (`concurrency: 16` vs `4`) get the same pool — document this in your README, because it surprises exactly once per user. If a caller truly needs different tuning, they need `shared: false` (independent instance) — that is what the door is for.

### A worked canonical key builder

The builder's job is equivalence collapse: parse the endpoint once into fields, normalise each field, re-emit one string. Operating on already-parsed fields keeps the sketch honest about what is yours (the normalisation policy) versus the parser's (field extraction, which your package owns separately):

```ts
function canonicalKey(host: string, port: f64, database: string): string {
  const h = host.toLowerCase();
  const p = port === 0 ? 6379 : port;            // explicit effective port, always
  const db = database === "" ? "0" : database;   // explicit effective database, always
  return "redis://" + h + ":" + `${p}` + "/" + db;
}

canonicalKey("REDIS.example", 0, "");        // "redis://redis.example:6379/0"
canonicalKey("redis.example", 6379, "0");    // "redis://redis.example:6379/0" — same pool
```

Every default your protocol has (port, database, TLS-on/off where it changes identity) gets exactly this treatment: one effective-value spelling, applied to every caller, before the string ever reaches `getOrCreate`. Auth identity joins the same string by the same rule (the user/credential identity, never logged).

### The PostgreSQL-shaped wrapper

Same door, pool parameters instead of a concurrency count. Identity is the parsed conninfo's destination fields (host, port, user, database); `poolMax` is tuning and stays out of the key (first-wins). The subscriber/transaction reshape from Step 0 applies unchanged: a dedicated-connection API is a separate type or a checkout from the pool, never a mode of the shared handle.

```ts
export function createClient(conninfo: string, options: { poolMax: f64; shared: bool }) {
  const factory = () => new PgPool(conninfo, options.poolMax);
  if (options.shared) {
    return SharedResource.getOrCreate(pgKey(conninfo), factory, {
      close: (resource) => resource.release(),
      quit: (resource) => resource.disconnect(),
    }, async (resource: PgPool): Promise<undefined> => { await resource.disconnect(); return undefined; });
  }
  return SharedResource.create(factory, {
    close: (resource) => resource.release(),
    quit: (resource) => resource.disconnect(),
  }, async (resource: PgPool): Promise<undefined> => { await resource.disconnect(); return undefined; });
}
```

## Factory design

The factory is a nullary arrow (or named function) returning `T` or `Promise<T>`; `T` is inferred — **no explicit type argument anywhere**, and adapters are arrow-form functions only. The factory runs once, on the owner thread.

```ts
import { SharedResource } from "std/concurrency";

class RedisPool {
  url: string;
  size: f64;
  constructor(url: string, size: f64) { this.url = url; this.size = size; }
  async ping(): Promise<string> { return "PONG"; }
  async disconnect(): Promise<undefined> { return undefined; }
}

function redisKey(url: string): string {
  // Canonical key: address + auth + database, equivalent spellings
  // normalised. Concurrency/timeouts stay out (tuning, first-wins).
  return url;
}

// Deliberately not async: the wrapper returns the SharedResource promise directly.
export function createClient(url: string, options: { concurrency: f64; shared: bool }) {
  const factory = () => new RedisPool(url, options.concurrency);
  if (options.shared) {
    return SharedResource.getOrCreate(redisKey(url), factory, {
      close: (resource) => resource.release(),
      quit: (resource) => resource.disconnect(),
    }, async (resource: RedisPool): Promise<undefined> => { await resource.disconnect(); return undefined; });
  }
  return SharedResource.create(factory, {
    close: (resource) => resource.release(),
    quit: (resource) => resource.disconnect(),
  }, async (resource: RedisPool): Promise<undefined> => { await resource.disconnect(); return undefined; });
}
```

(the PostgreSQL shape is the same door with pool parameters instead of a concurrency count: `createClient(conninfo, { poolMax, shared })`, canonical key from the parsed conninfo — host/port/user/database in, `poolMax` out.)

Four factory rules, each learned from a real failure family:

1. **Capture only primitives into the factory.** URLs, hostnames, counts, strings, numbers — plain configuration. Never capture a live client/socket/callback/cache from the first caller: the factory runs on the owner thread, once, for everyone, and captured loop-state is read on the wrong thread then frozen in. If your factory needs a logger or a listener, that is a per-handle (adapter) concern, not factory state.
2. **Choose sync vs async by readiness honesty** (see the TCP page's table). Sync when construction cannot fail asynchronously or when later failure has a designed path inside `T`. Async when "created" must mean "handshake/login/ready proven" — the factory's awaits run on the owner loop, failure rejects all waiters, and the next call retries. Do not ship an async-looking wrapper around a sync factory that defers all failure to first use.
3. **Build the whole object inside the factory.** Sockets opened, child spawned, listeners registered — all inside, on the owner thread, so affinity is right by construction. A factory that returns a half-built shell whose constructor the *caller* must finish has given up the owner-thread guarantee.
4. **`create` and `getOrCreate` share everything except identity.** Same factory, same adapters; `shared: true` picks `getOrCreate(canonicalKey, ...)`, `false` picks `create(...)`. Keep the two branches visibly identical except that choice — divergent adapter sets between modes are a bug farm.

## Wrapper and adapters: verbs with exact semantics

Adapters are worker-local handle methods. Each receives the handle first; later parameters must be annotated (their types become the handle method's parameter types); no rest parameters, no computed keys, no spread. An adapter **wins** over `release` and over `T`'s own methods — name one `release` and you have replaced the built-in, so choose names deliberately.

| Verb | Canonical definition | Exact semantics (document yours this precisely) |
| --- | --- | --- |
| `close` | `(resource) => resource.release()` | **Release-only:** drops *this* handle's claim. Other holders unaffected; `T` dies only at the last release (and no pending op). Idempotent — calling twice, or `release()` after `close()`, is a safe no-op. |
| `quit` | `(resource) => resource.disconnect()` (package-defined forwarded goodbye) | **Pool-wide goodbye, not a release:** performs the protocol shutdown on `T` for *every* holder, and leaves lifetime to the refcount. After `await client.quit()`, the handle still exists and must still be `close()`d; it is not a per-handle verb. Offer it only when the goodbye is safe for all holders — on a truly shared pool, most packages should either omit `quit` or document it as an operator stop. |
| Custom verbs | `(resource, ...args) => ...` composing forwarded calls and/or `release()` | State in your README, per verb, which side it runs on (worker-local vs forwarded-to-owner) and whether it releases, shuts down, or neither. |

Adapter typing rules, collected (each is a compile-time check, not a convention):

- Inline arrow adapters: the first parameter (the handle) is contextually `SharedResource<T>` — leave it unannotated. An annotation must accept that type.
- Every parameter **after** the first must be annotated; its type becomes the handle method's parameter type. The checker cannot name an unannotated type.
- No rest parameters, no computed keys, no spread in the `methods` object; every entry must be a function taking the handle first.
- A binding-held adapters object (rather than an inline literal) gets no contextual handle type: annotate each adapter's first parameter `SharedResource<T>` explicitly.
- Adapters win over `release` and over `T` methods of the same name. This is a feature for verb design (`close`, `quit`) and a hazard for accidental shadowing — grep your adapter names against `T`'s method list before shipping.

Two semantic traps to design out:

- **Release-only `quit` confusion.** Some ecosystems' `quit()` means "disconnect my client". On a shared handle that reading is pool-wide destruction theatre. If your package's `quit` really is per-handle, define it as exactly `close` (release-only) and say so in those words; if it forwards a protocol `QUIT`/`disconnect`, say "pool-wide, does not release your handle" in those words. Ambiguity here is discovered in production.
- **Use-after-release.** Forwarded calls on a released handle reject; adapters on a released handle are likewise errors. `release()` is the last thing a handle does — sequence your documented patterns (`quit()` → `close()`, never `close()` → anything) and make your tests assert the rejection, because application code *will* get it wrong eventually and a legible rejection is the kindest failure.

A handle carrying adapters has a distinct type (`SharedResource<T, Adapters>` in the type model). **Let inference carry it**: annotating a variable or a wrapper return as bare `SharedResource<T>` drops the adapters from the type and does not type-check — and a wrapper whose returned handle loses its member typing at the application call site is a package whose examples do not compile (see Publishing below). Verify the *application-side* spelling, not just your package's insides.

## Events on wrappers: worker-local, always

If your package exposes events (`on("message", ...)`, subscribe-style APIs), the rule is absolute: **events on a shared handle are worker-local subscriptions.** Loop A's listener must never fire on loop B, never be invoked by loop B's code, and never be registered by the factory (owner thread) into shared state that assumes one loop.

Design consequences:

- The owner-side source (socket data, broker push, child stdout) is fanned out by *your* pool-head code to per-handle listener lists. Those lists live in adapter closures / per-handle wrapper state on each caller's loop — not in `T`, and not in the factory.
- Ordering and delivery are per-handle best-effort by policy you document (drop for slow listeners? queue per handle with bounds?).
- Push-shaped protocols (Pub/Sub) are connection-bound state (Step 0): the honest shape is a **separate type** (`Subscriber`) with its own identity, its own factory, and its own lifecycle — typically `shared: false`-only or a dedicated shared subscriber whose fan-out you own end-to-end. Do not bolt subscriptions onto the shared command pool and hope.

## Testing checklist (all of it, before sharing ships)

| # | Test | Asserts |
| --- | --- | --- |
| 1 | **Factory-once, server-side counts** | Server-side connection count (e.g. `CLIENT LIST`/`INFO clients`, `pg_stat_activity`, or a loopback peer counter) equals **one pool**, however many loops called with `shared: true` — and equals it immediately, including under simultaneous first calls (no duplicate-connect race) |
| 2 | **20-worker matching hammer** | W workers × many concurrent ops, each embedding a unique token; every caller receives **its own** result. Catches FIFO drift, token reuse, completion misrouting — the bugs that only appear under real concurrency and chunk coalescing |
| 3 | **Terminate mid-request** | A worker terminated with ops in flight: survivors unaffected and correctly matched; the dead worker's late completion is dropped, never misdelivered; the shared object survives while any handle lives |
| 4 | **Failure then retry** | Server down at first creation: all concurrent waiters reject, nothing retained. Server up, next call: succeeds fresh. Failure is never cached — prove your factory fails *through* the runtime contract, not around it |
| 5 | **Different-key independence** | Different address/auth/database → different pools (server counts), independent lifecycles; same key string in another package or for another type (pool vs subscriber) → no collision |
| 6 | **Release accounting** | One handle released early → object survives. Last release → destroyed exactly once (server sees disconnect). Double-release/`close()`+`release()` → no-op. Use-after-release → legible rejection |
| 7 | **`quit` semantics** | `quit()` performs the goodbye and does **not** release (handle still closes cleanly after); `close()` releases and does **not** say goodbye. Assert both directions |
| 8 | **Key canonicalisation** | Equivalent spellings (host case, default port, explicit `/0`, conninfo ordering) → one pool (count stays 1). Different tuning (`concurrency`) → still one pool (first-wins) |
| 9 | **Worker-local events** | A listener registered on loop A's handle never fires from loop B's activity; unsubscribing/`close()` stops local delivery |

Run the hammer at a scale that hurts a little (workers × ops where a naive per-loop implementation would visibly multiply connections, and where chunk splits/coalescing actually occur). A green two-loop smoke test proves the happy path and nothing about sharing.

## Publishing checklist

- [ ] **Docs examples compile — from the application side.** Every README/docs snippet must be extracted and `cp3c check`ed as an application would write it (`await createClient(...)`, then the documented calls on the result), not merely type-checked inside your package. A handle type that collapses at the wrapper boundary, an adapter annotation that drops verbs, or a bare-`SharedResource<T>` annotation will pass your internal build and fail every consumer. Test the door, not the hallway.
- [ ] **`shared` default and first-wins documented**, with the connection arithmetic (`W × per-worker` unshared vs 1 pool shared) and the tuning-out-of-key rule stated in the README.
- [ ] **Verb table published** (`close`/`quit`/custom): worker-local vs forwarded, release vs shutdown vs neither, pool-wide warnings where they belong.
- [ ] **Key contents published**: exactly what identity includes (address/auth/database) and excludes (tuning), plus canonicalisation behaviour for equivalent spellings.
- [ ] **Failure behaviour published**: factory failure rejects all waiters and retries next call; use-after-release rejects; thread-exit-still-holding leaks claims until process exit (release/`close()` before exit) — this v1 limitation belongs in your README verbatim, because your users own loops and workers.
- [ ] **Events policy published** if you expose events: worker-local subscriptions, fan-out/drop policy, bounds.
- [ ] **Versioning understood**: package identity includes `name@version`; a version bump is a new identity (fresh resource, old one dies with its last release). Note it in upgrade docs so nobody expects continuity across versions.
- [ ] **No credential logging**: keys and URLs never logged by the package (hashing protects the registry, not your logs); error messages carry connection-reason text, not secrets.
- [ ] **Examples use the landed spelling only**: arrow adapters, no explicit type arguments on `SharedResource.*`, `handle.release()` (or your `close` adapter) as the release path, direct `SharedResource.create/getOrCreate` calls (bound statics are not supported in v1).

## Common pitfalls

1. **Sharing a session-shaped API.** Transactions, subscriptions, and per-connection session state on a shared handle interleave other loops' work into yours. Separate type or checkout model — or no `shared`.
2. **Tuning in the key.** Forks the pool per `concurrency`/timeout value; the fan-out sharing exists to prevent, now with extra steps.
3. **Non-canonical keys.** Equivalent spellings fork pools wastefully. Normalise in the key builder; the runtime compares bytes.
4. **Capturing caller state in the factory.** Frozen, wrong-thread, served to everyone. Primitives in, live objects built inside.
5. **`quit` that secretly releases (or vice versa).** Define each verb's semantics in one sentence, implement exactly that, test both directions.
6. **Annotating the handle as bare `SharedResource<T>`.** Adapters vanish from the type. Let inference carry it; verify from the application side.
7. **Events registered in the factory / shared across loops.** Events are worker-local subscriptions on the handle; fan-out is your pool-head code's documented job.
8. **Assuming release destroys eagerly.** Refcount + pending-op pins decide; the last release destroys once, on the owner. Tests must assert server-observable disconnect, not handle-local impressions — and remember the thread-exit-still-holding leak (release before exit).
9. **Docs that were never compiled.** The publishing gate exists because examples are the API most users actually read. Extract, check, run where behaviour is claimed.

## Recap

1. Share only pool-shaped resources; connection-bound state (transactions, subscriptions) gets a separate type or a checkout model, never a shared handle.
2. Key = address/auth/database, canonicalised; tuning out; first-wins stated. Package/type identity is free and prevents collisions.
3. Factory captures primitives only, builds everything on the owner thread, and chooses sync vs async by readiness honesty. `close` = release this handle; `quit` = pool-wide goodbye that does not release — documented and tested as such.
4. Events are worker-local. Tests: factory-once server counts, 20-worker token hammer, terminate-mid-request, failure-then-retry, different-key independence, release accounting. Publishing: application-side examples compile, verb/key/failure semantics in the README, no credential logging.

## Next step

Back to the [basics](../04-shared-resource.md) for the mechanism contract, or the [concurrency reference page](../../../api-reference/standard-library/concurrency.md) for signatures in lookup form. The practice pages for the protocol inside `T` are [custom TCP](./custom-tcp.md) and the [child-process coordinator](./child-process-coordinator.md).
