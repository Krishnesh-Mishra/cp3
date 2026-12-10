---
title: Console
---
## Definition

`std/console` provides output to the terminal and input from it. Output is written through two distinct channels:

- **Standard output** (`stdout`) carries regular results. `console.log` and `console.info` write here.
- **Standard error** (`stderr`) is reserved for warnings and errors. `console.warn` and `console.error` write here. The channels are separate: a shell can redirect standard output to a file while standard error remains visible on the terminal, which is why errors belong on the error channel. The [process chapter](../03-process/) documents the underlying streams.

Input is obtained through asynchronous calls described in chapter 03. This folder proceeds in order: output (chapter 01), debugging helpers (02), input (03), and terminal controls (04). Timers (`console.time`/`console.timeEnd`) are documented with stopwatches in the [time chapter](../21-time.md).

## Step 0: Import

```ts
import console from "std/console";
```

Default import, bound as `console`. The closed member list is fixed (see any chapter's summary); a misspelled member is a compile-time error, never a silent `undefined`.

## The four chapters

1. [Printing with log, info, warn, error, and assert](./01-output.md) — output and error channels.
2. [Counting, grouping, tracing, and tables](./02-debugging-helpers.md) — echoes for debugging: `count`, `group`, `dir`, `trace`, `table`.
3. [Reading lines and keys](./03-input.md) — `input`, `readKey`, and the `on`/`off` listeners.
4. [Clearing and hiding the terminal](./04-terminal-controls.md) — `clear`, `hide`, `show`.

## Combined example

```ts
import console from "std/console";

console.log("loaded", 3, true);      // stdout: loaded 3 true
console.info("Listening on", 8080);  // stdout: Listening on 8080
console.warn("Using defaults");      // stderr: Using defaults
console.error("config missing");     // stderr: config missing

const name = await console.input("Name: ");
console.log("Hello,", name);
```

Expected screen output (the alarm-bell lines appear on the terminal too, through the other channel):

```text
loaded 3 true
Listening on 8080
Using defaults
config missing
Name: <your typing>
Hello, <your name>
```

## Recap and next step

1. `console.log/info` speak on stdout; `warn/error` ring the stderr bell.
2. Output methods are complete calls, not streams — for raw writable streams, see [process stdout/stderr](../03-process/).
3. Input helpers (`input`, `readKey`, `on/off`) are async and share one stdin pump; mixing them carelessly with other stdin readers races (chapter 03 explains).
4. Timers are taught with stopwatches in [time](../21-time.md).

Next: [Printing](./01-output.md).
