---
title: Date
---
A `Date` value represents a single instant in time, stored as milliseconds since the epoch (1 January 1970, UTC). All CP3 dates are UTC: the `getUTC*` getters return the same values as the corresponding `get*` getters. Time zones and daylight-saving adjustments are not represented.

Import it as a default import (the name `Date` is also available as a global; see [global functions](../language-apis/global-functions.md)):

```ts
import Date from "std/date";

const started = Date.now();
```

Values are created with the constructors `new Date()` (the current instant) and `new Date(ms)` (a millisecond count since the epoch; at most one argument), or with the statics `Date.now()` and `Date.fromISOString(s)`. `Date.parse(s)` returns a raw millisecond *count*, not a `Date`. The instance methods fall into two families with opposite effects:

- `set*` **changes the date itself** and hands back the new millisecond count.
- `add*` **leaves the date alone** and hands back a brand-new `Date` moved by the amount.

Widths: in a `"native"` project, millisecond counts (`getTime`, `setTime`, `parse`, `diffMs`, and what setters return) are `i64`, and calendar pieces (year, month, …, the calendar setter parameters and the `add*` steps) are `i32`; in a `"typescript"` project they are all `number`. The tables below use the `i64` spelling for millisecond counts. Learn the details in the [date guide](/standard-library/08-date/); use this page as a quick lookup afterwards. `"std/date/types"` publishes the `Date` name for type positions.

## Making dates (static members)

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new Date()` / `new Date(ms)` | `new Date(): Date` · `new Date(ms: number): Date` | No argument (current instant), or one millisecond count since the epoch | `Date` | Constructing a `Date` directly: no argument gives the current instant, one argument gives that instant. More than one argument is an arity error. |
| `now` | `now(): Date` | — | `Date` | The current date and time, right now. |
| `fromISOString` | `fromISOString(s: string): Date` | An ISO-8601 text like `"2026-01-15T10:30:00Z"` | `Date` | Parses the text into a `Date`. Text outside the accepted ISO-8601 subset (a missing offset means UTC) yields the epoch (`1970-01-01T00:00:00Z`) — parsing never throws and never produces an invalid date, so validate untrusted text yourself if silent epoch dates are unacceptable. |
| `parse` | `parse(s: string): i64` | An ISO-8601 text | `i64` | Parses the text into a raw millisecond count since the epoch (a plain number, *not* a `Date`). Unparseable text yields `0`, by the same rule as `fromISOString`. |

## Reading a date (instance getters)

The zero-argument getters below may also be read as properties without calling them (`d.getTime` and `d.getTime()` give the same value); in a `"native"` project the calendar getters then read as `i32`.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `toISOString` | `toISOString(): string` | — | `string` | The date written out as ISO-8601 text — safe to store and read back with `fromISOString`. |
| `toString` | `toString(): string` | — | `string` | A human-readable version for showing people. |
| `getTime` | `getTime(): i64` | — | `i64` | Milliseconds since the epoch — the date's raw count. |
| `getFullYear` | `getFullYear(): number` | — | `number` | The calendar year (e.g. 2026). |
| `getMonth` | `getMonth(): number` | — | `number` | The month, counted from **0** (0 is January, 11 is December). Months are zero-based. |
| `getDate` | `getDate(): number` | — | `number` | The day of the month (1–31). |
| `getDay` | `getDay(): number` | — | `number` | The day of the week (0 is Sunday, 6 is Saturday). |
| `getHours` | `getHours(): number` | — | `number` | The hour of the day (0–23, UTC). |
| `getMinutes` | `getMinutes(): number` | — | `number` | The minute of the hour (0–59, UTC). |
| `getSeconds` | `getSeconds(): number` | — | `number` | The second of the minute (0–59, UTC). |
| `getUTCFullYear` / `getUTCMonth` / `getUTCDate` / `getUTCDay` / `getUTCHours` / `getUTCMinutes` / `getUTCSeconds` | `(): number` | — | `number` | The same answers as the getters above — CP3 dates are always UTC, so both spellings agree. |

## Changing a date in place (`set*` family)

Each of these rewrites the date itself and returns the new millisecond count (`number` in a `"typescript"` project).

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `setTime` | `setTime(ms: i64): i64` | A millisecond count since the epoch | `i64` | Sets the whole date from a raw count. |
| `setFullYear` | `setFullYear(year: number): i64` | The year | `i64` | Changes the year (UTC), keeping the rest. |
| `setMonth` | `setMonth(month: number): i64` | The month, 0-based (0 is January) | `i64` | Changes the month (UTC). |
| `setDate` | `setDate(day: number): i64` | The day of the month | `i64` | Changes the day (UTC). |
| `setHours` | `setHours(hour: number): i64` | The hour (0–23) | `i64` | Changes the hour (UTC). |
| `setMinutes` | `setMinutes(minute: number): i64` | The minute (0–59) | `i64` | Changes the minute (UTC). |
| `setSeconds` | `setSeconds(second: number): i64` | The second (0–59) | `i64` | Changes the second (UTC). |

There are no separate `setUTC*` setters (`setUTCFullYear`, `setUTCMonth`, `setUTCDate`, `setUTCHours`, `setUTCMinutes`, `setUTCSeconds`): the plain setters above already operate in UTC, because every `Date` is UTC.

## Moving and comparing (the `add*` family — original untouched)

Each step may be negative; fractional steps (in a `"typescript"` project) are rounded to the nearest millisecond. A day is exactly 86,400,000 ms — there is no daylight-saving adjustment anywhere in this module.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `addDays` | `addDays(n: number): Date` | Days to move (negative moves back) | `Date` | A **new** date `n` days later; this date is unchanged. No copying needed — safe to chain. |
| `addHours` | `addHours(n: number): Date` | Hours to move | `Date` | A new date `n` hours later. |
| `addMinutes` | `addMinutes(n: number): Date` | Minutes to move | `Date` | A new date `n` minutes later. |
| `addSeconds` | `addSeconds(n: number): Date` | Seconds to move | `Date` | A new date `n` seconds later. |
| `isBefore` | `isBefore(other: Date): boolean` | Another date | `boolean` | Yes if this date is earlier than the other. |
| `isAfter` | `isAfter(other: Date): boolean` | Another date | `boolean` | Yes if this date is later than the other. |
| `diffMs` | `diffMs(other: Date): i64` | Another date | `i64` | This date's count minus the other's, in milliseconds. Negative when this date is earlier. This is the way to measure elapsed time between two dates. |

Calendar pieces are not durations — "one month later" is a calendar question, not a fixed number of milliseconds; use `diffMs` for honest elapsed time.

Behavior details: [date guide](/standard-library/08-date/)
