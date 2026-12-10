---
title: Dates and times
---
## Definition

A **date** in CP3 answers one question: *"which instant is this?"* — a single, precise point on the timeline. Underneath, a `Date` is nothing but a count of **milliseconds since the Unix epoch**. The **epoch** is the agreed starting line: midnight, 1 January 1970, UTC (the worldwide reference time standard — chapter 01 explains why everything here is UTC). Every `Date` is that count, in a named type.

Think of it like a stopwatch that started counting at the epoch and never stopped. `Date.now()` reads the current count. Calendar fields ("year", "month", "day") are just different *readings* of the same count — like reading an odometer as miles or as kilometers. That one picture explains every method in this folder:

- **Creating** (chapter 01): read the count now, parse text into a count, print a count back to text.
- **Reading components** (chapter 02): convert the count into calendar chunks — and the setters that rewrite the count from altered chunks.
- **Arithmetic** (chapter 03): add a duration to the count to get a new `Date`; subtract two counts for elapsed milliseconds.

Two rules to carry through all three chapters:

1. **Everything is UTC.** There is no local-timezone family in CP3: the `getUTC*` methods exist for symmetry with other runtimes and return *exactly* what the plain getters return. A `Date` is an instant, not a place — timezone is a display concern your application owns.
2. **`add*` methods never mutate; `set*` methods always do.** `addDays(n)` returns a *new* `Date` and leaves the receiver untouched. `setDate(n)` rewrites the receiver in place and returns the new timestamp. Mixing these up is the most common trap in this chapter, so every chapter restates which is which.

`Date` itself is a built-in language type. The static constructors (`now`, `fromISOString`, `parse`) are reached through the `std/date` default import; instance methods hang off values. Unknown members are compile-time errors — there is no full JavaScript `Date` API hiding here.

## Step 0: Import

```ts
import Date from "std/date";

const started = Date.now();
```

## The three chapters

1. [Creating dates and formatting](./01-creating-and-formatting.md) — `now()`, `fromISOString(s)`, `parse(s)`, `toISOString()`, `toString()`, `getTime()`, `setTime(ms)`.
2. [Reading and changing components](./02-reading-and-changing-components.md) — the `get*`/`getUTC*` readers and the mutating `set*` setters.
3. [Arithmetic and comparison](./03-arithmetic-and-comparison.md) — `addDays`/`addHours`/`addMinutes`/`addSeconds`, `isBefore`, `isAfter`, `diffMs`.

## Combined example

```ts
import console from "std/console";
import Date from "std/date";

const release = Date.fromISOString("2026-10-30T08:00:00Z");
const deadline = release.addDays(7);
console.log("release:", release.toISOString());
console.log("deadline:", deadline.toISOString()); // 2026-11-06T08:00:00.000Z
console.log("week in ms:", deadline.diffMs(release)); // 604800000
```

Expected output:

```text
release: 2026-10-30T08:00:00.000Z
deadline: 2026-11-06T08:00:00.000Z
week in ms: 604800000
```

## Recap and next step

1. A `Date` is a count of milliseconds since the epoch (1970-01-01T00:00Z) — one instant, always UTC.
2. Calendar fields are readings of that count; `add*` makes new counts, `set*` rewrites the count in place.
3. For *durations* measured by code, use stopwatches ([time](../21-time.md)); `Date` answers *when*, stopwatches answer *how long*.

Next: [Creating dates and formatting](./01-creating-and-formatting.md).
