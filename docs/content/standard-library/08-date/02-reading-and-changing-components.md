---
title: Reading and changing components
---
## Definition

A `Date` is one number (milliseconds since the epoch). Humans, however, think in calendar chunks: year, month, day, hour, minute, second. The **components** are those chunks — the odometer readings of the same underlying count, split by calendar arithmetic.

This chapter teaches both directions:

1. **Readers** (`getFullYear`, `getMonth`, ...): count → chunks. Pure questions; the date never changes.
2. **Setters** (`setFullYear`, `setMonth`, ...): chunks → count, **rewritten in place**. These mutate the receiver — the exact opposite of the `add*` family in chapter 03, which returns fresh dates. Keeping these two families straight is the whole chapter.

Remember the global rules from the [landing page](./index.md): all components are **UTC**, and **months are zero-indexed** (`0` = January) — the JavaScript convention CP3 keeps.

## Step 1: reading the calendar chunks

```ts
const d = Date.fromISOString("2026-10-30T08:15:30Z");
d.getFullYear(); // 2026
d.getMonth();    // 9        (October is month 9 — zero-indexed!)
d.getDate();     // 30       (day of the MONTH)
d.getDay();      // 5        (day of the WEEK: 0 = Sunday; 2026-10-30 is a Friday)
d.getHours();    // 8
d.getMinutes();  // 15
d.getSeconds();  // 30
```

Each getter, in plain words:

| Getter | Answers |
| --- | --- |
| `getFullYear()` | The calendar year (2026) |
| `getMonth()` | Month, **0-indexed**: January `0` … December `11` |
| `getDate()` | Day **of the month** (1–31) — despite the name, it is not "the date" overall |
| `getDay()` | Day **of the week**: `0` = Sunday … `6` = Saturday |
| `getHours()` | Hour of day, UTC (0–23) |
| `getMinutes()` | Minute (0–59) |
| `getSeconds()` | Second (0–59) |
| `getTime()` | The raw millisecond count since the epoch (chapter 01) |

Two points to watch out for:

1. **`getMonth()` is zero-indexed.** October prints as `9`. If you display `getMonth()` directly to humans, add 1 in the display layer — and know you did it.
2. **`getDate()` vs `getDay()`.** Similar names, unrelated questions: day-of-month vs day-of-week. Swapping them yields plausible-looking wrong output — the worst kind.

## Step 2: the UTC twins (identical, by design)

Every reader also exists with a `UTC` infix: `getUTCFullYear`, `getUTCMonth`, `getUTCDate`, `getUTCDay`, `getUTCHours`, `getUTCMinutes`, `getUTCSeconds`.

Because **all CP3 dates are UTC**, each `getUTC*` returns **exactly** the same value as its plain twin. They exist for symmetry with runtimes that offer both families — ported JavaScript code calling `getUTCHours()` works unchanged, and means the same thing. There is no local-timezone behavior hiding behind the plain names to be surprised by.

## Step 3: changing components in place — the `set*` family

```ts
const release = Date.fromISOString("2026-10-30T08:00:00Z");
release.setFullYear(2027);   // rewrites release itself; returns the new timestamp
console.log(release.toISOString()); // 2027-10-30T08:00:00.000Z
```

Step by step:

1. A setter takes the new value for **one** component, recomputes the millisecond count, **mutates the receiver in place**, and returns the new timestamp count.
2. Other components are carried over from the current value (set the year → month/day/time unchanged).

| Setter | Sets (UTC) | Returns |
| --- | --- | --- |
| `setTime(ms)` | the whole count (chapter 01) | new count |
| `setFullYear(year)` | year | new count |
| `setMonth(month)` | month, **0-indexed** | new count |
| `setDate(day)` | day of month | new count |
| `setHours(hour)` | hour | new count |
| `setMinutes(minute)` | minute | new count |
| `setSeconds(second)` | second | new count |

The most common trap, with its correction: writing `const next = release.setDate(15);` expecting a fresh date like `add*` gives you — you actually mutated `release`, and `next` is a *number* (the new count), not a `Date`. If you want the original preserved, use the `add*` family (chapter 03), or clone first — `const copy = Date.fromISOString(release.toISOString());` — and mutate the copy.

Out-of-range component values follow the runtime's calendar normalization (the count is recomputed from parts) — if your application needs strict range validation ("month must be 0–11"), validate before calling; setters are arithmetic, not validators.

## Step 4: one combined example

```ts
import console from "std/console";
import Date from "std/date";

const d = Date.fromISOString("2026-10-30T08:15:30Z");
console.log("year/month/day:", d.getFullYear(), d.getMonth() + 1, d.getDate());
console.log("weekday (0=Sun):", d.getDay(), "== UTC twin:", d.getUTCDay() === d.getDay());

const moved = Date.fromISOString(d.toISOString());
moved.setMonth(0);        // January (0-indexed setting!)
moved.setDate(1);
console.log("moved to:", moved.toISOString());   // 2026-01-01T08:15:30.000Z
console.log("original untouched:", d.getMonth() === 9);
```

Expected output:

```text
year/month/day: 2026 10 30
weekday (0=Sun): 5 == UTC twin: true
moved to: 2026-01-01T08:15:30.000Z
original untouched: true
```

## How it works underneath

Readers convert the millisecond count into a civil date (proleptic Gregorian calendar, floor-division day splitting so pre-epoch instants work) and split the remainder into hour/minute/second. Setters take the current components, replace one, and recompute the count — hence the return of the new timestamp. The `getUTC*` family calls the identical code paths; there is no timezone database consulted anywhere in this module. Widths: in a `"native"` package the component getters/setters' parameters are `i32`, while returned timestamps (`setTime`, setter returns) are `i64`; typescript mode keeps `number` throughout.

## Components are views, not storage

1. **The count is the state; components are derived.** Two dates with equal counts are the same instant regardless of how their components were produced. Comparing instants belongs to counts (`diffMs`, chapter 03), never to field-by-field component equality.
2. **Normalization is calendar math, not validation.** Setters recompute from parts using the runtime's conversion; feeding month 13 or day 32 produces *some* shifted instant per the conversion rules, not an error. Validators live in your code.
3. **No timezone, no DST, no exceptions — by design.** "Add one calendar day" in UTC-land is exactly 86,400,000 ms, which is why `addDays` and `addHours(24)` coincide here (chapter 03). Applications needing civil-time rules in named zones must implement that policy above this module, over `getTime()` counts.

## API summary

| Family | Members | Mutates? |
| --- | --- | --- |
| Readers | `getFullYear`, `getMonth` (0-indexed), `getDate` (day of month), `getDay` (0=Sunday), `getHours`, `getMinutes`, `getSeconds`, `getTime` | No — pure questions |
| UTC twins | `getUTCFullYear`, `getUTCMonth`, `getUTCDate`, `getUTCDay`, `getUTCHours`, `getUTCMinutes`, `getUTCSeconds` | No — identical values (all dates are UTC) |
| Setters | `setTime(ms)`, `setFullYear(y)`, `setMonth(m)` 0-indexed, `setDate(d)`, `setHours(h)`, `setMinutes(m)`, `setSeconds(s)` | **Yes** — rewrite in place, return new count |

## Recap

1. Components are calendar readings of one millisecond count, always UTC.
2. `getMonth` is zero-indexed; `getDate` is day-of-month, `getDay` is day-of-week. The two classic traps.
3. `getUTC*` twins always agree with the plain getters — symmetry, not separate behavior.
4. `set*` mutates in place and returns the new count; `add*` (next chapter) returns new dates. Never expect one to do the other's job.

Next: [Arithmetic and comparison](./03-arithmetic-and-comparison.md).
