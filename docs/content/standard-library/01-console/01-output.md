---
title: Printing output
---
## Definition

Output is written through two channels. **Standard output** carries regular results, progress messages, and answers. **Standard error** is reserved for warnings and failures. The separation allows the two channels to be redirected independently: results can be saved to a file while error messages remain on the terminal.

This chapter teaches the five speaking verbs. Four take any number of arguments, join them with single spaces, and end the line with a newline. The fifth, `assert`, speaks only when something is wrong.

## Step 1: `log` and `info` — the normal voice

```ts
console.log("loaded", 3, true);
console.info("Listening on", 8080);
```

Expected output:

```text
loaded 3 true
Listening on 8080
```

Step by step:

1. Each argument is rendered as printable text.
2. Arguments are separated by one space.
3. A newline ends the call.

`log` and `info` are identical in behavior — `info` is a naming convenience for messages you think of as "information", using the same stream. Neither throws; neither ends the program.

### How values are rendered (the printable rules)

Knowing how your values will *look* prevents half of all console confusion:

- A **string** at top level prints as itself, unquoted: `console.log("hi")` shows `hi`, not `"hi"`.
- A **f64** prints in standard decimal form; `true`/`false` print as words; `null` prints `null`; `undefined` prints `undefined`.
- An **array** prints as `[1, 2, 3]` — elements separated by `, `. Strings *inside* an array are single-quoted (JS-style), so `["a", "b"]` prints `['a', 'b']` with escapes for newlines, tabs, backslashes, and quotes.
- An **object** prints as `{ a: 1, b: 2 }` in field (insertion) order; an empty object prints `{}`.
- A **class instance** may define `toString(): string` to choose its own appearance; otherwise its fields print.

Common pitfall: assuming this rendering is JSON. It is close in shape but not identical — quoted strings, `undefined` handling, trailing details differ. When output must be *valid JSON* (for another program to parse), serialize deliberately with [`std/json`](../09-json/) instead of hoping `log` output round-trips.

## Step 2: `warn` and `error` — the error channel

```ts
console.warn("Using the default configuration");
console.error("Could not open the input file");
```

Both write to **standard error** with a trailing newline: perfect for "heads up" and "something broke" messages that should stay visible even when normal output is redirected to a file. Neither throws and neither terminates the process — they are bells, not stop signs. If the situation must stop the program, throw (see [errors](/language/11-error-handling/01-throwing-and-catching-errors)) after ringing.

## Step 3: `assert` — speak only when wrong

```ts
console.assert(port > 0, "port must be positive, got", port);
```

`console.assert(condition, ...args)` does exactly one thing: **if `condition` is false**, it writes `Assertion failed: ` followed by the rendered arguments to standard error (or just `Assertion failed` when no arguments are given). If the condition is true, it writes nothing at all.

Two points to watch out for:

1. **`assert` never stops the program.** It does not throw and does not exit; it only reports. If a failed condition must halt execution, check it explicitly with `if (...) { throw ... }`.
2. **It is not a test framework.** There is no counting, no summary, no failure exit code. For real program guards, write the `if`.

## Step 4: one combined example

```ts
import console from "std/console";

const port = 8080;
console.log("starting on", port, [1, 2, 3], { ok: true });
console.info("ready");
console.assert(port > 0, "bad port");
console.assert(port < 0, "impossible port", port);
console.warn("debug build");
console.error("simulated failure");
```

Expected output (stdout lines and stderr lines interleave on a terminal; channels aside):

```text
starting on 8080 [1, 2, 3] { ok: true }
ready
Assertion failed: impossible port 8080
debug build
simulated failure
```

Notice `console.assert(port > 0, ...)` printed nothing — silence means "condition held".

## How it works underneath

Each call renders its arguments with the runtime's printable-value formatter, joins them with single spaces, and writes one line to the matching stream (`stdout` for `log`/`info`, `stderr` for `warn`/`error`/`assert`), flushing so the line appears promptly. A spread call like `console.log(...parts)` takes the array-spread path and joins the same way. There is no writable-stream object here — these are complete, one-shot writes. For streaming writes without newlines, use `process.stdout.write` / `process.stderr.write` (see [process streams](../03-process/02-child-processes-and-streams.md)).

## Rendering details

1. **Nested strings are quoted, top-level strings are not.** This asymmetry mirrors JavaScript's console and is deliberate: `console.log("a")` → `a`, but `console.log(["a"])` → `['a']`. Writing your own formatters? Match this, or your output will surprise users of both intuitions.
2. **Field order is insertion order.** Objects print fields in the order they were defined/set (decision D49 in the runtime). Debugging that depends on order should assert the order explicitly rather than eyeballing it.
3. **No ANSI styling helpers exist** in this module. If you need colors, that is a deliberate, separate decision — the console surface here stays plain text.

## API summary

| Member | Result | Effect |
| --- | --- | --- |
| `log(...args)` | `undefined` | stdout, space-joined, newline |
| `info(...args)` | `undefined` | stdout, same as `log` |
| `warn(...args)` | `undefined` | stderr, space-joined, newline |
| `error(...args)` | `undefined` | stderr, same as `warn` |
| `assert(condition, ...args)` | `undefined` | stderr `Assertion failed...` only when false; never throws |

## Recap

1. Two channels: stdout (log/info) for results, stderr (warn/error/assert) for alarms.
2. Arguments join with single spaces; a newline ends every call; rendering follows fixed printable rules — not JSON.
3. `assert` only reports; it never stops the program.

Next: [Counting, grouping, tracing, and tables](./02-debugging-helpers.md).
