---
title: Counting, grouping, tracing, and tables
---
## Definition

During debugging, diagnostic output is inserted at selected points in a running program: counters that record how often a point is reached, groups that indent related output, and a table that lists values in rows. The helpers in this chapter provide these forms directly.

None of them affects program logic. Delete them all and the program behaves identically — that is the point of a debugging echo.

## Step 1: `count` and `countReset` — self-tallying notes

```ts
console.count("hits"); // hits: 1
console.count("hits"); // hits: 2
console.count();       // default: 1
```

Step by step:

1. Each call increments the counter for its **label** (default label: `default`).
2. It prints `label: N` to standard output, where N is the new count — the increment happens *before* printing, so the first call says `1`.

```ts
console.countReset("hits");
console.count("hits"); // hits: 1 again
```

`countReset(label?)` erases that label's counter; the next `count` starts again at `1`. Counters are per-label and independent: `hits` and `default` never interfere. A handy use: sprinkle `console.count("loop")` inside a suspicious loop, run, and read the final tally without adding a variable, an increment, and a print yourself.

## Step 2: `group` and `groupEnd` — indenting a passage

```ts
console.group("outer");
console.group("inner");
console.log("deep");
console.groupEnd();
console.log("less deep");
console.groupEnd();
console.log("back to normal");
```

Expected output:

```text
outer
  inner
    deep
  less deep
back to normal
```

How it works, in plain words:

1. `group(...args)` prints its arguments (like `log`), then **opens a group**: every following standard-output line gains two extra leading spaces.
2. Groups nest: opening two groups indents by four spaces.
3. `groupEnd()` closes the innermost open group, removing two spaces. It never goes below zero indent — extra `groupEnd()` calls are harmless no-ops rather than errors. (Forgiveness here is deliberate: cleanup code at odd indent depths should not crash your debug session.)

Common pitfall: forgetting `groupEnd` and wondering why the rest of the program prints indented. The indent is *state*, not scope — closer confusion is yours to tidy.

## Step 3: `dir` and `trace` — quick looks

```ts
console.dir({ a: 1 });       // prints the value like log: { a: 1 }
console.trace("checkpoint"); // Trace: checkpoint
```

1. **`dir(value)`** prints a value exactly the way `log` would — including objects in field order. Inspection-depth options are ignored in v0.2: it is a plain look, not a deep inspector.
2. **`trace(...args)`** prints `Trace: ` followed by the space-joined arguments. Honest limit: **no stack trace is printed** in v0.2 — it is a labeled checkpoint line, not a call-stack dump. Treat it as `log` with a `Trace:` prefix and no pretense.

## Step 4: `table` — lining rows up

```ts
console.table(["a", 2, true]);
console.table({ name: "ada", score: 9 });
```

Expected output for the array form:

```text
(index) (value)
0 a
1 2
2 true
```

And for an object literal, one `key value` line per field, in insertion order:

```text
name ada
score 9
```

Rules: arrays print an `(index) (value)` header then one `i value` line per element; object literals print `key value` lines with no header. Only formattable elements are supported — the same values `log` can print. This is a simplified listing, not a bordered spreadsheet: no column alignment, no JSON quoting games.

## Step 5: one combined example

```ts
import console from "std/console";

console.group("boot");
console.count("steps");
console.log("config loaded");
console.count("steps");
console.groupEnd();
console.table(["alpha", "beta"]);
console.trace("boot finished");
console.countReset("steps");
console.count("steps");
```

Expected output:

```text
boot
  steps: 1
  config loaded
  steps: 2
(index) (value)
0 alpha
1 beta
Trace: boot finished
steps: 1
```

## How it works underneath

`count` keeps a per-label integer in a process-wide map; `countReset` erases the label. `group`/`groupEnd` maintain one indent-depth counter: each open group adds two spaces to every subsequent stdout line (stderr is not indented — groups are stdout-only by design). `dir` shares `log`'s formatter; `trace` prepends `Trace: `; `table` walks the array's indexes or the object's fields in order, rendering each element with the same printable rules.

## Timers as stopwatches

`console.time(label?)` / `console.timeEnd(label?)` belong to this family of echoes, but they measure *time* rather than counts — so they are taught with the [time chapter](../21-time.md), where the monotonic-clock reasoning lives. The short version: `time` (re)starts a labeled monotonic timer, `timeEnd` prints `label: <ms>ms` and removes it, and ending a never-started label writes `Timer "label" does not exist` to stderr. Same label-restarts semantics as `count`'s cousin `start()`.

## API summary

| Member | Effect |
| --- | --- |
| `count(label?)` | Increment per-label counter (default `default`), print `label: N` |
| `countReset(label?)` | Erase the label's counter |
| `group(...args)` | Print args, then indent following stdout lines by two spaces |
| `groupEnd()` | Close innermost group; never below zero |
| `dir(value)` | Print like `log` (objects in field order); no depth options in v0.2 |
| `trace(...args)` | Print `Trace: ...`; no stack in v0.2 |
| `table(rows)` | `(index) (value)` lines for arrays; `key value` lines for objects |

## Recap

1. `count` tallies per label (first call prints `1`); `countReset` forgets the label.
2. `group` prints and indents; nesting adds two spaces each; `groupEnd` pops one, forgiving extras.
3. `dir` is a plain look; `trace` is a `Trace:` checkpoint with no stack in v0.2.
4. `table` lists indexes or keys — simple lines, no spreadsheet dressing.

Next: [Reading lines and keys](./03-input.md).
