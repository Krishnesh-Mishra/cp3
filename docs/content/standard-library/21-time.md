---
title: Time and stopwatches
---
## Definition

There are two perfectly different questions you can ask about time:

1. **"What time is it?"** — the wall clock. It can jump: clocks are corrected, daylight saving shifts the hour, someone sets the date wrong. This is [Date](./08-date/)'s territory.
2. **"How long did that take?"** — a stopwatch. It only measures *duration*: start, stop, read the gap. It never jumps, because it never claims to know what o'clock it is.

`std/time` is the stopwatch. The technical word for a clock that only measures gaps and never jumps is **monotonic** — it always moves forward, at a steady rate, caring nothing for calendar corrections. If you remember one sentence from this chapter, make it this one:

> **Use `std/time` (and `console.time`) to measure *how long*; use `Date` to ask *when*.**

Common pitfall: calling `Date.now()` twice and subtracting to time a piece of code. If the system clock is adjusted between your two calls, your "duration" goes negative or absurd. The stopwatch exists precisely so this cannot happen.

## Step 1: bring in the stopwatch

```ts
import time from "std/time";

const sw = time.stopwatch();
```

Default import. There is no `new Stopwatch()` — watches are born only from the factory, `time.stopwatch()`, and a fresh watch is **stopped** and reads exactly `0`.

## Step 2: the four stopwatch verbs

A **verb** here is a method — an action you ask the watch to perform. There are four:

1. **`start()`** — begin timing from *now*. Calling it on a running watch **restarts** it, throwing away whatever was accumulated. It never piles intervals up.
2. **`stop()`** — freeze the watch. After this, `elapsed()` returns the same value forever. Stopping an already-stopped watch does nothing (no error, no change).
3. **`elapsed()`** — read the gap, in **milliseconds as a fractional number** (`12.345` means twelve-and-a-bit milliseconds). While running: the live, growing interval. After `stop()`: the frozen value. Before the first `start()`: `0`. Because the clock is monotonic, the answer is **never negative**.
4. **`reset()`** — stop the watch *and* zero it, back to factory state.

```ts
const sw = time.stopwatch();
sw.start();
// ... do work ...
const during = sw.elapsed(); // live value, growing, >= 0
sw.stop();
const frozen = sw.elapsed(); // same value on every later read
sw.reset();
console.log(sw.elapsed() === 0); // true
```

Notice the discipline: `start` begins, `elapsed` asks, `stop` freezes, `reset` wipes. `restart` is spelled `start()` again — there is no separate verb.

## Step 3: console.time — the same clock with labels

`console.time(label?)` and `console.timeEnd(label?)` offer the identical monotonic clock, but built into the [console](./01-console/): instead of holding a watch object, you give the timer a **label** (a name tag), and `timeEnd` prints the result for you.

```ts
console.time("load");
// ... work ...
console.timeEnd("load"); // prints: load: 12.345ms
```

Rules, step by step:

1. The label is optional; omitted, it defaults to `default`.
2. `time` records the start instant for that label. Calling `time` again with the same label **restarts** that label's timer (exactly like `start()` on a watch).
3. `timeEnd` prints `label: <ms>ms` — milliseconds with three decimals — to standard output, and **removes** the label. The label is single-use; a second `timeEnd` for it finds nothing.
4. `timeEnd` for a label that was never started prints **nothing to standard output** and instead writes `Timer "label" does not exist` to standard error. It does not throw. This is worth knowing before you debug a missing label for an hour.

When is each shape better? A stopwatch object (`std/time`) fits when a duration is a *value* your code computes with — compare two phases, store the number, branch on it. Labeled console timers fit quick diagnostics sprinkled through code you are investigating. Both read the same underlying monotonic clock.

## Step 4: one worked example

```ts
import console from "std/console";
import time from "std/time";

const sw = time.stopwatch();
sw.start();

console.time("inner work");
// ... imagine real work here ...
console.timeEnd("inner work");

sw.stop();
console.log("whole thing took (ms):", sw.elapsed());
console.log("always >= 0:", sw.elapsed() >= 0);
```

Expected output (your milliseconds will differ; the shapes will not):

```text
inner work: 0.123ms
whole thing took (ms): 0.456
always >= 0: true
```

## How it works underneath

Both stopwatches and console timers are built on the operating system's **steady clock** — in C++ terms, `std::chrono::steady_clock`, the same clock used by the console implementation. "Steady" is the operative property: it advances at a fixed rate, immune to NTP corrections, manual clock sets, and daylight-saving jumps. That immunity is also the limitation: a steady clock knows nothing about calendars, so it can never tell you the date. There is no allocation and no throwing in any of these calls — they are three reads of a clock and a subtraction.

## What monotonic does and does not promise

1. **`elapsed()` is a float.** Milliseconds arrive as a fractional `number` (f64 in native mode). There is deliberately no exact integer width for durations — sub-millisecond precision is *information*, not noise, for short operations.
2. **Monotonic ≠ comparable across machines.** Two stopwatches on the same machine agree; readings shipped to another machine mean nothing. Durations travel; clock readings do not.
3. **No scheduling lives here.** `setTimeout`-style APIs are separate timer facilities, not stopwatch methods. This module measures; it does not wake you later. (For waking on socket readiness, see [I/O readiness](/package-management/03-native-libraries/04-socket-readiness/).)
4. **Restart semantics are total.** `start()` on a running watch discards the old interval entirely. If you need phase-by-phase totals, keep one watch per phase or snapshot `elapsed()` at each boundary yourself.

## API summary

| Member | Signature | In one sentence |
| --- | --- | --- |
| `time.stopwatch()` | `stopwatch(): Stopwatch` | A new, stopped watch reading `0` |
| `sw.start()` | `start(): undefined` | (Re)start from now; discards any old interval |
| `sw.stop()` | `stop(): undefined` | Freeze; stopping a stopped watch is a no-op |
| `sw.elapsed()` | `elapsed(): number` | Milliseconds since start (live, frozen, or `0`); never negative |
| `sw.reset()` | `reset(): undefined` | Stop and zero |
| `console.time(label?)` | `time(label?: string): undefined` | Start the labeled timer (default `default`); same label restarts |
| `console.timeEnd(label?)` | `timeEnd(label?: string): undefined` | Print `label: <ms>ms` and remove; unknown label → stderr note, no throw |

The `std/time` namespace and `Stopwatch` values are closed surfaces: unknown members are compile-time errors.

## Recap

1. Stopwatches measure *how long*; `Date` answers *when*. Never subtract wall-clock readings to time code.
2. `start` (re)starts, `elapsed` reads fractional milliseconds, `stop` freezes, `reset` zeroes.
3. `console.time`/`timeEnd` are the same clock with name tags and printing built in; labels are single-use, and ending an unknown label complains on stderr instead of throwing.
4. Everything here is monotonic — immune to clock adjustments, never negative, and innocent of calendars.

Next: [Readline](./22-readline.md) — reading lines from the keyboard and pipes.
