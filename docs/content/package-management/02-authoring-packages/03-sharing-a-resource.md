---
title: Sharing one resource between loops
---

A package that wraps a connection pool or a client faces a multiplication problem: a consumer running 20 loops (or 20 workers) gets 20 copies of everything your package creates at module scope — 20 pools, 20× the connections. `SharedResource` (from `std/concurrency`) removes the multiplier for the objects you designate as shareable: one underlying pool, built once on a runtime owner thread, with an independent handle per caller. This page is the package-author checklist for offering that shape; the mechanism, lifecycle, and identity rules are taught in depth in the [Concurrency chapter](/standard-library/25-concurrency/04-shared-resource.md) and specified on the [concurrency reference page](/api-reference/standard-library/concurrency.md).

## When to offer `shared: true`

Offer it when the underlying object is *meant to be one per process*: a connection pool, a client whose calls are independent request/response exchanges, a device handle. The test is whether many callers' calls can be safely serialised onto one owner thread, each completion delivered back to its own caller — request scheduling, response matching, and write serialisation then run inside your object, on that thread.

Do **not** offer it for stateful protocol shapes:

- **Pub/Sub / subscriber connections.** A subscription is server-side state owned by one consumer, and incoming messages are unsolicited — they are not per-call completions that can be returned to whichever caller forwarded a method. Sharing one subscriber between loops entangles subscription state and message delivery.
- **Stateful protocols generally** (a session with server-side cursor/transaction/subscription state): the state belongs to the caller that opened it. Give those callers independent connections.

For those shapes, expose a separate per-caller constructor (the unshared door below) and keep `shared` for the exchange-shaped object only.

## The shape: one factory, two doors

Your public API offers a `shared` option. `true` converges on one pooled object via `SharedResource.getOrCreate(key, factory, methods?, cleanup?)`; `false` (or omitting it) builds an independent object per caller via `SharedResource.create(factory, methods?, cleanup?)`. Application code never touches `SharedResource` directly — you own the factory, the key, and the adapters.

The factory runs **once, on the resource's owner thread** — never on the first caller's thread — so anything it opens is born there. Two legitimate factory shapes:

- **Synchronous** (`() => new RedisPool(url, concurrency)`): pool creation itself does no awaiting; connections establish lazily inside the pool.
- **Async** (`async () => { const s = await connect(...); return new LineConnection(s); }`): use it when creation must await (a connect handshake) before the object is usable; its `await`s run on the owner thread's loop.

`T` is inferred from the factory's return type (no explicit type argument), and it must be a handle type — your own wrapper class is the usual case. Note the v1 forwarding boundary: only your class's methods (and native-binding methods) forward to the owner thread; a std object's own methods (a bare socket's) do not, so wrap std objects in your class, as the skeleton below does implicitly by owning the pool.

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
    // Protocol: send PING on an owned connection, await its reply.
    return "PONG";
  }

  async disconnect(): Promise<undefined> {
    // Protocol: polite shutdown of the owned connections.
    return undefined;
  }
}

function redisKey(url: string): string {
  // Canonical key (below): address + auth + database, spellings normalised.
  return url;
}

// Deliberately not `async`: the wrapper returns the SharedResource promise directly.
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

## The key is your responsibility

Sharing is decided by `(package, type, key)`. Package (name@version, from your manifest) and type are compiler-derived; the key string is the only part you write — and the only part that can be wrong.

- **Include** everything that makes the object the same object: address/host, credentials/auth identity, database/tenant selection. Two callers naming different databases must produce different keys.
- **Exclude** tuning that does not change identity: `concurrency`, timeouts, retries. Baking `concurrency: 16` into the key forks one intended pool into many — the exact fan-out sharing exists to prevent. (The first-created resource is the shared one; a later caller's different tuning knob is not a second object.)
- **Canonicalise equivalent spellings** in your key builder: host case, default port written or omitted, an explicit `/0` database vs none, conninfo parameter order. The runtime compares keys byte-for-byte after hashing; it cannot know two spellings mean the same endpoint.
- **Credentials:** the runtime hashes the identity and retains only the digest, so a password or token in the key is never retained in plaintext by the registry — but still never log key strings yourself.

## Owner cleanup

If the resource needs explicit shutdown, pass a cleanup callback after the methods object. It receives the underlying object, on the owner thread, after all handles and operations have finished. Asynchronous cleanup settles before disposal. Handle `close()` can remain a release-only adapter. See [Release and owner cleanup](/standard-library/25-concurrency/shared-resource-practice/finalizing.md).

## Adapters: `close`, `quit`, and your handle's vocabulary

The `methods` object defines worker-local verbs on each handle; each adapter receives the handle as its first argument (parameters after the first must be annotated) and runs on the caller's side, forwarding to the underlying object and/or calling `release()`.

- **`close: (resource) => resource.release()`** — "I am done with *my* handle." The shared object survives until the last holder releases; other loops are unaffected.
- **`quit: (resource) => resource.disconnect()` → forward the goodbye** (for example a protocol `QUIT`) — a polite protocol goodbye on the underlying object. `quit` does **not** release the caller's handle: lifetime still belongs to the reference count, so applications still `close()` afterwards. Offer `quit` on a shared handle only when the goodbye is safe for every holder — a goodbye that shuts the object down would kill the pool for all of them. If your package's `quit` means only "release this handle", that is the `close` adapter under another name; name it honestly.
- **Use after release is an error.** Forwarded calls on a released handle fail rather than touching a possibly-destroyed object. Release is the last thing a handle does; document that order in your API.

## Test it the generic way

Sharing is runtime machinery, so prove it with a harness that knows nothing about Redis/PostgreSQL specifics — a tiny same-socket protocol package over raw TCP ([transport TCP](/standard-library/13-network/03-transport/01-tcp/01-tcp-client.md)) exercises exactly the same path, and is the genericity proof for the pattern. Point it at a local counting server (a `std/network` listener that counts accepted connections) and assert:

1. Two concurrent `createClient(...)` calls with `shared: true` and the same endpoint → **one** accepted connection (the factory ran once; concurrent callers waited rather than racing).
2. A different endpoint (or database) → a **second** connection (keys that differ do not merge).
3. `close()` on one handle → the other handle still completes calls (its claim is independent).
4. Last `close()` → the object is destroyed; a later `createClient` for the same endpoint connects **again** (the registry forgets; failure/creation is never cached).

If all four hold for the TCP double, they hold for your pool: the runtime owns once-creation, waiting, and exactly-once destruction; your package owns the protocol and the key.

## Further reading

- [SharedResource in depth](/standard-library/25-concurrency/04-shared-resource.md) — lifecycle table, identity/collisions, responsibilities split, and pitfalls (including sharing a raw client across threads by hand)
- [Concurrency reference](/api-reference/standard-library/concurrency.md) — signatures, the v1 shareable-type and forwarding boundaries, adapter typing rules
- [Choosing the right tool](/standard-library/25-concurrency/05-choosing-a-tool.md) — the connection arithmetic (`workers × per-worker pools`) that motivates `shared: true`
