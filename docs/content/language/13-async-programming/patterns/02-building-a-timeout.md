---
title: Building a Timeout
---
## What this lesson covers

Sometimes work should get a budget: finish within N milliseconds, or stop waiting. This lesson teaches the two grounded shapes for a deadline -- racing the work against a timer promise with `Promise.race`, and handing an `AbortSignal.timeout(ms)` signal to an operation that accepts one, such as `fetch`.

## The words in plain language

- A **deadline** is a budget in milliseconds, measured from when the timer or signal is created.
- The **race loser** is the promise that finished second. `Promise.race` settles with the winner and ignores the loser -- but the loser keeps running.
- A **timeout signal** is a signal that aborts itself once its deadline passes. Operations that accept a signal (like `fetch`) then stop their real work, not just their waiting.
- The **earlier deadline wins**: when a `fetch` gets both a `timeout` option and a timeout signal, the sooner of the two is the one that binds.

## Shape one: race the work against a timer promise

Build the timer half with `new Promise` and `setTimeout`, rejecting with an `Error` when the deadline passes:

```ts
import console from "std/console";

async function slowJob(): Promise<string> {
  await sleep(50);
  return "done";
}

function deadline(ms: f64): Promise<string> {
  return new Promise<string>((resolve, reject) => {
    setTimeout(() => {
      reject(new Error("too slow"));
    }, ms);
  });
}

try {
  const result = await Promise.race([slowJob(), deadline(5)]);
  console.log(result);
} catch (e) {
  console.log("timed out");
}
```

Expected output:

```text
timed out
```

`Promise.race` settles with whichever input settles first, fulfilled *or* rejected -- here the 5 ms deadline rejects long before the 50 ms job finishes, and the `catch` takes the rejection. Swap the numbers (deadline comfortably larger than the job) and the same code prints `done` instead. The margins are deliberately wide (5 against 50) so the outcome does not depend on machine load.

The equivalent timer built with `Promise.withResolvers<string>()` returns a `{ promise, resolve, reject }` record you can wire to the same `setTimeout`; always supply the `<T>`, since omitting it leaves the carried kind unresolved.

The honest limit of this shape: **the race loser keeps running.** `slowJob` is still asleep after the timeout prints, finishes quietly, and its return value is ignored; the race only stopped *you* from waiting. If that losing work later rejects with no handler attached, the failure is still fatal when the event loop drains. A race is a waiting policy, not a cancellation mechanism.

## Shape two: a signal the operation itself honors

For operations that accept a signal -- `fetch` is the everyday example -- hand them `AbortSignal.timeout(ms)` instead of building a race:

```ts
import { AbortSignal, fetch } from "std/network";

// Shape only: a real fetch needs network access. See the linked page.
const deadline = AbortSignal.timeout(2000);
const response = await fetch("https://example.com/", { signal: deadline });
```

`AbortSignal.timeout(ms)` is a self-pressing signal: it flips to aborted once the deadline passes, and a signal-aware operation such as `fetch` tears its real work down, rejecting with the abort error instead of waiting on. If you pass *both* a fetch `timeout` option and a timeout signal, the **earlier** deadline wins -- they compose safely, and you never need both. The full fetch treatment -- rejection conditions, the `timeout: 0` trap, lazy signal evaluation -- lives in [Errors and timeouts](/standard-library/13-network/01-fetch/05-errors-and-timeouts).

One footgun matters everywhere timeout signals are used: **the clock starts when you create the signal**, not when the operation starts. Creating the signal early and fetching late silently eats the budget. Create it just before use.

## Which shape when

- **Race against a timer promise** -- when the work is yours (your own `async` function) and you only need to stop *waiting* on it. Remember the loser keeps running.
- **`AbortSignal.timeout(ms)`** -- when the operation accepts a signal. The deadline reaches inside the operation and stops the work itself.
- **`AbortController`** -- when the stop decision lives elsewhere in the program. That is the next lesson.

## Pitfalls

- Expecting `Promise.race` to cancel the loser. It does not; it only stops waiting, and the loser still needs a rejection handler if it can fail.
- Creating `AbortSignal.timeout(...)` long before passing it on. The budget was already ticking.
- Passing both `timeout` and a timeout signal and expecting the later one to govern. The earlier deadline wins.
- Treating a rejection from your own deadline as a mysterious crash. It is your budget, spent -- handle it in `try`/`catch` and say so in words.

## Recap

- `Promise.race([work, deadline])` bounds the waiting: whichever settles first decides, and the loser keeps running.
- The deadline promise is built with `new Promise` plus `setTimeout` (or `Promise.withResolvers<T>()`), rejecting with an `Error`.
- `AbortSignal.timeout(ms)` bounds the operation itself when the operation honors signals; its clock starts at creation, and the earlier of option-versus-signal deadlines wins.

Next lesson: [Cancelling Async Work with AbortSignal](/language/13-async-programming/patterns/03-cancelling-async-work-with-abort-signals).
