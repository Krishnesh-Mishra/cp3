---
title: "pollUntilDone: drive a socket operation to completion"
---

Use `io.pollUntilDone` when a native library provides an existing socket descriptor and an operation you can advance without blocking. The library owns the socket and protocol. CP3 waits for readiness between steps, and your code takes the next step each time the socket is ready. This page is the complete reference: both syntaxes, every option, custom status mapping, timeouts, signals, lifecycle callbacks, a manual-loop alternative, and worked examples.

`pollUntilDone` has two forms:

- **Legacy two-argument form** — `io.pollUntilDone(getSocket, checkProgress)`. Your step function returns the already-translated `POLL_*` constants. This form is unchanged from earlier versions.
- **Object form** — `io.pollUntilDone({ socket, poll, status?, timeout?, signal?, ... })`. Your step function returns the library's raw status codes, and the `status` option maps them to reading, writing, done, or failed.

Both forms drive the same loop. Read the legacy section if you are maintaining existing code; read the object-form sections for new code.

## The loop in one paragraph

A connection takes network round trips. The native library takes a step, reports that it needs to read or write, and returns quickly. At that point `pollUntilDone` waits for the socket the library names. Readiness means the next step can try to make progress, even if a full reply has not arrived yet. The loop repeats — ask for the current socket, wait, take a step — until a step reports done (the promise resolves) or failed (the promise rejects). Each individual wait suspends only the awaiting function; timers and other async work keep running.

Three facts from the original socket-readiness page still govern everything below:

- **The descriptor is re-asked every iteration.** Connecting can replace the socket between steps, so the loop fetches the current descriptor each time instead of remembering the first one.
- **Keep the native object alive while the operation is pending.** The connection or handle must stay reachable until the loop settles and the library's rules allow releasing it.
- **Readiness means "try a step", not "the whole reply arrived".** A readable socket may yield part of a reply; the library's next step says whether it needs more.

## Exit codes

Both forms classify each step result into one of four states. The legacy constants are:

| Step result | Value | What happens |
| --- | --- | --- |
| `io.POLL_READING` | `1` | Fetch the current descriptor, wait for readable, and take another step. |
| `io.POLL_WRITING` | `2` | Fetch the current descriptor, wait for writable, and take another step. |
| `io.POLL_DONE` | `0` | Resolve the operation. |
| `io.POLL_FAILED` | `-1` | Reject the operation. |

In the legacy form, your `checkProgress` function returns one of these constants — translate the library's raw status inside your wrapper before returning. In the object form, your `poll` function returns the library's raw code and the `status` option performs the classification (see [Custom status mapping](#custom-status-mapping)). The defaults are chosen so that a library already reporting `1`/`2`/`0`/`-1` works with no `status` option at all.

A result that matches no state rejects the operation, as does a result that matches two states at once. The descriptor waits themselves can also reject — on polling errors, invalid descriptors, hangup, or closure while waiting (see [Error messages](#error-messages)).

## Legacy form: pollUntilDone(getSocket, checkProgress)

```ts
import io from "std/io";

async function finishConnection(
  currentSocket: () => f64,
  advance: () => f64
): Promise<void> {
  await io.pollUntilDone(currentSocket, advance);
}

// Call it with the functions supplied by your package, for example:
await finishConnection(() => client.socket(), () => client.connectStep());
```

In this example `connectStep()` already translates the library's status into the `POLL_*` constants. Keep the connection alive while the operation is pending, and fetch the descriptor when asked because connecting can replace the socket between steps.

The legacy form takes no timeout, signal, or callbacks. If you need any of those, use the object form below; `await` plus a raced timeout promise is not equivalent (see [Timeouts, signals, and the race distinction](#timeouts-signals-and-the-race-distinction)).

### Which form should you use?

|  | Legacy two-argument | Object form |
| --- | --- | --- |
| Step returns | Already-translated `POLL_*` constants (`1`/`2`/`0`/`-1`) | The library's raw status codes |
| Classification lives in | Your wrapper's step function | The `status` option at the call site |
| `timeout` / `signal` | Not available | Available |
| Lifecycle callbacks | Not available | Available |
| Existing code | Keep as-is | Adopt when you need the options |

The forms are interchangeable in capability for the bare loop; the object form is a superset. New wrappers should prefer the object form so the raw-code mapping sits next to the call that needs it, where a reader can audit it. The legacy form remains the right choice for code already written against it — there is no behavioural difference to migrate for.

## Object form: the full signature

```ts
import io from "std/io";

await io.pollUntilDone({
  socket: () => pg.socket(conn),          // () => f64 descriptor, re-asked each iteration
  poll: () => pg.query_progress(conn),    // () => raw status code; one step per call
  status: {
    reading: 1,                           // number | number[] | (code) => boolean
    writing: 2,
    readWrite: [11, 12],                  // optional; no default
    done: 0,
    failed: -1,
  },
  timeout: 5000,                          // optional, milliseconds
  signal: deadline,                       // optional AbortSignal
  onStart: () => { /* ... */ },           // optional lifecycle callbacks; see below
  onPoll: (code) => { /* ... */ },
  onReading: () => { /* ... */ },
  onWriting: () => { /* ... */ },
  onDone: () => { /* ... */ },
  onError: (error) => { /* ... */ },
  onTimeout: () => { /* ... */ },
  onAbort: () => { /* ... */ },
  onFinally: () => { /* ... */ },
});
```

The minimal object form needs only the two functions:

```ts
import io from "std/io";

// Illustrative binding names.
await io.pollUntilDone({ socket: () => pg.socket(conn), poll: () => pg.query_progress(conn) });
```

### Option fields

| Field | Required | Meaning |
| --- | --- | --- |
| `socket` | Yes | `() => f64`. Returns the library's current socket descriptor. Called again on every iteration because the descriptor can change during connect. |
| `poll` | Yes | `() => number`. Takes one bounded step and returns the library's raw status code. Must return quickly; a blocking step blocks the thread. |
| `status` | No | Maps raw codes to states: `reading`, `writing`, `readWrite`, `done`, `failed`. Each entry is a number, an array of numbers, or a predicate `(code) => boolean`. See [Custom status mapping](#custom-status-mapping). |
| `timeout` | No | Deadline in milliseconds, measured from the start of the operation. On expiry the wait is cancelled, `onTimeout` fires, and the promise rejects with `std/io: timed out after N ms`. |
| `signal` | No | An `AbortSignal`. Aborting cancels the wait, fires `onAbort`, and rejects with `AbortError: <reason>`. A pre-aborted signal prevents the operation from starting at all. See [Timeouts, signals, and the race distinction](#timeouts-signals-and-the-race-distinction). |
| `onStart` | No | Runs once, before the first step, when the operation actually starts. Does not run for a pre-aborted signal. |
| `onPoll` | No | Runs after each `poll()` step. Receives the raw code the step returned. |
| `onReading` | No | Runs when a step is classified as reading: the loop is about to wait for readability. |
| `onWriting` | No | Runs when a step is classified as writing: the loop is about to wait for writability. A `readWrite` step fires neither `onReading` nor `onWriting` (only `onPoll` for that step); see page 5. |
| `onDone` | No | Terminal: a step reported done. The promise resolves after this callback. |
| `onError` | No | Terminal: the operation failed (failed status, unknown or ambiguous code, a throwing `socket`/`poll`, or a descriptor error). Receives the error the promise rejects with. |
| `onTimeout` | No | Terminal: the `timeout` deadline passed. The promise rejects with the timeout message. |
| `onAbort` | No | Terminal: the signal aborted. The promise rejects with `AbortError: <reason>`. |
| `onFinally` | No | Runs exactly once after the terminal callback, however the operation ended. Means "the wait terminated", not "safe to free the native operation"; see the gotchas below. |

All callbacks are optional, and no event emitter is needed: pass the ones you want in the options object. The exact lifecycle contract — exactly one terminal event, then `onFinally` once — is defined once for all `std/io` APIs in [Low-level readiness waits and lifecycle events](./05-low-level-and-lifecycle.md#the-shared-lifecycle-events).

### The contract for `socket` and `poll`

The loop is only as well-behaved as the two functions you supply:

- **`poll` must take one bounded step and return.** Each call advances the operation a little — flushes some output, consumes some input, checks completion — and returns a code immediately. A `poll` that runs the operation to completion is a blocking call wearing a step function's clothes; no socket wait can make it nonblocking. If that is all your library offers, see [io.runBlocking](./02-run-blocking.md) or a [Worker](../05-blocking-libraries-and-workers.md) file.
- **`poll` must be safe to call again after every readiness wakeup.** The loop calls it once per wakeup, as many times as the operation needs. Idempotent-per-step behaviour (the library's own design, normally) is what makes this a loop rather than a single call.
- **`socket` must return the descriptor the library wants waited on *now*.** It is re-asked every iteration, after each step, because the answer changes as the operation proceeds. Returning a cached first descriptor is the classic bug: during connect, libraries commonly replace the socket, and waiting on the retired one hangs or errors.
- **Both must be cheap and nonblocking.** They run on the event-loop thread. Neither may sleep, read a whole reply, or allocate unbounded work; heavy lifting belongs in the native step, bounded per call.
- **Errors from either propagate.** If `socket()` or `poll()` throws, the operation rejects with that error (`onError`). Use this for genuine misuse — a null connection, a step on a closed handle — not for control flow.

## Default status mapping

When `status` is omitted, the defaults are:

| State | Default code | Meaning |
| --- | --- | --- |
| `failed` | `-1` | The step failed; reject. |
| `done` | `0` | The operation completed; resolve. |
| `reading` | `1` | Wait until the socket is readable, then step again. |
| `writing` | `2` | Wait until the socket is writable, then step again. |
| `readWrite` | *(none)* | No default. Supply a code only if your library uses one to mean "either direction may proceed". |

Defaults are per state: if you supply a `status` object with only some states, the states you omit keep their defaults above. `readWrite` is the exception — it has no default, so a code can only classify as `readWrite` when you map one explicitly.

`readWrite` means the step may proceed when the socket is either readable or writable, whichever the operating system reports first. Use it for libraries whose progress step is happy with either direction, and for the manual multi-socket recipe on page 5.

### The `readWrite` state: either direction may proceed

Some steps do not care which direction moves first: a flush step that writes if it can and reads acknowledgements if data arrives, or a hybrid step that can consume input or produce output depending on socket state. Mapping such a code to `readWrite` tells the loop to wake on either readiness and take the step, instead of forcing you to split one library code into two artificial states:

```ts
await io.pollUntilDone({
  socket: () => tunnel.socket(chan),
  poll: () => tunnel.progress(chan),
  status: {
    reading: 3,
    writing: 4,
    readWrite: 7,    // this step may proceed on readable OR writable
    done: 0,
    failed: -1,
  },
});
```

Points to remember:

- `readWrite` has **no default code**. A code classifies as `readWrite` only when you map one explicitly, as above.
- It accepts the same three shapes as every state — number, array, or predicate.
- A `readWrite` step fires neither `onReading` nor `onWriting` — only `onPoll`, which already fired for that step, so these callbacks do not report which side became ready.
- In a hand-written loop, `readWrite` is `io.waitReadWrite(fd)` (page 5): one wait covering both directions.

Do not use `readWrite` to paper over a step whose direction you have not characterised. If the library distinguishes reading from writing codes, map them separately; reserve `readWrite` for codes that genuinely mean "either".

## Custom status mapping

Most libraries do not report `1`/`2`/`0`/`-1`. The `status` option translates raw codes. Each state accepts three shapes:

- a **number** — that exact code;
- an **array of numbers** — any of those codes;
- a **predicate** `(code) => boolean` — the code matches when the predicate returns `true`.

The mapping is normalized once per operation, at the start, so classification during the loop is a plain lookup with no per-step setup cost.

### Numbers: a library with different codes

Suppose a fictional unanimous-tea library, "SlowTea", reports raw codes: `10` needs reading, `20` needs writing, `30` is finished, `40` failed. (SlowTea is invented for this example.)

```ts
import io from "std/io";

// Illustrative only: a fake library whose step returns raw codes.
await io.pollUntilDone({
  socket: () => tea.socket(cup),
  poll: () => tea.brew_step(cup),
  status: { reading: 10, writing: 20, done: 30, failed: 40 },
});
```

### Arrays: several codes, one state

Some libraries split a state into variants — for example, "reading" might have distinct codes for "some data ready" and "connection closed by peer, drain remaining data". An array maps all of them:

```ts
await io.pollUntilDone({
  socket: () => pg.socket(conn),
  poll: () => pg.query_progress(conn),
  status: {
    reading: [3, 4],   // 3 = more data expected, 4 = draining after peer close
    writing: 2,
    done: 0,
    failed: -1,
  },
});
```

Arrays are useful whenever one logical state has several wire codes.

### Predicates: ranges and families of codes

A predicate matches a family instead of enumerating it. For example, a library might reserve `100`-`199` for progress variants that are all "done" from the caller's point of view:

```ts
await io.pollUntilDone({
  socket: () => pg.socket(conn),
  poll: () => pg.query_progress(conn),
  status: {
    done: (code) => code >= 100 && code < 200,
    failed: (code) => code < 0,
    reading: 1,
    writing: 2,
  },
});
```

Predicates receive each raw code. Keep them cheap — they run on every step — and pure: classifying a code must not touch the connection.

### Unknown and ambiguous codes

Every step result must classify into **exactly one** state:

- **Unknown code.** If a step returns a code that matches no state, the operation rejects with an error naming the offending code. This catches a status mapping that has drifted from the library, or a step that returned a value the mapping never anticipated. Fix the mapping; do not add a catch-all predicate that silently swallows new codes.
- **Ambiguous code.** If a step returns a code that matches **two or more** states — for example, overlapping predicates, or the same number listed under both `done` and `reading` — the operation rejects with an ambiguous-code error naming the code and the states it matched. Overlapping mappings are a configuration bug: the loop cannot guess which wait (or exit) you meant.

Both failures are terminal `onError` rejections. They surface immediately on the step that produced the bad code, before any further socket wait.

### Mapping a library you have not seen before

Building a correct `status` mapping for a new library is a small, deliberate exercise:

1. **Find every code the step function can return.** Work from the library's header constants and documentation, not from trial and error. Enumerate them in a comment next to the mapping so the next reader can audit coverage.
2. **Assign each code to exactly one state.** Reading-like codes (data available, more expected, draining) go to `reading`; sending-like codes go to `writing`; a code meaning "either direction may proceed" goes to `readWrite`; completion to `done`; every error code to `failed`.
3. **Leave genuinely new codes unmapped.** An unmapped code is an unknown-code rejection, which is the correct alarm bell when the library version changes its protocol. Resist adding a catch-all predicate until you know what the extra codes mean.
4. **Check for overlap.** If two assignments could ever match one code — adjacent ranges, a general predicate beside a specific number — tighten them. Ambiguity is rejected by design, and a mapping that passes tests today can still collide on a code that only appears under load.
5. **Exercise the failure path.** Force one failed step (a bad host, a closed peer) in testing and confirm it classifies as `failed` rather than `done` or unknown. The error codes are the ones that matter most to get right and are exercised least by happy-path tests.

When the enumeration is complete and the codes happen to be the library's own `1`/`2`/`0`/`-1`, drop `status` entirely and use the defaults — less code to keep in sync with the header.

## Timeouts, signals, and the race distinction

### `timeout`

`timeout` is a number of milliseconds covering the whole operation, from the first step to completion.

```ts
await io.pollUntilDone({
  socket: () => pg.socket(conn),
  poll: () => pg.query_progress(conn),
  timeout: 5000,
  onTimeout: () => console.log("the query did not finish in 5 seconds"),
});
```

When the deadline passes, the current descriptor wait is cancelled, `onTimeout` fires as the single terminal event, `onFinally` runs, and the promise rejects with:

```text
std/io: timed out after 5000 ms
```

Cancelling the wait does not automatically cancel work inside the native library. A step already taken may have left the connection mid-request; check your library's rules for abandoning or resetting a connection after a timeout, and keep the connection alive until that is safe.

### `signal`

`signal` accepts an `AbortSignal`, exactly as in the [network errors and timeouts chapter](/standard-library/13-network/01-fetch/05-errors-and-timeouts/). The plain words from that chapter apply here too: an `AbortController` is the button, its `signal` is the wire, and aborting means "stop, whatever you are doing".

Three cases:

- **Pre-aborted signal.** If the signal is already aborted when you call `pollUntilDone`, the operation never starts: `socket` and `poll` are never called, no descriptor wait happens, `onStart` does not run, and the promise rejects immediately with `AbortError: <reason>`. The terminal event is `onAbort`, followed by `onFinally`.
- **Mid-flight abort.** If the signal aborts while the loop is waiting on a socket, the wait is cancelled promptly, `onAbort` fires, `onFinally` runs, and the promise rejects with `AbortError: <reason>`, where `<reason>` is the reason passed to `abort(reason)`.
- **Abort during a step.** A step runs to completion — native code is never interrupted mid-call. If the abort landed during a step, the loop observes it before the next wait and settles as aborted rather than taking further steps.

`AbortSignal.timeout(ms)` builds a self-pressing signal, and `AbortSignal.any([a, b])` combines signals so any one of them cancels the operation:

```ts
import { AbortController, AbortSignal } from "std/network";
import io from "std/io";

const controller = new AbortController();
const combined = AbortSignal.any([AbortSignal.timeout(5000), controller.signal]);

await io.pollUntilDone({
  socket: () => pg.socket(conn),
  poll: () => pg.query_progress(conn),
  signal: combined,
});
// Later, from anywhere: controller.abort("user gave up");
```

Two details worth carrying over from the network chapter: a timeout signal's clock starts when you *create* it, not when the operation starts, so create it just before the call; and if you pass both `timeout` and a signal that can abort earlier, the earlier deadline wins. Timeout and abort share one cancellation mechanism internally — the difference is which terminal event fires (`onTimeout` vs `onAbort`) and which message the rejection carries.

### Timeout and signal together

You rarely need both, but they compose safely — the earlier deadline wins, and the terminal event reports which one fired:

```ts
await io.pollUntilDone({
  socket: () => pg.socket(conn),
  poll: () => pg.query_progress(conn),
  timeout: 30000,                              // hard ceiling for the query
  signal: AbortSignal.timeout(5000),           // tighter budget for this caller
  onTimeout: () => console.log("deadline passed"),
  onAbort: () => console.log("caller cancelled"),
});
```

Here a caller that built a 5-second signal gets `onAbort` and `AbortError: ...`; a caller with no signal (or a later one) gets the 30-second `onTimeout`. Logging the two paths separately is usually enough to tell "the server was slow" from "we stopped waiting".

### Racing a promise is not cancellation

The original socket-readiness page warned that racing a timeout promise against a descriptor wait does not cancel the underlying wait. That remains true for hand-written loops:

```ts
// Does NOT cancel the wait inside pollUntilDone's legacy form.
await Promise.race([
  io.waitReadable(fd),
  delay(5000).then(() => { throw new Error("too slow"); }),
]);
```

If the timer wins, your function stops awaiting, but the descriptor wait is still pending underneath. It will settle later and be discarded. With `timeout` or `signal` passed **into** `io.pollUntilDone`, cancellation is real: the wait itself is withdrawn, the loop stops taking steps, and the promise settles exactly once. Prefer the in-call options over an outside race whenever the API offers them.

## Lifecycle callbacks in action

Callbacks are notifications; they do not change the outcome. The order for a successful operation that reads once and writes once is:

```text
onStart
  onPoll          (step returned a writing code)
  onWriting
  onPoll          (step returned a reading code)
  onReading
  onPoll          (step returned the done code)
onDone
onFinally
```

Exactly one terminal event fires — `onDone`, `onError`, `onTimeout`, or `onAbort` — followed by `onFinally` exactly once. A timeout replaces the remaining polls: after `onTimeout` there are no further `onPoll` calls. The full contract is on page 5; here is the same operation as code:

```ts
import console from "std/console";
import io from "std/io";

// Illustrative: SlowTea again, reading 10 / writing 20 / done 30 / failed 40.
await io.pollUntilDone({
  socket: () => tea.socket(cup),
  poll: () => tea.brew_step(cup),
  status: { reading: 10, writing: 20, done: 30, failed: 40 },
  timeout: 30000,
  onStart: () => console.log("brew started"),
  onPoll: (code) => console.log("step returned " + code),
  onReading: () => console.log("waiting for the socket to become readable"),
  onWriting: () => console.log("waiting for the socket to become writable"),
  onDone: () => console.log("brew finished"),
  onError: (error) => console.log("brew failed: " + error.message),
  onTimeout: () => console.log("brew timed out"),
  onAbort: () => console.log("brew cancelled"),
  onFinally: () => console.log("brew wait settled"),
});
```

Typical output for a brew needing one write-wait and one read-wait:

```text
brew started
step returned 20
waiting for the socket to become writable
step returned 10
waiting for the socket to become readable
step returned 30
brew finished
brew wait settled
```

Use callbacks for logging, metrics, progress display, and cleanup of CP3-side resources. Do not free the native connection from `onFinally`: termination of the wait (for example by timeout or abort) does not prove the library has quiesced the operation. Follow the library's own cancel/reset rules first.

## Prefer the manual loop when you need control between steps

`pollUntilDone` covers the common shape: one socket, one step function, one classification. Write the loop by hand with the low-level waits when:

- the active socket set changes in ways you must react to between waits (the multi-socket recipe on page 5);
- a step needs different arguments or follow-up work depending on intermediate results;
- you interleave socket progress with other waits in one function.

A manual loop is just the same cycle spelled out:

```ts
import io from "std/io";

// Illustrative binding names. `step()` returns the raw code; `status`
// classification from the object form is written out here by hand.
async function runToCompletion(finish: () => number): Promise<void> {
  while (true) {
    const code = finish();
    if (code === 0) return;                    // done
    if (code < 0) throw new Error("step failed: " + code);
    // Not done: wait for whichever readiness the step asked for.
    const fd = currentSocketFromLibrary();
    if (code === 1) {
      await io.waitReadable(fd);
    } else if (code === 2) {
      await io.waitWritable(fd);
    } else {
      throw new Error("std/io: unknown step code " + code);
    }
  }
}
```

The trade-off: the manual loop duplicates `pollUntilDone`'s bookkeeping — re-asking for the descriptor each iteration, handling hangup and closure, timeouts, signals, and exactly-once settlement. Prefer `pollUntilDone` unless the extra control is the point. See [Low-level readiness waits and lifecycle events](./05-low-level-and-lifecycle.md) for the wait signatures and options.

If your manual loop needs cancellation, pass the options into each wait rather than racing outside it — the same discipline as page 1's race warning, applied per wait:

```ts
async function runWithDeadline(finish: () => number, signal): Promise<void> {
  while (true) {
    const code = finish();
    if (code === 0) return;
    if (code < 0) throw new Error("step failed: " + code);
    const fd = currentSocketFromLibrary();
    // Real cancellation: aborting `signal` withdraws this wait and
    // throws AbortError out of the loop. Re-asking for the descriptor
    // each round keeps a replaced socket from being waited on.
    if (code === 1) {
      await io.waitReadable(fd, { timeout: 30000, signal });
    } else if (code === 2) {
      await io.waitWritable(fd, { timeout: 30000, signal });
    } else {
      throw new Error("std/io: unknown step code " + code);
    }
  }
}
```

Note what the manual version must remember that `pollUntilDone` does for free: re-asking for the descriptor every round, classifying every code by hand (including rejecting unknown ones), and threading the same deadline through every wait.

## A full PostgreSQL-style example

The following is an **illustrative pattern modelled on a libpq-style API**, not a shipped or tested PostgreSQL integration. Binding names (`pg.socket`, `pg.query_progress`, and friends) stand in for whatever your installed binding exposes; check the generated signatures in `.cp3/native/<name>/index.cp3` (see [Install and call a native library](../01-install-and-call.md)). The shape is the point: start an operation, drive its socket loop with `pollUntilDone`, read the result, then close.

```ts
import console from "std/console";
import io from "std/io";
import native "pg" as pg;

// Illustrative wrapper. A libpq-style library exposes a nonblocking
// connect (start, then poll the socket until established) and a
// nonblocking query (send, poll until the result is ready), each with
// its own raw status codes.

async function connect(conn): Promise<void> {
  const started = pg.connect_start(conn);
  if (started !== 0) {
    throw new Error("pg: could not start connection");
  }
  await io.pollUntilDone({
    socket: () => pg.socket(conn),
    poll: () => pg.connect_progress(conn),
    // Illustrative mapping: replace with your binding's real codes.
    status: { reading: 3, writing: 4, done: 0, failed: -1 },
    timeout: 10000,
  });
}

async function runQuery(conn, sql: string): Promise<number> {
  const sent = pg.send_query(conn, sql);
  if (sent !== 0) {
    throw new Error("pg: could not send query");
  }
  await io.pollUntilDone({
    socket: () => pg.socket(conn),
    poll: () => pg.query_progress(conn),
    status: { reading: 3, writing: 4, done: 0, failed: -1 },
    timeout: 30000,
    onPoll: (code) => console.log("query step: " + code),
  });
  // The loop resolved: the result is ready to read.
  const rows = pg.result_rows(conn);
  return rows;
}

const conn = pg.connect("host=localhost dbname=demo");
try {
  if (conn.isNull()) {
    throw new Error("pg: could not create connection");
  }
  await connect(conn);
  const count = await runQuery(conn, "SELECT count(*) FROM readings");
  console.log("rows: " + count);
} finally {
  // Close only after the pending operation has settled and the library
  // has been given its chance to quiesce; see Gotchas.
  pg.close(conn);
}
```

Notes on the shape:

- `conn` stays in scope for the whole `try` block, so the native object is alive until both loops finish. Closing happens in `finally`, after the awaits have settled one way or the other.
- The `socket` thunk re-asks `pg.socket(conn)` every iteration. During connect, a libpq-style library may replace the underlying socket; caching the first descriptor value would wait on the wrong socket.
- Each loop maps its own raw codes. Connect progress and query progress need not share codes, so each `pollUntilDone` call carries the mapping for its phase.
- Timeouts bound each phase separately. A hung connect and a hung query are different failures and get different budgets.

## SlowTea: a complete toy example

SlowTea is a fictional tea-brewing library with a socket and a four-code status protocol. It exists to show the moving parts without a real database. Everything below is made up; the CP3 side is real.

The illustrative binding surface:

```text
tea.socket(cup)        -> f64 descriptor (re-asked by the loop)
tea.brew_step(cup)     -> 10 needs reading | 20 needs writing | 30 done | 40 failed
tea.close(cup)         -> release the cup
```

The driver:

```ts
import console from "std/console";
import io from "std/io";

// Illustrative only: SlowTea is an invented library.
async function brew(cup): Promise<void> {
  await io.pollUntilDone({
    socket: () => tea.socket(cup),
    poll: () => tea.brew_step(cup),
    status: { reading: 10, writing: 20, done: 30, failed: 40 },
    timeout: 60000,
    onStart: () => console.log("kettle on"),
    onDone: () => console.log("tea is ready"),
    onFinally: () => console.log("kettle watch ended"),
  });
}

const cup = tea.new_cup("earl-grey");
try {
  await brew(cup);
} finally {
  tea.close(cup);
}
console.log("served");
```

Because the codes are `10`/`20`/`30`/`40`, the mapping is explicit. If SlowTea had used the default `1`/`2`/`0`/`-1`, the `status` field could be dropped entirely and only `socket` and `poll` would remain — exactly the minimal form shown earlier in this page.

## Error messages

`pollUntilDone` rejects (and fires `onError`, unless the cause is timeout or abort) in these cases:

| Cause | Rejection |
| --- | --- |
| A step classified as `failed` | `std/io: poll failed with code <code>`. Terminal event is `onError`. |
| A step returned a code matching no state | `std/io: unknown poll status code <code>`. Check your `status` mapping against the library's documented codes. Terminal event is `onError`. |
| A step returned a code matching several states | `std/io: ambiguous poll status code <code> matches multiple states`. Remove the overlap from the mapping. Terminal event is `onError`. |
| `socket()` or `poll()` threw | Rejects with the thrown error, unchanged. Terminal event is `onError`. |
| The descriptor became invalid, was closed while waiting, hung up, or the underlying poll failed | Rejects with a descriptor error (for example, an invalid descriptor, a closure while waiting, or a hangup). Terminal event is `onError`. |
| `timeout` elapsed | `std/io: timed out after N ms`. Terminal event is `onTimeout`. |
| The `signal` aborted (including a pre-aborted signal) | `AbortError: <reason>`. Terminal event is `onAbort`; a pre-aborted signal means no step ran at all. |

The promise settles exactly once. Whichever terminal event fires first wins; later steps, waits, deadlines, or aborts have no effect on the settled promise.

## Performance notes

These are design goals of the implementation, stated so you can reason about cost; they are not measurements from a specific machine or library:

- **Event-driven readiness.** Socket waits use libuv, which surfaces operating-system readiness (IOCP, `epoll`, `kqueue`) instead of periodically polling descriptors. A pending `pollUntilDone` costs no wakeups while the socket is quiet.
- **No thread per operation.** The socket loop runs on the existing event loop. The only operations that create threads are `io.runBlocking` calls in ephemeral mode (page 2): ephemeral mode runs one job at a time on a fresh thread and queues further concurrent calls FIFO (`workers` is a maximum-concurrency bound, never a thread spawn per call).
- **Status mapping normalized once.** The `status` option is compiled into a lookup when the operation starts, not re-interpreted on every step. Classifying a code during the loop is a direct comparison.
- **Optional callbacks cost nothing when absent.** Supplying no lifecycle callbacks adds no per-step overhead beyond the loop itself.
- **Exactly-once settlement.** Timeout, abort, completion, and failure race into a single settle. There is no window in which two terminal outcomes can both fire.

## Gotchas

- **Caching the descriptor.** Do not store `pg.socket(conn)` in a variable and wait on it forever. Ask again each iteration; connecting can replace the socket between steps.
- **Closing too early.** Keep the connection alive while the operation is pending. In particular, `onFinally` firing after a timeout or abort means the *wait* ended; the native operation may still be active inside the library. Cancel or reset it according to the library's rules before closing.
- **Expecting readiness to mean "reply complete".** Readiness means the next step can try. A step may still report reading or writing afterwards; that is the loop working, not a malfunction.
- **Racing instead of signalling.** `Promise.race` around a wait abandons your function but not the wait. Pass `timeout` or `signal` into `pollUntilDone` for real cancellation.
- **Swallowing unknown codes.** A catch-all predicate (`done: () => true` for everything left over) hides mapping bugs. Let unknown codes reject so drift shows up in testing, not in production results.
- **Overlapping predicates.** Two states matching one code is an ambiguous error by design. Order-independent overlap is a bug in the mapping, not something to settle by declaration order.
- **Blocking steps.** `poll()` must take one bounded step and return. If your library's "step" runs to completion (a full blocking `query()`), no amount of socket waiting makes it nonblocking — use its nonblocking mode, [io.runBlocking](./02-run-blocking.md) for scalar results, or a [Worker](../05-blocking-libraries-and-workers.md) file.
- **The `f64` descriptor.** The API takes a `f64`, so the descriptor must fit in its exact-integer range. On POSIX use the socket descriptor; on Windows use the socket value supplied by the library.

## Next step

[Run blocking calls with io.runBlocking](./02-run-blocking.md) — for libraries with no socket and no step function, only a call that blocks until it returns.
