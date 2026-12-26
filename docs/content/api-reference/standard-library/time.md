---
title: Time
---
`std/time` measures elapsed time with a monotonic clock. Because the clock advances steadily and is unaffected by system-clock adjustments, measurements remain valid when the wall clock changes; contrast [Date](./date.md), which represents wall-clock time.

Bring it in with a default import:

```ts
import time from "std/time";
```

The full treatment is in the [time guide](/standard-library/21-time); this page is a lookup table.

## Members

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `time.stopwatch` | `stopwatch(): Stopwatch` | — | `Stopwatch` | Makes a fresh stopwatch, currently stopped with elapsed time 0. (There is no `new Stopwatch()` spelling — this factory is the way in.) |
| `sw.start` | `start(): undefined` | — | `undefined` | Starts the watch from now, throwing away any previously accumulated time. Calling it on a running watch simply restarts it. |
| `sw.stop` | `stop(): undefined` | — | `undefined` | Freezes the reading: later `elapsed()` calls return the same frozen value every time. Stopping an already-stopped watch does nothing. |
| `sw.elapsed` | `elapsed(): f64` | — | `f64` | Milliseconds since `start()`, with fractions. While running it is the live interval; after `stop()` the frozen value; before the first `start()` it is `0`. Never negative. |
| `sw.reset` | `reset(): undefined` | — | `undefined` | Stops the watch and zeroes the elapsed time. |

`setTimeout`/`setInterval`/`setImmediate` are separate timer APIs (see [global functions](../language-apis/global-functions.md)) — they *schedule* work, whereas a stopwatch only *measures* it, and `std/time` has no scheduling at all. The namespace and `Stopwatch` values are closed (an undocumented member is a compile-time error), and no method allocates or throws.

## `console.time` / `console.timeEnd`

The console provides named timers for diagnostic output (see [Console](./console.md)). They run on the same monotonic clock:

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `console.time` | `time(label?: string): undefined` | A label (default `"default"`) | `undefined` | Starts (or restarts) the stopwatch under that label. Nothing prints yet. |
| `console.timeEnd` | `timeEnd(label?: string): undefined` | A label (default `"default"`) | `undefined` | Prints `label: <ms>ms` (milliseconds, three decimals) to the normal output and removes the label. For a label never started, it prints nothing there and instead writes `Timer "label" does not exist` to the error output. |

Neither clock is ever moved by the wall clock; use [Date](./date.md) for wall-clock time and `process.hrtime()` (see [Process](./process.md)) for raw monotonic readings.

Behavior details: [time guide](/standard-library/21-time)
