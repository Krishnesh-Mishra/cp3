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

Extra arguments to `Number`, `String`, and `Boolean` are ignored, and a spread (`...`) contributes its first element — old JavaScript habits are kept here. `String()` with no argument converts `undefined` (it prints as `undefined`); `Number("")` is `0` and `Number("abc")` is `NaN` (it never throws). The length constructor `Array(n)` is covered on the [Array page](./array.md): it needs an element kind from a `<>` type argument, a binding annotation, or an immediate `.fill(...)` chain — a bare `Array(3)` with none of those is rejected (`CP3401`).

Two number constants are available as plain global names:

| Name | Type | What it is |
| --- | --- | --- |
| `NaN` | `number` | "Not a number" — what failed loose parsing produces. |
| `Infinity` | `number` | Positive infinity (write `-Infinity` for the negative end). |

## Copying and base64

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `structuredClone` | `structuredClone(value): <same type>` | Exactly one supported value (numbers, text, lists, records, class instances built from those) | The same kind | A deep copy: a brand-new value that looks exactly like the original, so changing the copy never touches the original. The copy keeps the original's type. |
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

`Date` is also a global name, usable with `new` and as an annotation spelling with no import (`import Date from "std/date"` declares the same construct and shadows the ambient one):

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new Date` | `new Date(0)` | Milliseconds since the epoch (the full constructor surface lives in `std/date`) | `Date` | The instant that many milliseconds after the epoch; `new Date(0)` is the epoch instant itself. |
| `Date.now` | `Date.now(): number` | — | `number` | The current date and time, as epoch milliseconds. |
| `Date.parse` | `Date.parse(text: string): number` | An ISO date/time text | `number` (an exact `i64` timestamp in `"native"` projects) | Epoch milliseconds for that instant. |
| `Date.fromISOString` | `Date.fromISOString(text: string): Date` | An ISO date/time text | `Date` | The instant named by the text, as a `Date` value. |

The full date module (getters, setters, formatting) is [`std/date`](../standard-library/date.md).

## Cancelling work, without importing

`AbortController` and `AbortSignal` are ambient names too (the same names are importable from `std/network`). The full surface — carrying a signal into `fetch`, timeout composition, listener rules — is in the [network errors and timeouts chapter](/standard-library/13-network/01-fetch/05-errors-and-timeouts.md); the ambient spellings are:

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new AbortController` | `new AbortController(): AbortController` | — | `AbortController` | A controller holding one signal: `controller.signal`. |
| `controller.abort` | `abort(reason?: string): undefined` | An optional reason text | `undefined` | Fires the signal once: `signal.aborted` becomes true and `signal.reason` carries the reason. |
| `signal.aborted` / `signal.reason` | `aborted: boolean` / `reason: string` | — | `boolean` / `string` | Whether the signal has fired, and the reason it was aborted with (empty when none). |
| `signal.throwIfAborted` | `throwIfAborted(): undefined` | — | `undefined` | Throws an `AbortError` when aborted; does nothing otherwise. |
| `signal.addEventListener` | `addEventListener("abort", callback): undefined` | The `"abort"` event name and a callback | `undefined` | Registers a one-time listener that fires when the abort lands (never, if the signal had already aborted). |
| `AbortSignal.timeout` | `AbortSignal.timeout(ms: number): AbortSignal` | A deadline in milliseconds (the clock starts when the signal is created) | `AbortSignal` | A self-pressing signal that aborts itself once the deadline passes. |
| `AbortSignal.any` | `AbortSignal.any(signals: AbortSignal[]): AbortSignal` | A list of signals | `AbortSignal` | A combined signal that aborts, with that signal's reason, the moment any ingredient aborts. |

## Fixing up an error's stack trace

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Error.captureStackTrace` | `Error.captureStackTrace(error, fn?): undefined` | An `Error` value; optionally a function to name in the trace | `undefined` | Refreshes the error's `stack` text (which starts as `name: message`) so it reflects where things stand now; with `fn` given, the captured text gains an `at <fn>` line. See [Errors](/language/06-modules-and-errors/02-errors). |

## Declared names with no documented call surface

The compiler's builtin table also declares `print`, `Symbol`, and `worker`, but no runnable call surface for them is verified or taught: to print, import `console` from [`std/console`](../standard-library/console.md); for threads, use the `Worker` constructor (see [Import-free constructors](/language/99-global-builtins/04-import-free-constructors.md)). Treat those three names as reserved by declaration — this page deliberately gives them no signatures.

## Related pages

- [Global builtins chapter](/language/99-global-builtins)
- [Number](./number.md) — `parseTo`, `Number.*` checkers and constants
- [Promise](./promise.md) — waiting, timers and microtasks
- [Errors](/language/06-modules-and-errors/02-errors)
