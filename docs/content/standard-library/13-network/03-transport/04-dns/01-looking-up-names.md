---
title: "Looking up names"
---
## Definition

A **lookup** queries the resolution system: "name → numbers, please." CP3 offers two answer shapes:

- **`lookup(hostname)`** — the **first** address ("just connect me somewhere valid").
- **`lookupAll(hostname)`** — **every** address the book lists (deduped, resolver order), for code that wants to choose, try several, or watch all of them.

Both are `await`ed promises resolving to address *strings* in text form. Both reject with a real `Error` (`.message` names the host) when the name cannot be resolved or yields nothing usable.

## The two calls, side by side

```ts
import console from "std/console";
import { lookup, lookupAll } from "std/network";

const first = await lookup("localhost");
console.log(first);                 // e.g. "127.0.0.1" (machine-dependent)

const all = await lookupAll("localhost");
console.log(all.length > 0);        // true
for (let i = 0; i < all.length; i++) {
  console.log(all[i]);              // "127.0.0.1" and/or "::1", resolver order
}
```

That loop is verbatim the test-suite shape (which asserts families, not exact addresses, because `localhost`'s mix is machine-dependent — a good lesson: never pin one address in tests or code).

Spellings, all equivalent liftings onto the same runtime:

```ts
import { lookup, lookupAll } from "std/network";   // named imports (documented habit)
import network from "std/network";                  // default import…
network.lookup("example.com");                      // …member spelling
```

(The namespace corners route to the same resolution path. There is exactly one argument — a hostname string. Extra arguments are a compile-time arity error. There is no options object, no callback form, and no address-family filter option today.)

## What the answers look like

- **Text form addresses:** IPv4 dotted (`"93.184.216.34"`) or IPv6 compressed (`"::1"`, `"2606:4700:4700::1111"`) — strings, ready to hand to `connectTcp`, a UDP `send`, or a log line.
- **`lookup` order:** the first result of the system resolution (unspecified-address-family hints: whichever family the resolver puts first — often IPv4, sometimes IPv6-first on tuned systems). Do not assume IPv4.
- **`lookupAll` order:** resolver order, deduplicated by address text (each address once, at its first-result position). IPv4 and IPv6 entries may both appear.
- **Numeric input is fine:** `lookup("127.0.0.1")` resolves (through the same path) and answers the address — handy in tests.

## Failure shape

```ts
try {
  const addr = await lookup("does-not-exist.invalid");
} catch (e) {
  console.log("no such name: " + e);
}
```

Rejections carry a genuine `Error` object (message names the hostname). Empty results (a name that resolves to nothing usable) reject the same way. Resolution never blocks your thread: it runs on the shared event loop's resolver (the same libuv `getaddrinfo` machinery fetch uses), so a slow DNS answer pauses only the awaiting code, not the process.

## Feeding the answers downstream

- **UDP destinations:** UDP sockets take numeric literals only — `lookup` first, then `sock.send(data, port, address)`. (The DNS-then-dial dance is exactly the transport layering working as intended.)
- **Manual failover:** `lookupAll`, then dial entries in order until one connects (`connectTcp` object form per attempt). Remember the first-result convenience already does single-address failover *inside* fetch/connectTcp; hand-rolled failover is for when you need control between attempts.
- **Cache awareness:** CP3 does no DNS caching of its own — each call re-asks the resolver (the OS/libuv path may cache per platform, but program semantics should assume fresh answers). For hot loops, resolve once and reuse, accepting staleness by choice.

## What hints are used

Resolution asks with unspecified-family + stream hints (the same shape fetch uses): every family the resolver knows is fair game, in resolver order, for `lookupAll`; `lookup` takes element zero. There is intentionally no family filter, TTL, or record-type surface (no MX/TXT/CNAME queries) — this is address lookup for dialing, not a DNS client library. Reverse lookups likewise do not exist here.

## Common pitfalls

1. **Pinning `lookup("localhost")` to `"127.0.0.1"`.** First-result family is machine-dependent. Test families, not literals.
2. **Expecting options/callbacks.** One string argument, promise out. Extra arguments are compile errors.
3. **Passing hostnames to UDP `send`/`bind` expecting resolution.** Literals only — `lookup` first.
4. **Assuming `lookupAll` is sorted or grouped.** Resolver order, deduped. Iterate, do not index-trust.
5. **Treating DNS failure as a hang.** It rejects promptly with an `Error` naming the host. Catch it.

## Next step

The [WebSocket section](../../04-websocket/index.md) — upgrading connections into staying-open conversations.
