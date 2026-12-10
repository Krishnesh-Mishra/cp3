---
title: Lifecycle events and signals
---
## Definition

A running program's life has moments that deserve attention:

- The user presses **Ctrl+C** or a supervisor sends a polite "please stop" message. These are **signals** — messages from the operating system asking the program to end. The two polite ones CP3 surfaces are `SIGINT` (the Ctrl+C interrupt) and `SIGTERM` (the standard termination request).
- The program is **ending** and wants a last word: flush something, write a farewell line, release a resource. This is the `"exit"` moment.
- A background async task failed and **nobody caught the failure**. This is an `"unhandledRejection"` — a promise that rejected with no handler listening.

`process.on(event, listener)` lets your program register interest in these moments: *"when this happens, run this function."* The function you register is a **listener**. Listeners are synchronous (plain functions, run immediately when the moment arrives, in registration order), and a listener may take the event's payload parameter or no parameter at all.

## Step 1: register — `process.on(event, listener)`

```ts
process.on("SIGINT", (signal: string): undefined => {
  console.error("caught", signal);
});
```

The four documented events, their payloads, and their moments:

| Event | Payload | Moment it fires |
| --- | --- | --- |
| `"SIGINT"` | `string` — the signal name | Ctrl+C / interrupt arrived |
| `"SIGTERM"` | `string` — the signal name | Termination request arrived |
| `"exit"` | `number` exit code (`i32` native) | The process is ending (exactly once) |
| `"unhandledRejection"` | `string` — the rejection reason text | A promise rejected with no handler |

Rules of the road:

1. **Use a string literal as the event name** when the listener takes a payload — otherwise the compiler cannot pick the payload type and reports a diagnostic. The runtime dispatches exactly these four names; an unknown event name is ignored (registered, never fired).
2. **Listeners run in registration order**, synchronously, on the event-loop thread.
3. **A parameterless listener is fine** whenever you do not need the payload.

## Step 2: what signals really do — the polite-stop sequence

On `"SIGINT"` or `"SIGTERM"` the sequence is:

1. Your registered listeners run (synchronous, registration order).
2. Then the exit hooks run (Step 3).
3. Then the process ends with code `128 + signum`: `130` for SIGINT, `143` for SIGTERM — the long-standing Unix convention ("128 + the signal number that killed me"), adopted so scripts can tell "killed by signal" apart from ordinary failure codes.

Common pitfall: writing heavy *asynchronous* cleanup inside a signal listener ("start a file write now that Ctrl+C arrived") and expecting it to complete. The sequence above gives listeners no async grace period — the process ends right after. Start any async drain *before* the signal can arrive (for example, keep a "shutting down" flag futures check), or do the cleanup synchronously in the listener.

## Step 3: the last word — `"exit"` listeners and `onShutdown`

```ts
process.onShutdown((code: number): undefined => {
  console.log(`leaving with ${code}`);
});
```

1. `"exit"` listeners run **exactly once**, in registration order, from the runtime's exit handler.
2. They fire on every ending path: plain `process.exit(...)`, a SIGINT/SIGTERM sequence, and natural drain (main simply finishing).
3. Each receives the stored exit code — `process.exitCode` (`0` by default), or `130`/`143` on the signal path.
4. **A throwing hook does not stop the remaining hooks or the exit.** The runtime carries on; your other hooks still run.
5. **`process.onShutdown(listener)` is sugar** — exactly `on("exit", listener)` with the payload being the code. Prefer it when the intent is "run once at the end" and you do not need to spell the event name.

Recall from [chapter 01](./01-arguments-environment-and-facts.md): assigning `process.exitCode = n` does not exit; it only sets the code these hooks (and the final termination) observe. `process.exit(code)` terminates immediately with `code` regardless of the stored value, and the exit hooks still fire with that code.

## Step 4: the unhandled-rejection bell — `"unhandledRejection"`

```ts
process.on("unhandledRejection", (reason: string): undefined => {
  console.error("a background task failed:", reason);
});
```

If a promise rejects and no `.catch`/`try-await` ever handles it, delivery goes to listeners registered for `"unhandledRejection"` with the reason rendered as text. This is your last-resort logging net for background work — register it early, treat it as an alarm (log loudly), and still prefer handling rejections at their source. Registering the bell does not resurrect the failed work; it only makes sure the failure is *seen*.

## Step 5: `nextTick` — "after everything queued, before timers"

```ts
process.nextTick(() => {
  console.log("runs before timers and promise continuations");
});
```

`nextTick(callback)` queues the callback to run **before timers and promise continuations**, in FIFO (first-in-first-out) order among next-tick callbacks. In plain words: it is the "immediately after the current synchronous stretch, ahead of everything scheduled for later" slot. Use it to defer a small reaction past the current tick without waiting for a timer; do not use it to recurse forever — a callback that always re-queues itself starves all later work, timers included.

## Step 6: one combined example

```ts
import console from "std/console";
import process from "std/process";

process.on("SIGINT", (signal: string): undefined => {
  console.error("interrupt received:", signal);
  return undefined;
});

process.onShutdown((code: number): undefined => {
  console.log("cleaning up before exit, code", code);
  return undefined;
});

process.nextTick((): undefined => {
  console.log("queued first");
  return undefined;
});

console.log("main work running; press Ctrl+C to test signals");
```

Expected output (pressing Ctrl+C mid-run):

```text
queued first
main work running; press Ctrl+C to test signals
interrupt received: SIGINT
cleaning up before exit, code 130
```

## How it works underneath

Signals arrive through the runtime's event loop: when the OS delivers SIGINT/SIGTERM, the listeners are dispatched as loop work on the loop thread, then the exit sequence runs. `"exit"` hooks run from an `atexit`-style handler — the final common path of every termination — each isolated so one throw cannot block the rest. `nextTick` callbacks drain at the head of the loop's per-tick queue, ahead of timer and promise-continuation processing. Unknown event names register harmlessly but never fire: the dispatcher knows exactly four names.

## Lifecycle fine print

1. **Synchronous means synchronous.** Signal/exit listeners cannot `await` their way to safety; anything async they start is abandoned at exit unless the loop is deliberately kept alive by other means. Synchronous, bounded cleanup only.
2. **Order is registration order — design for it.** If hook B depends on hook A's cleanup, register A first and never rely on cross-module registration timing you do not control; pass dependencies explicitly instead.
3. **`exit` code on signal paths is computed, not stored.** The stored `process.exitCode` is overridden by `128 + signum` when a signal ends the process. Code that reads `process.exitCode` inside a SIGINT listener sees the stored value, not the final `130`/`143` — the exit hooks (which receive the final code) are the place to observe the truth.
4. **Throwing hooks are contained, not forgiven silently.** The remaining hooks run, but the throw is real — in atexit contexts there is nowhere sensible to report it. Keep hooks boring: no throws, no waits.

## API summary

| Member | In one sentence |
| --- | --- |
| `on("SIGINT" \| "SIGTERM", listener)` | Polite-stop listeners; payload is the signal name; process then ends `128+signum` |
| `on("exit", listener)` | Run-once final hook with the exit code, on every ending path |
| `on("unhandledRejection", listener)` | Last-resort alarm for handler-less promise failures; payload is reason text |
| `onShutdown(listener)` | Sugar for `on("exit", ...)` — run once before the process ends |
| `nextTick(callback)` | Queue ahead of timers/promise continuations, FIFO |

## Recap

1. Signals (`SIGINT`/`SIGTERM`) run your listeners synchronously, then exit hooks, then end with `130`/`143`. No async cleanup grace exists.
2. `"exit"`/`onShutdown` hooks run exactly once on every ending path, in registration order, isolated from each other's throws.
3. `"unhandledRejection"` is the notification point for handler-less failures — log there, but handle at the source.
4. `nextTick` is the "right after this tick, before timers" slot — powerful, and able to starve the loop if abused.
5. Unknown event names never fire; literal event names are required for typed payloads.

Next: [Uptime, memory, and high-resolution time](./04-info-and-timing.md).
