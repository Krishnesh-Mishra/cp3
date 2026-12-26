---
title: Console
---
`console` provides terminal output and input: printing values, timers and counters for diagnostics, and reading lines and keypresses from standard input.

Import it as a default import; the binding name is `console`:

```ts
import console from "std/console";
```

The surface is closed: a member outside the table is a compile-time error (there is no `debug` member; use `log`/`info`). Console methods are complete calls, not writable stream objects. The full treatment is in the [console guide](/standard-library/01-console/); this page is a lookup table.

## Printing things

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `log` | `log(...args): undefined` | Anything printable | `undefined` | Prints the values to the normal output, separated by spaces, ending with a line break. |
| `info` | `info(...args): undefined` | Anything printable | `undefined` | Prints exactly like `log`; an alternative name for the same operation. |
| `warn` | `warn(...args): undefined` | Anything printable | `undefined` | Prints to the error output (the channel used for problems), with a line break. |
| `error` | `error(...args): undefined` | Anything printable | `undefined` | Prints to the error output, with a line break. |
| `assert` | `assert(condition: bool, ...args): undefined` | A condition, and a message to show when it fails | `undefined` | Shows the message **only when the condition is false** — "this should never happen, and if it does, say so". Never stops the program; it is not control flow. |
| `dir` | `dir(value): undefined` | One value | `undefined` | Prints the value laid out readably, like `log` (fancy depth options are ignored in this version). |
| `trace` | `trace(...args): undefined` | Anything printable | `undefined` | Prints a `Trace:` line followed by the arguments (no stack trace in this version). |
| `group` | `group(...args): undefined` | Optional heading values | `undefined` | Prints the values, then indents everything printed afterwards by two spaces — handy for nesting related output. |
| `groupEnd` | `groupEnd(): undefined` | — | `undefined` | Ends the innermost group (un-indents). Stops at zero indent. |
| `table` | `table(rows): undefined` | A list, or an object written out by hand | `undefined` | Prints a tidy mini-table: for a list, each item on its own numbered row; for an object, one `name value` line per field, in written order. |

Values print using the runtime's printable rules; a class can control its own appearance by defining `toString(): string`. When the output must be valid JSON text, use [`std/json`](./json.md).

## Reading typed input

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `input` | `input(prompt?: string): Promise<string>` | An optional prompt to show first | `Promise<string>` | Waits for a line to be typed and submitted, then resolves to that line. Shows the prompt before waiting. At the end of input it resolves with `""` instead of rejecting. |
| `readKey` | `readKey(): Promise<string>` | — | `Promise<string>` | Waits for a single keypress. Ordinary keys answer with the character; special keys answer with names like `"Enter"` or `"ArrowUp"`. At the end of input it resolves with `""`; it never rejects. |
| `on` | `on(event: "keypress" \| "line" \| "close", listener: (value: string) => undefined): undefined` | Which announcement, and the function to call | `undefined` | Registers the function for typed-input announcements: every keypress (`"keypress"`), every finished line (`"line"`, line ending removed), or the end of input once (`"close"`, with `""`). |
| `off` | `off(event: "keypress" \| "line" \| "close", listener): undefined` | Which announcement, and the exact function to remove | `undefined` | Removes a listener. The function must be the same function object that was registered. |

The event argument of `on`/`off` must be a string literal naming one of the three events; any other literal, or a computed (non-literal) event, is `CP3419` (invalid argument value) at code generation.

## Counting and timing

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `count` | `count(label?: string): undefined` | A label (default `"default"`) | `undefined` | Keeps a per-label tally and prints `label: N`, counting up first — so the first call prints 1. |
| `countReset` | `countReset(label?: string): undefined` | A label (default `"default"`) | `undefined` | Resets that label's tally to zero (the next `count` prints 1 again). |
| `time` | `time(label?: string): undefined` | A label (default `"default"`) | `undefined` | Starts (or restarts) a stopwatch for that label. Nothing is printed yet. |
| `timeEnd` | `timeEnd(label?: string): undefined` | A label (default `"default"`) | `undefined` | Prints `label: <ms>ms` (three decimal places) and stops that stopwatch. If the label was never started, it instead writes `Timer "label" does not exist` to the error output and prints nothing. |

These timers use the same steady clock as [`std/time`](./time.md), so system-clock changes cannot disturb a measurement.

## Screen controls

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `clear` | `clear(): undefined` | — | `undefined` | Clears the terminal screen. |
| `hide` | `hide(): undefined` | — | `undefined` | Windows only: hides the console window while the program continues to run in the background. Does nothing elsewhere. |
| `show` | `show(): undefined` | — | `undefined` | Windows only: brings a hidden console window back. Does nothing elsewhere. |

There is no `console.stdout` or `console.write` — for raw streams use [`process.stdout` / `process.stderr`](./process.md). Note: mixing `console.input()`/`readKey()`/`on` with `process.stdin` in the same program makes two readers fight over the same keyboard input — pick one input method per program.

Behavior details: [console guide](/standard-library/01-console/)
