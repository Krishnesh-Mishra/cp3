---
title: Creating dates and formatting
---
## Definition

You can get a `Date` in exactly three honest ways: **right now** (ask the machine's clock), **from text** (parse an ISO-8601 timestamp string someone handed you), or **from a count** (milliseconds since the epoch — the raw material under every `Date`, set via `setTime`). And you turn a `Date` back into text with `toISOString()` (the machine-readable spelling) or `toString()` (the human-friendly one). That round-trip — text → count → text — is this chapter.

Recall from the [landing page](./index.md): a `Date` is milliseconds since 1970-01-01T00:00Z, always UTC.

## Step 1: right now — `Date.now()`

```ts
import Date from "std/date";

const started = Date.now();
```

`Date.now()` returns a `Date` for the current instant, read once from the system (wall) clock. "Wall clock" means the clock that shows the calendar date — the one humans and NTP corrections can move. That is correct for *when* questions (logging, deadlines, expiry). For measuring *how long your code took*, reach for a stopwatch ([time](../21-time.md)) instead — subtracting wall-clock readings can produce nonsense when the clock is adjusted between reads.

## Step 2: from text — `Date.fromISOString(s)`

```ts
const release = Date.fromISOString("2026-10-30T08:00:00Z");
```

Accepted spellings (a strict ISO-8601 subset), step by step:

1. A date: `YYYY-MM-DD`.
2. Optionally `T` followed by a time `HH:MM`, optionally with `:SS`, optionally with `.fff` fractional seconds.
3. Optionally a zone: `Z` (UTC) or an offset `+HH:MM` / `-HH:MM`. **A missing offset means UTC.**

So `"2026-10-30"`, `"2026-10-30T08:00"`, `"2026-10-30T08:00:00Z"`, and `"2026-10-30T10:00:00+02:00"` (which is 08:00 UTC) are all valid and all mean precise instants.

### The behavior that surprises everyone: bad text becomes the epoch

Here is the source-verified semantics, stated plainly because it differs from what JavaScript programmers expect: **anything that does not match the accepted subset parses as the epoch** — midnight, 1 January 1970 UTC. It does not throw, and it does not produce `NaN`. The design decision (recorded in the runtime) is that a throwing parse form would abort uncaught programs; the trade-off is that bad input silently becomes 1970.

Consequence: `Date.fromISOString("next tuesday")` does not complain — it returns the epoch, which then sorts before everything and formats as a perfectly respectable 1970 timestamp. If your application cannot tolerate silent epoch dates, **validate the text shape yourself before parsing** (check it matches the expected pattern), or sanity-check the result (a release date in 1970 is a smell worth asserting on). Do not build "optional date" logic on top of parse failure, because there is no failure signal.

## Step 3: the numeric twin — `Date.parse(s)`

```ts
const ms = Date.parse("2026-10-30T08:00:00Z"); // milliseconds since the epoch
```

`parse(s)` does exactly what `fromISOString` does, then hands you the raw count instead of the `Date` wrapper. Same accepted spellings, same bad-input rule: unparseable text yields the epoch count (`0`), never `NaN` — CP3's `Date.parse` cannot produce `NaN` because there is no invalid-`Date` state to encode. Use it when you need the number (storage, comparison arithmetic); use `fromISOString` when you need the `Date` and its methods.

## Step 4: back to the count — `getTime()` and `setTime(ms)`

```ts
const release = Date.fromISOString("2026-10-30T08:00:00Z");
const count = release.getTime(); // e.g. 1793347200000
release.setTime(0);              // rewind this same Date to the epoch; returns 0
```

1. **`getTime()`** reads the raw millisecond count — the single source of truth every other method derives from.
2. **`setTime(ms)`** rewrites the receiver *in place* to the given count and returns the new count. This is a setter (mutating family — see chapter 02), unlike the `add*` methods in chapter 03 which return fresh dates.

Widths: in a `"typescript"` package these are `number`; in a `"native"` package the counts are `i64` (`setTime` both takes and returns the timestamp width).

## Step 5: to text — `toISOString()` and `toString()`

```ts
const d = Date.fromISOString("2026-10-30T08:00:00Z");
d.toISOString(); // "2026-10-30T08:00:00.000Z"
d.toString();    // "2026-10-30T08:00:00Z"
```

1. **`toISOString()`** — the JavaScript spelling `YYYY-MM-DDTHH:MM:SS.sssZ` (always with the `.sss` millisecond tail). This is *the* serialization format: stable, sortable, universally parseable. Use it whenever a date leaves your program (logs, files, JSON, wire protocols).
2. **`toString()`** — the same instant without the millisecond tail (`YYYY-MM-DDTHH:MM:SSZ`), meant for human eyes. It is *not* a promised serialization format: acceptable for display, never assume a receiving system parses it (use `toISOString()` for anything machine-read).

Common pitfall: persisting `toString()` output and later feeding it to `fromISOString`, then blaming the parser. The contract is: store `toISOString()`, display `toString()`.

## Step 6: one combined example

```ts
import console from "std/console";
import Date from "std/date";

const parsed = Date.fromISOString("2026-10-30T10:00:00+02:00");
console.log(parsed.toISOString());     // 2026-10-30T08:00:00.000Z (offset applied)
console.log(Date.parse("2026-10-30T08:00:00Z") === parsed.getTime()); // true

const excused = Date.fromISOString("not a date");
console.log(excused.toISOString());    // 1970-01-01T00:00:00.000Z — the epoch fallback

const mutable = Date.now();
mutable.setTime(0);
console.log(mutable.toISOString());    // 1970-01-01T00:00:00.000Z
```

Expected output:

```text
2026-10-30T08:00:00.000Z
true
1970-01-01T00:00:00.000Z
1970-01-01T00:00:00.000Z
```

## How it works underneath

A `Date` value is one `i64` count of milliseconds since the epoch. `now()` converts the system clock's current count to milliseconds. `fromISOString`/`parse` run a strict parser for the documented subset (date, optional `T` time with optional seconds/fraction, optional `Z` or `±HH:MM` offset, missing offset = UTC) and — per the recorded runtime decision — return the epoch count (`0`) for anything that does not match. `toISOString` formats the count back through proleptic-Gregorian calendar math (the calendar extended backward/forward uniformly, no historical Julian switchovers); `toString` is the same formatter without the fractional tail. `setTime` overwrites the count in place.

## Epoch fallback and calendar honesty

1. **The epoch fallback is a design trade-off, not an oversight.** Throwing parsers abort uncaught programs; epoch parsers silently misdate. CP3 chose the latter in the runtime and documents it here so you compensate at *your* boundary: validate untrusted timestamp text (pattern check) before parsing, and treat "exactly the epoch" results from user data as suspicious by default.
2. **All dates are UTC — including the plain getters.** There is no process-local timezone shifting, which keeps tools deterministic across machines (the recorded decision). If your application needs local display, that conversion is application policy layered on `getTime()` counts, not a `Date` feature.
3. **Fractional input precision:** times accept `.fff` (milliseconds); finer fractions in input text are outside the documented subset grammar — do not expect microsecond capture via parsing.
4. **Pre-epoch instants work:** negative counts format correctly (1969 dates exist). Calendar math handles negative day counts via floor division in the runtime.

## API summary

| Member | Signature | In one sentence |
| --- | --- | --- |
| `Date.now` | `now(): Date` | Current instant from the wall clock |
| `Date.fromISOString` | `fromISOString(s: string): Date` | Parse the ISO subset; bad text → epoch (never throws) |
| `Date.parse` | `parse(s: string): number` | Same parse, returns the millisecond count; bad text → `0` |
| `getTime` | `getTime(): number` (`i64` native) | Milliseconds since the epoch |
| `setTime` | `setTime(ms: number): number` | Rewrite in place; returns the new count |
| `toISOString` | `toISOString(): string` | `YYYY-MM-DDTHH:MM:SS.sssZ` — the serialization spelling |
| `toString` | `toString(): string` | `YYYY-MM-DDTHH:MM:SSZ` — for human eyes |

## Recap

1. Three doors in: `now()` (wall clock), `fromISOString(s)` (strict ISO subset; missing offset = UTC), `parse(s)` (same, as a count).
2. Bad text parses as the **epoch** — never throws, never `NaN`. Validate untrusted text yourself.
3. `getTime()`/`setTime(ms)` expose and rewrite the raw count; `setTime` mutates in place.
4. Serialize with `toISOString()`; display with `toString()`. Never persist the display spelling.

Next: [Reading and changing components](./02-reading-and-changing-components.md).
