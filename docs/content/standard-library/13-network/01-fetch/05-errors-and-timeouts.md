---
title: "Errors and timeouts"
---
## Definition

A fetch communicates with remote computers, which may be unavailable, slow, or return errors. There are two distinct failure modes, and they require different handling:

1. **The request fails** — no response arrives (host name unresolvable, connection refused, deadline exceeded, certificate untrusted, operation cancelled). The fetch promise **rejects**; the error is delivered to `try`/`catch` or `.catch(...)`.
2. **The response carries an error status** — the server answered "404" or "500". This is **not** a fetch failure. The promise resolves normally; the program branches on `response.ok`.

Confusing request failures with error status responses is a frequent source of defects in network client code. Keeping them separate reduces the remainder of error handling to established mechanics.

## Structure of a fetch with error handling

```ts
import console from "std/console";
import { fetch } from "std/network";

try {
  const response = await fetch("https://example.com/", { timeout: 5000 });
  if (!response.ok) {
    console.log("answered, but with failure status: " + response.status);
  } else {
    console.log(await response.text());
  }
} catch (e) {
  console.log("the trip itself failed: " + e);
}
```

Read the three exits:

- **Happy exit:** status 2xx; read the body.
- **Sad-answer exit:** the `if` catches it; your program decides what a 404 *means* (show a friendly page, try a mirror, give up gracefully). Fetch does not decide for you.
- **Failed-request exit:** the `catch` catches it; the error's message names the failure style (`std/network: request timed out after 5000 ms`, a DNS failure naming the host, connection refused, a TLS `[CODE] message`, ...).

Note where the readers live: inside the `try`. A body that dies mid-download (dropped connection, corrupt zip) rejects the *reader*, and a loosely-placed `await response.text()` outside the `try` turns a handled failure into an unhandled one. Also `json<T>()` shape failures land here — same `catch`, one discipline.

## Rejection conditions

The fetch/export promise rejects when:

1. **The URL is unusable** — not `http://`/`https://` (for example a bare `example.com` with no scheme), or malformed.
2. **DNS fails** — the host name cannot be translated to an address. The error message names the host.
3. **The connection fails** — refused (door closed, nothing listening), reset, or unreachable host.
4. **The deadline passes** — `timeout` elapsed: `std/network: request timed out after N ms`. For `https`, the handshake shares this same budget.
5. **You aborted it** — via signal (below): `AbortError: <reason>` (or `AbortError: aborted` when no reason was given).
6. **TLS verification fails** — the certificate chain or name does not check out. The message carries the machine code, like `[CERT_UNTRUSTED] ...`; a handshake that never completes reports `[ERR_TLS_HANDSHAKE_TIMEOUT] ...`. See the [TLS pages](../03-transport/03-tls/index.md).
7. **Protocol garbage** — the peer's answer is not a well-formed response head (`std/network: malformed response head`), or the head exceeds the size guard (`response head too large`), or the connection closes before any head arrives.
8. **Redirect abuse** — mode `"error"` met a redirect, or the chain exceeded 20 hops (`too many redirects`).
9. **Misuse caught early** — a streaming body without `duplex: "half"` rejects before any traffic (page 2).

What does **not** reject: any HTTP status at all (404/500 resolve fine), an unparseable body (that is the *reader's* rejection, later), and an empty body.

## Deadlines: `timeout` and the zero trap

`timeout` is in milliseconds. The trap is the default: **`timeout: 0` means no deadline at all.** A fetch to a host that accepts the connection and then says nothing will wait as long as the operating system allows — and while it waits, your program stays alive (correctly: there is pending work). In a server or a long-running tool that is fine; in a script that should end, it looks exactly like a hang.

Rule of thumb: every fetch that is not *supposed* to wait indefinitely gets a `timeout`. Five seconds for interactive calls, thirty for batch sync, and always a number when the answer feeds a human waiting at a terminal.

## Cancelling from elsewhere: AbortSignal and AbortController

Sometimes the deadline is not "N milliseconds from now" but "when *that* happens" — the user pressed a key, a sibling request failed, a shutdown began. That is what signals are for.

**The three plain words:**

- An **AbortController** is the button. You make one, keep it, and press it.
- Its **signal** (`controller.signal`) is the wire from the button to any fetch carrying it. Many fetches can share one signal; pressing the button cancels them all.
- **Abort** means "stop, whatever you are doing." Pressing it fires every listener exactly once, and any in-flight fetch on that signal settles as a rejection: `AbortError: <reason>`.

```ts
import console from "std/console";
import { AbortController, fetch } from "std/network";

const controller = new AbortController();
console.log(controller.signal.aborted); // false

controller.signal.addEventListener("abort", () => {
  console.log("cancelled!");
});

controller.abort("stop"); // press the button, with a reason
console.log(controller.signal.aborted); // true
console.log(controller.signal.reason);  // "stop"
```

And carrying it into a fetch:

```ts
const controller = new AbortController();
try {
  const response = await fetch(url, { signal: controller.signal });
  console.log(await response.text());
} catch (e) {
  console.log("cancelled or failed: " + e);
}
// …later, from anywhere:
controller.abort("user gave up");
```

Details that matter:

- **Already-aborted at call time:** fetch rejects *before any traffic* with the `AbortError` message (the reason, if any, rides along). Cheap and safe: check-then-send is built in.
- **Abort during the request:** the fetch rejects with `AbortError: ...`; the connection is torn down.
- **Abort after the head, during the body:** the already-resolved fetch stays resolved (you hold a response object); the *body* fails. Buffered readers reject; a streaming `response.body` gets its `"error"` event after the pieces already delivered. This split is the two-promises idea from the [section index](./index.md) again: head delivered, body doomed.
- `signal.aborted` is a live boolean; `signal.reason` is the string you aborted with (empty when none). `signal.throwIfAborted()` throws `AbortError: ...` when aborted and does nothing otherwise — handy as a checkpoint inside long loops of sequential fetches.
- `signal.addEventListener("abort", cb)` registers a one-time bell: it fires once, synchronously, when the abort lands — or never, if the signal was *already* aborted when you registered (the bell already rang; check `aborted` yourself).

## Time as a signal: `AbortSignal.timeout(ms)` and `.any([...])`

Two factory spellings build signals without a controller:

```ts
import { AbortSignal, fetch } from "std/network";

// A signal that aborts itself after 2 seconds:
const deadline = AbortSignal.timeout(2000);

// Pass it like any other signal:
const response = await fetch(url, { signal: deadline });
```

`AbortSignal.timeout(ms)` is a self-pressing button: the signal flips to aborted once the deadline passes (checked lazily — when anything asks, it notices — and listeners fire exactly once at that moment). Fetch honors it by shrinking its own effective timeout to the signal's remaining time. If you pass *both* `timeout: N` and a timeout signal, the **earlier** deadline wins; you never need both, but they compose safely.

`AbortSignal.any([a, b, c])` bundles signals: the combination aborts the moment *any* ingredient aborts, carrying that ingredient's reason. The classic use is "2-second cap *or* user cancel, whichever comes first":

```ts
const controller = new AbortController();
const combined = AbortSignal.any([
  AbortSignal.timeout(2000),
  controller.signal,
]);
const response = await fetch(url, { signal: combined });
```

## Timeout versus abort (which spelling when)

Both end requests. Choose by *who owns the decision*:

- **`timeout: N`** — the decision is a duration. Simple, self-contained, no objects to keep alive. Use for the 95% case.
- **`AbortSignal.timeout(ms)`** — same decision, but you want it *as a signal* so other machinery (a `Request`, a retry loop, `.any`) can share it.
- **`AbortController`** — the decision lives elsewhere in the program (a UI button, a shutdown path, a `Promise.race` loser). The controller is the handle that reaches across.
- **`AbortSignal.any([...])`** — several decision-makers, one wire.

One composition footgun: a timeout signal's clock starts when you *create* it, not when the fetch starts. Creating the signal early and fetching late silently eats your budget. Create it just before use.

## Lazy evaluation of timeout signals

A timeout signal has no timer thread of its own. `aborted` computes against a stored deadline when asked, and the first asker after the deadline flips the state and fires listeners once. Cheap, no wakeups — but it means a signal nobody asks about never *visibly* fires until something checks. Fetch checks on its own schedule (its transport timer uses the remaining time directly), so fetches are safe; a bare `console.log(signal.aborted)` in a loop is the thing that notices. This is also why `timeoutRemainingMs` plumbing exists inside fetch: the transport converts "signal deadline" into "connection deadline" at request start.

## Common pitfalls

1. **Expecting 404 to throw.** It resolves. Branch on `ok`.
2. **No `timeout` on a fetch that must finish.** Default zero is forever. Programs that "hang" are usually this.
3. **Readers outside the `try`.** Mid-body failures reject readers. Keep the whole exchange in one `try`.
4. **Creating `AbortSignal.timeout` long before fetching.** The clock started at creation.
5. **Listening for `"abort"` on an already-aborted signal and waiting forever.** The event will not re-fire; check `.aborted`.
6. **Treating `AbortError` as a mysterious crash.** It is your own button, pressed. Log the reason; usually expected.

## Next step

The fetch section is complete. Continue to the [server section](../02-server/index.md) — the other side of the desk, where *you* wait by the door.
