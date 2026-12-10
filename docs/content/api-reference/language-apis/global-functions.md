---
title: Global functions
---
The names on this page are global builtins: they are in scope in every program without an import. A user binding with the same name shadows the builtin. The page covers timers, cloning, base64 encoding and scalar conversions.

The full checked surface is treated in the [global builtins chapter](/language/99-global-builtins); this page is a lookup table. `console` is not a language builtin; it is available from [`std/console`](../standard-library/console.md). `process.nextTick` is available from [`std/process`](../standard-library/process.md), not as a language global.

## Reading numbers out of text

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `parseInt` | `parseInt(text: string): number` | Just the text (exactly one argument — a second "radix" argument is an error) | `number` | Reads whole-number digits from the start of the text, skipping leading blanks and an optional sign (`"0x…"` means hexadecimal). Stops at the first non-digit; `NaN` if there are no digits at all. **TypeScript-mode projects only.** |
| `parseFloat` | `parseFloat(text: string): number` | Just the text | `number` | Reads a decimal number (digits, optional fraction and exponent) from the start of the text. `NaN` if there is no number there. **TypeScript-mode projects only.** |
| `parseTo` | `parseTo(value, number): number` · `parseTo(value, string): string` · `parseTo(value, boolean): boolean` · `parseTo<T>(value): T` | A value, and the kind to turn it into (written either after the comma or in `<>`) | The chosen kind | The careful converter, present in **both** project modes. Bad text or a value that does not fit throws instead of silently rounding. See [Number](./number.md) for the rules. |

The two loose readers return `NaN` for unreadable text and never throw. In a `"native"` project they do not exist; the compiler suggests `parseTo`, which is checked and never lossy. A run-time (non-literal) string passed to `parseTo` outside a `try` block earns the `CP3521` warning.

## Testing numbers

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `isNaN` | `isNaN(value): boolean` | Anything | `boolean` | Yes if the value, first converted to a number the loose way (`Number(value)`), comes out as `NaN`. (The strict version that needs no converting is `Number.isNaN`.) |
| `isFinite` | `isFinite(value): boolean` | Anything | `boolean` | Yes if the converted value is an ordinary finite number. (Strict cousin: `Number.isFinite`.) |

## Converting any value

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Number` | `Number(value): number` | Anything | `number` | Turns the value into a number the loose, JavaScript way. |
| `String` | `String(value): string` | Anything | `string` | Turns the value into its text form. |
| `Boolean` | `Boolean(value): boolean` | Anything | `boolean` | Turns the value into true/false the JavaScript way (0, `""`, `null`, `undefined` and `NaN` count as false). |

Extra arguments to these four are ignored, and a spread (`...`) contributes its first element — old JavaScript habits are kept here.

Two number constants are available as plain global names:

| Name | Type | What it is |
| --- | --- | --- |
| `NaN` | `number` | "Not a number" — what failed loose parsing produces. |
| `Infinity` | `number` | Positive infinity (write `-Infinity` for the negative end). |

## Copying and base64

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `structuredClone` | `structuredClone(value): <same type>` | Any supported value (numbers, text, lists, records, class instances built from those) | The same kind | A deep copy: a brand-new value that looks exactly like the original, so changing the copy never touches the original. The copy keeps the original's type. |
| `atob` | `atob(text: string): string` | Base64 text | `string` | Decodes base64 back into byte-text. Malformed input is a catchable error. |
| `btoa` | `btoa(text: string): string` | Byte-text | `string` | Encodes text as base64 (the letters-and-numbers code used in links and pasted data). |

CP3 text is UTF-8; for richer byte encodings use the [buffer codec](../standard-library/buffer.md).

## Timers and the "next turn" queue

A *timer* waits for time to pass, then runs a callback (a function taking no arguments). Timer handles are plain `number` values passed to the corresponding `clear*` function to cancel. While timers are pending the program stays alive; with nothing pending, it exits.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `setTimeout` | `setTimeout(callback: () => undefined, delay: number): number` | A function, and a wait in milliseconds | `number` (a handle) | Runs the function once, after the delay. |
| `setInterval` | `setInterval(callback: () => undefined, interval: number): number` | A function, and a gap in milliseconds | `number` (a handle) | Runs the function again and again, every gap, until cleared. |
| `clearTimeout` | `clearTimeout(handle: number): undefined` | A handle from `setTimeout` | `undefined` | Cancels a pending one-off timer. Too late is harmless. |
| `clearInterval` | `clearInterval(handle: number): undefined` | A handle from `setInterval` | `undefined` | Stops a repeating timer. |
| `sleep` | `sleep(ms: number): Promise<undefined>` | How many milliseconds to wait | `Promise<undefined>` | The awaitable timer: `await sleep(500)` suspends the current async function for half a second while other work continues. |
| `queueMicrotask` | `queueMicrotask(callback: () => undefined): undefined` | A function | `undefined` | Puts the function at the front of the "next tiny turn" queue — it runs very soon, before timers and normal waiting. |
| `setImmediate` | `setImmediate(callback: () => undefined): undefined` | A function | `undefined` | Runs the function on the next trip around the event loop, after queued microtasks. |

`process.nextTick(callback)` (in [`std/process`](../standard-library/process.md)) queues the callback earlier than timers and promise continuations, in order. It is not a language builtin.

## Dates, without importing

`Date` is also a global name: `Date.now()` returns the current date and time. The full date module is [`std/date`](../standard-library/date.md).

## Fixing up an error's stack trace

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Error.captureStackTrace` | `Error.captureStackTrace(error, fn?): undefined` | An `Error` value; optionally a function to name in the trace | `undefined` | Refreshes the error's `stack` text (which starts as `name: message`) so it reflects where things stand now; with `fn` given, the captured text gains an `at <fn>` line. See [Errors](/language/06-modules-and-errors/02-errors). |

## Related pages

- [Global builtins chapter](/language/99-global-builtins)
- [Number](./number.md) — `parseTo`, `Number.*` checkers and constants
- [Promise](./promise.md) — waiting, timers and microtasks
- [Errors](/language/06-modules-and-errors/02-errors)
