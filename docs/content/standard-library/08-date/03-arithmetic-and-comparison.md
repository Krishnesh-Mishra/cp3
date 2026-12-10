---
title: Arithmetic and comparison
---
## Definition

Dates become useful when you can **move** them ("one week after release") and **compare** them ("is the deadline before the launch?"). This chapter teaches the moving verbs and the comparison verbs.

The moving verbs — `addDays`, `addHours`, `addMinutes`, `addSeconds` — share one defining property, opposite to chapter 02's setters:

> **`add*` returns a brand-new `Date`. The receiver is never touched.**

That immutability is deliberate (recorded in the runtime): the original instant stays available for comparison, logging, or sharing without surprise mutation through aliases. Chain them freely: `start.addDays(1).addHours(2)` means "tomorrow, plus two hours" as one new value.

## Step 1: the four movers — `addDays(n)`, `addHours(n)`, `addMinutes(n)`, `addSeconds(n)`

```ts
const start = Date.fromISOString("2026-10-30T08:00:00Z");
const later = start.addDays(1).addHours(2);
console.log("start:", start.toISOString()); // unchanged!
console.log("later:", later.toISOString()); // 2026-10-31T10:00:00.000Z
```

Step by step:

1. Each `add*` takes a count `n` (which may be negative, or fractional) measured in its unit.
2. It computes a **new** count: receiver's count plus `n` units in milliseconds, rounded to the nearest millisecond (so fractional steps stay deterministic — the cases pin whole units, and the rounding rule makes fractional ones well-defined).
3. It returns a new `Date` wrapping that count. The receiver's count is untouched.

Units, exactly: a day is 86,400,000 ms (24 × 60 × 60 × 1000) — in UTC-land, with no daylight-saving anywhere in this module, "add one day" and "add 24 hours" always coincide. Negative `n` moves backward symmetrically.

Common pitfall: assuming `addDays` mutates (like `setDate` does). `start.addDays(1);` with the result discarded changes *nothing* — a silent no-op that has wasted many debugging hours. Assign the result, or chain it.

## Step 2: ordering — `isBefore(other)` and `isAfter(other)`

```ts
release.isBefore(deadline); // release < deadline → true
deadline.isAfter(release);  // deadline > release → true
```

1. `isBefore(other)` asks "is this instant strictly earlier than `other`?"
2. `isAfter(other)` asks the mirror question.
3. Equal instants: both answers are `false` (strict comparisons — "before" excludes "at the same time"). There is no `isEqual` verb; equality is `a.getTime() === b.getTime()`, or `diffMs` returning `0`.

## Step 3: distance — `diffMs(other)`

```ts
const elapsed = tomorrow.diffMs(release);
console.log(release.toISOString(), elapsed); // 86400000 for exactly one day
```

`diffMs(other)` returns **this minus other**, in milliseconds: `a.diffMs(b)` is negative when `a` is earlier. Because both operands are exact integer millisecond counts, the difference is **exact** — no floating-point drift, ever (widths: `i64` in native mode, `number` in typescript mode).

use `diffMs` for elapsed-time math ("how many ms until the deadline?": `deadline.diffMs(now)`). Never compute durations by subtracting calendar components (year − year, month − month...) — months have different lengths and components wrap; the count subtraction is the only honest arithmetic.

## Step 4: one combined example

```ts
import console from "std/console";
import Date from "std/date";

const release = Date.fromISOString("2026-10-30T08:00:00Z");
const deadline = release.addDays(7);
const tooEarly = release.addHours(-1);

console.log("original preserved:", release.toISOString());
console.log("deadline:", deadline.toISOString());
console.log("week in ms:", deadline.diffMs(release));
console.log("1h before release is before:", tooEarly.isBefore(release));
console.log("deadline after release:", deadline.isAfter(release));
console.log("same instant equal via diff:", release.diffMs(release) === 0);
```

Expected output:

```text
original preserved: 2026-10-30T08:00:00.000Z
deadline: 2026-11-06T08:00:00.000Z
week in ms: 604800000
1h before release is before: true
deadline after release: true
same instant equal via diff: true
```

## How it works underneath

Each mover converts `n` to milliseconds (day = 86,400,000; hour = 3,600,000; minute = 60,000; second = 1,000), rounds the product to the nearest millisecond, adds it to the receiver's count, and wraps the sum in a new `Date` — the receiver's count is never written. Comparisons and `diffMs` operate directly on the integer counts, which is why they are exact and timezone-free. No calendar conversion happens in this chapter at all: days here are fixed-length durations, not civil recurrences (a subtlety, next).

## Durations vs calendar recurrences

1. **`addDays` here is a duration, not a calendar rule.** In CP3's all-UTC world the distinction is invisible (every day is 24 h), but the moment your application needs "same wall time in a named timezone across a DST jump", that policy is *yours* to layer over counts — this module deliberately contains no timezone database.
2. **Fractional steps round to the nearest millisecond.** `addSeconds(0.5)` moves 500 ms exactly; `addDays(0.1)` moves 8,640,000 ms — the rounding rule (nearest ms) keeps every result reproducible instead of float-drifting.
3. **For code durations, prefer stopwatches.** `diffMs` between two `Date.now()` readings measures wall-clock gaps, which clock adjustments can distort. Measure *code* with [`std/time`](../21-time.md) or `process.hrtime()`; measure *instants* with this chapter.
4. **Chaining is the composition style.** `d.addDays(1).addHours(-2).addMinutes(30)` reads left-to-right as timeline prose — use it, and keep the base date variable for comparisons.

## API summary

| Member | Signature | In one sentence |
| --- | --- | --- |
| `addDays` | `addDays(n: number): Date` | New Date `n` days later (negative = earlier); receiver untouched |
| `addHours` | `addHours(n: number): Date` | New Date `n` hours shifted |
| `addMinutes` | `addMinutes(n: number): Date` | New Date `n` minutes shifted |
| `addSeconds` | `addSeconds(n: number): Date` | New Date `n` seconds shifted; fractional steps round to nearest ms |
| `isBefore` | `isBefore(other: Date): boolean` | Strictly earlier? |
| `isAfter` | `isAfter(other: Date): boolean` | Strictly later? |
| `diffMs` | `diffMs(other: Date): number` (`i64` native) | This count minus other's, in ms; exact |

## Recap

1. `add*` returns new dates and never mutates — assign or chain the result, or nothing happens.
2. A day is exactly 86,400,000 ms here: no DST, no calendars, all UTC.
3. `isBefore`/`isAfter` are strict; equality is `diffMs(...) === 0`.
4. `diffMs` is exact integer subtraction of counts — the only honest duration arithmetic between instants.
5. Code durations belong to stopwatches; instants belong here.

Back to the [dates landing page](./index.md).
