---
title: Uptime, memory, and high-resolution time
---
## Definition

Three different instruments, all answering "how is my process doing?":

1. **`uptime()`** — "how long have I been alive?" Seconds since the program started, on a clock that never jumps backward.
2. **`memoryUsage()`** — "how much memory am I holding right now?" One honest number (`rss`) plus four always-zero fields kept for shape compatibility. Explained fully below, because the zeros confuse everyone the first time.
3. **`hrtime()`** — "what does the fine-grained clock say right now?" A `[seconds, nanoseconds]` pair from a monotonic origin — the raw material for measuring tiny intervals precisely.

The word **monotonic** means the clock only moves forward at a steady rate: clock corrections, daylight-saving jumps, and humans resetting the date cannot move it. That property is what makes all three safe for duration math. (For full stopwatch ergonomics, see [time](../21-time.md); this chapter is the process module's own instruments.)

## Step 1: how long you have been alive — `process.uptime()`

```ts
process.uptime(); // seconds since program start, fractional (f64 in native mode)
```

One call, one number: seconds elapsed since your process began. Because the clock is monotonic, the answer is never negative and never jumps. Use it for "running for X seconds" log lines and coarse lifetime checks. For measuring *your code's* intervals, prefer the stopwatch in [`std/time`](../21-time.md) — `uptime` answers about the process, not about a task.

## Step 2: how much memory you hold — `process.memoryUsage()`

```ts
const usage = process.memoryUsage();
console.log(`rss: ${usage.rss} bytes`);
```

The result has exactly five fields:

| Field | Meaning |
| --- | --- |
| `rss` | Resident set size — the real physical memory this process occupies, in bytes |
| `heapTotal` | Always `0` — CP3 has no managed heap to report |
| `heapUsed` | Always `0` — same reason |
| `external` | Always `0` — not tracked by CP3 |
| `arrayBuffers` | Always `0` — not tracked by CP3 |

Plain-words reading: `rss` is the honest answer ("my process really holds this many bytes of RAM right now"). The other four exist so the result *matches the Node shape* — programs ported from Node that read `.rss` keep working, and programs reading heap fields get `0` (truthful: there is no managed heap whose size could be reported). Common pitfall: logging `heapUsed` and panicking that it "never grows". It cannot grow; nothing is being measured there. Watch `rss` instead.

## Step 3: the fine clock — `process.hrtime()`

```ts
const start = process.hrtime();
doWork();
const [sec, nanoseconds] = process.hrtime();
console.log(`elapsed: ${sec}s ${nanoseconds}ns`);
```

Step by step:

1. `hrtime()` returns `[seconds, nanoseconds]` — two whole numbers (in a native package, `[i64, i64]`) read from a monotonic clock whose origin is **unspecified**: some arbitrary past instant. The absolute values are meaningless alone.
2. The meaningful operation is **subtraction**: read, do work, read again, subtract part-wise (seconds with seconds, nanoseconds with nanoseconds, borrowing a second when the nanosecond part wraps). That is how you time an interval with nanosecond-flavored resolution without any stopwatch object.

Common errors:

- **Treating the reading as a date.** It is not "seconds since midnight" or "since epoch" — the origin is unspecified and differs meaninglessly between readings' contexts. Only differences matter.
- **Subtracting dates instead.** `Date.now()` twice can go backwards when the wall clock is corrected; `hrtime` differences cannot. For durations, this (or [`std/time`](../21-time.md)) is the right tool.

`doWork()` in the example above stands for whatever code you are timing; in real code it is simply the statements between the two reads.

## Step 4: one combined example

```ts
import console from "std/console";
import process from "std/process";

console.log("alive for seconds:", process.uptime());

const usage = process.memoryUsage();
console.log("rss bytes:", usage.rss);
console.log("heap fields (always 0):", usage.heapTotal, usage.heapUsed);

const start = process.hrtime();
const now = process.hrtime();
console.log("second reading >= first (sec):", now[0] >= start[0]);
```

Expected output shape (numbers vary; the zero line does not):

```text
alive for seconds: 0.0...
rss bytes: <a positive byte count>
heap fields (always 0): 0 0
second reading >= first (sec): true
```

## How it works underneath

`uptime` and `hrtime` read the operating system's monotonic/steady clock; `memoryUsage().rss` asks the OS for this process's resident set size. The four zero fields are constants, not measurements — there is no managed heap, external-buffer accounting, or ArrayBuffer registry in CP3 to interrogate. Widths: in typescript mode everything is `number`; in native mode `uptime()` is `f64` and `hrtime()` is `[i64, i64]`, so no precision is lost passing through floats.

## Which clock for which job

1. **`uptime()`** — process-level lifetime, log lines, "restart if older than…" policies. Coarse and honest.
2. **`hrtime()`** — raw interval arithmetic with integer parts, benchmark harnesses, anything needing `[sec, ns]` decomposition (e.g. formatting durations, feeding other APIs).
3. **[`std/time` stopwatch](../21-time.md)** — ergonomic start/stop/elapsed in fractional milliseconds; the default choice for timing *your* operations.
4. **[`Date`](../08-date/)** — `Date.now()`/timestamps only, for *when* questions; never subtract wall-clock readings for durations.
5. **RSS is a snapshot.** It moves as the process allocates; sample it at boundaries (startup, after a phase) rather than treating one reading as a property of the code.

## API summary

| Member | Returns | In one sentence |
| --- | --- | --- |
| `uptime()` | `number` (`f64` native) | Seconds since process start, monotonic |
| `memoryUsage()` | `MemoryUsage` | `rss` is real bytes; the four heap/external fields are always `0` |
| `hrtime()` | `[number, number]` (`[i64, i64]` native) | Monotonic `[seconds, nanoseconds]`; only differences matter |

## Recap

1. `uptime()` = process lifetime in seconds, never jumping.
2. `memoryUsage().rss` is the one real memory number; heap fields are structural zeros because CP3 has no managed heap.
3. `hrtime()` gives `[sec, ns]` from an unspecified origin — subtract two readings to time intervals; never read it as a date.

Back to the [process landing page](./index.md), or continue the course with the [file system chapter](../04-fs/).
