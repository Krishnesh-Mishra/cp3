---
title: Global functions
---
The names on this page are global builtins: they are in scope in every program without an import. A user binding with the same name shadows the builtin. The page covers timers, cloning, base64 encoding and scalar conversions.

The full checked surface is treated in the [global builtins chapter](/language/18-global-built-ins); this page is a lookup table. `console` is not a language builtin; it is available from [`std/console`](../standard-library/console.md). `process.nextTick` is available from [`std/process`](../standard-library/process.md), not as a language global.

## Reading numbers out of text

| Name | Signature | What it does |
| --- | --- | --- |
| `parseTo<T>` | `parseTo<T>(value: string): T` | Parses the full string as the requested native scalar and checks its range. Invalid text throws `SyntaxError`; out-of-range values throw `RangeError`. |

Use `parseTo<i64>(text)` for an integer or `parseTo<f64>(text)` for a floating-point value. A runtime string passed outside a `try` block earns warning `CP3521`. See [Numeric types](./number.md).

## Testing floating-point values

| Name | Signature | What it does |
| --- | --- | --- |
| `isNaN` | `isNaN(value: f64): bool` | Tests directly whether the value is `NaN`. |
| `isFinite` | `isFinite(value: f64): bool` | Tests whether the value is finite. |

`NaN` and `Infinity` are predefined `f64` constants. `Number`, `parseInt`, and `parseFloat` are not CP3 builtins. For conversions between native values, use checked `parseTo<T>` or `value as T`.

## Converting values to text or booleans

| Name | Signature | What it does |
| --- | --- | --- |
| `String` | `String(value): string` | Converts a supported value to text. |
| `Boolean` | `Boolean(value): bool` | Converts a supported value using truthiness. |

The length constructor `Array(n)` is covered on the [Array page](./array.md).

## Copying and base64

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `structuredClone` | `structuredClone(value): <same type>` | Exactly one supported value (numbers, text, lists, records, class instances built from those) | The same kind | A deep copy: a brand-new value that looks exactly like the original, so changing the copy never touches the original. The copy keeps the original's type. |
| `atob` | `atob(text: string): string` | Base64 text | `string` | Decodes base64 back into byte-text. Malformed input is a catchable error. |
| `btoa` | `btoa(text: string): string` | Byte-text | `string` | Encodes text as base64 (the letters-and-numbers code used in links and pasted data). |

CP3 text is UTF-8; for richer byte encodings use the [buffer codec](../standard-library/buffer.md).

## Timers and the "next turn" queue

A *timer* waits for time to pass, then runs a callback (a function taking no arguments). Timer handles are plain ``f64` values passed to the corresponding `clear*` function to cancel. While timers are pending the program stays alive; with nothing pending, it exits.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `setTimeout` | `setTimeout(callback: () => undefined, delay: f64): f64` | A function, and a wait in milliseconds | `f64` (a handle) | Runs the function once, after the delay. |
| `setInterval` | `setInterval(callback: () => undefined, interval: f64): f64` | A function, and a gap in milliseconds | `f64` (a handle) | Runs the function again and again, every gap, until cleared. |
| `clearTimeout` | `clearTimeout(handle: f64): undefined` | A handle from `setTimeout` | `undefined` | Cancels a pending one-off timer. Too late is harmless. |
| `clearInterval` | `clearInterval(handle: f64): undefined` | A handle from `setInterval` | `undefined` | Stops a repeating timer. |
| `sleep` | `sleep(ms: f64): Promise<undefined>` | How many milliseconds to wait | `Promise<undefined>` | The awaitable timer: `await sleep(500)` suspends the current async function for half a second while other work continues. |
| `queueMicrotask` | `queueMicrotask(callback: () => undefined): undefined` | A function | `undefined` | Puts the function at the front of the "next tiny turn" queue — it runs very soon, before timers and normal waiting. |
| `setImmediate` | `setImmediate(callback: () => undefined): undefined` | A function | `undefined` | Runs the function on the next trip around the event loop, after queued microtasks. |

`process.nextTick(callback)` (in [`std/process`](../standard-library/process.md)) queues the callback earlier than timers and promise continuations, in order. It is not a language builtin.

## Dates, without importing

`Date` is also a global name, usable with `new` and as an annotation spelling with no import (`import Date from "std/date"` declares the same construct and shadows the ambient one):

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new Date` | `new Date(0)` | Milliseconds since the epoch (the full constructor surface lives in `std/date`) | `Date` | The instant that many milliseconds after the epoch; `new Date(0)` is the epoch instant itself. |
| `Date.now` | `Date.now(): Date` | — | `Date` | The current date and time. |
| `Date.parse` | `Date.parse(text: string): i64` | An ISO date/time text | `i64` | Epoch milliseconds for that instant. |
| `Date.fromISOString` | `Date.fromISOString(text: string): Date` | An ISO date/time text | `Date` | The instant named by the text, as a `Date` value. |

The full date module (getters, setters, formatting) is [`std/date`](../standard-library/date.md).

## Cancelling work, without importing

`AbortController` and `AbortSignal` are ambient names too (the same names are importable from `std/network`). The full surface — carrying a signal into `fetch`, timeout composition, listener rules — is in the [network errors and timeouts chapter](/standard-library/13-network/01-fetch/05-errors-and-timeouts.md); the ambient spellings are:

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new AbortController` | `new AbortController(): AbortController` | — | `AbortController` | A controller holding one signal: `controller.signal`. |
| `controller.abort` | `abort(reason?: string): undefined` | An optional reason text | `undefined` | Fires the signal once: `signal.aborted` becomes true and `signal.reason` carries the reason. |
| `signal.aborted` / `signal.reason` | `aborted: bool` / `reason: string` | — | `bool` / `string` | Whether the signal has fired, and the reason it was aborted with (empty when none). |
| `signal.throwIfAborted` | `throwIfAborted(): undefined` | — | `undefined` | Throws an `AbortError` when aborted; does nothing otherwise. |
| `signal.addEventListener` | `addEventListener("abort", callback): undefined` | The `"abort"` event name and a callback | `undefined` | Registers a one-time listener that fires when the abort lands (never, if the signal had already aborted). |
| `AbortSignal.timeout` | `AbortSignal.timeout(ms: f64): AbortSignal` | A deadline in milliseconds (the clock starts when the signal is created) | `AbortSignal` | A self-pressing signal that aborts itself once the deadline passes. |
| `AbortSignal.any` | `AbortSignal.any(signals: AbortSignal[]): AbortSignal` | A list of signals | `AbortSignal` | A combined signal that aborts, with that signal's reason, the moment any ingredient aborts. |

## Fixing up an error's stack trace

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Error.captureStackTrace` | `Error.captureStackTrace(error, fn?): undefined` | An `Error` value; optionally a function to name in the trace | `undefined` | Refreshes the error's `stack` text (which starts as `name: message`) so it reflects where things stand now; with `fn` given, the captured text gains an `at <fn>` line. See [Errors](/language/14-error-handling/01-throwing-and-catching-errors). |

## Declared names with no documented call surface

The compiler's builtin table also declares `print`, `Symbol`, and `worker`, but no runnable call surface for them is verified or taught: to print, import `console` from [`std/console`](../standard-library/console.md); for threads, use the `Worker` constructor (see [Import-free constructors](/language/06-arrays-and-collections/08-maps-and-sets)). Treat those three names as reserved by declaration — this page deliberately gives them no signatures.

## Related pages

- [Global builtins chapter](/language/18-global-built-ins)
- [Number](./number.md) — `parseTo`, `parseTo<T>`, numeric checkers, and constants
- [Promise](./promise.md) — waiting, timers and microtasks
- [Errors](/language/14-error-handling/01-throwing-and-catching-errors)
