---
title: Global Built-ins
---
## What this chapter covers

Some names are always in scope in every CP3 file — no import is needed. These are the **global built-ins**: the names the language itself declares. Most of them are taught in depth where they belong — `String(value)` with [Strings](/language/05-values-and-objects/strings), `parseTo` and the `f64` formatters with [Numbers](/language/04-numbers), `Object.*` with [Objects and Custom Types](/language/05-values-and-objects/objects), `Promise` statics with [Async Programming](/language/13-async-programming), the `Error` family with [Error Handling](/language/11-error-handling), the collection types (`Map`, `Set`, `Queue`, …) are **not** built-ins — they are standard-library classes you import from `"std/collections"` (see [Collections](/standard-library/12-collections)) — and `Buffer`/`Blob`/`File` with [Buffers, Blobs, and Files](/language/14-buffers-and-binary-data). This chapter is the complete ambient catalogue: every name, its group, and where it is taught — plus the two families taught here because they belong nowhere else (`EventEmitter` and import-free `Date`).

## The words in plain language

- A **global built-in** (or *ambient* name) is declared by the language itself. The name is used directly — `Object.keys(o)`, `setTimeout(...)` — with no `import` line.
- **Shadowing**: a user-declared binding with the same name takes precedence inside its scope. A user `console`, a local `Promise`, a parameter named `Object` — each hides the built-in until the inner scope ends. The checker distinguishes the cases (built-in handling is skipped for a user binding of the same name).
- An **imported module** is the opposite thing: `console`, `Math`, and `JSON` are *not* built-ins. They live in standard-library modules (`"std/console"`, `"std/math"`, `"std/json"`) and must be imported. Writing bare `Math.floor(...)` without the import is an undefined-name error whose message shows the exact import to add. The rule is: if this chapter lists the name, it is ambient; otherwise import it.

## The complete ambient map

Every name below is declared ambient by the compiler's built-in table (`declareBuiltins` in sema). Grouped, with the page that teaches each group:

| Group | Names | Taught in |
| --- | --- | --- |
| Conversions & parsing | `String`, `Boolean`, `Array`, `parseTo`, `isNaN`, `isFinite`, `NaN`, `Infinity` | [Parsing and Formatting Numbers](/language/04-numbers/06-parsing-and-formatting-numbers) and [Concatenating and Converting Strings](/language/05-values-and-objects/strings/07-concatenating-and-converting-strings) |
| Object statics | `Object` (15 members) | [The Object Built-in](/language/05-values-and-objects/objects/09-the-object-builtin) |
| Copying | `structuredClone` | [Copying Values with structuredClone](/language/05-values-and-objects/objects/08-copying-values-with-structuredclone) |
| Promises | `Promise` and its statics | [Waiting for Multiple Promises](/language/13-async-programming/promises/04-waiting-for-multiple-promises) |
| Errors | `Error` (+ `TypeError`, `RangeError`, `SyntaxError`, `ReferenceError`, `EvalError`, `URIError`, `AggregateError`) | [Error Objects](/language/11-error-handling/02-error-objects) |
| Events | `EventEmitter` | [EventEmitter](/language/15-global-built-ins/01-event-emitter) |
| Collections | `Map`, `Set`, `LRUCache`, `MultiMap`, `ConcurrentMap`, `Queue`, `Stack`, `PriorityQueue`, `RingBuffer`, `BitSet` — **not ambient**; import required | Standard-library classes: `import { Map } from "std/collections";` — taught in [Collections](/standard-library/12-collections); bare use errors with the import shown |
| Typed arrays | `Int8Array` … `BigUint64Array`, `ArrayBuffer`, `SharedArrayBuffer`, `DataView` | [Typed Arrays](/language/05-values-and-objects/arrays/08-typed-arrays) |
| Bytes | `Buffer`, `Blob`, `File` | [Buffers, Blobs, and Files](/language/14-buffers-and-binary-data) |
| Date | `Date` | [Date Without an Import](/language/15-global-built-ins/02-date-without-an-import) |
| Formatting & base64 | `f64` formatting methods, `atob`, `btoa` | [Parsing and Formatting Numbers](/language/04-numbers/06-parsing-and-formatting-numbers) and [Encoding and Conversion](/language/14-buffers-and-binary-data/05-encoding-and-conversion) |
| Timers, awaiting | `setTimeout`, `setInterval`, `clearTimeout`, `clearInterval`, `sleep`, `queueMicrotask`, `setImmediate` | [Async Programming](/language/13-async-programming) (timers lessons) |
| Cancellation | `AbortController`, `AbortSignal` | [Cancelling Async Work with AbortSignal](/language/13-async-programming/patterns/03-cancelling-async-work-with-abort-signals) |
| Threading names | `Worker`, `Thread`, `parallel` (exact-name only) | Names taught in [Workers and Threads](/language/13-async-programming/parallel/02-workers-and-threads); depth in the standard library's [Concurrency chapter](/standard-library/25-concurrency/) |
| Declared, no proven call surface | `print`, `Symbol`, `worker` | see the honest note below |

Closed surfaces (collections, `EventEmitter`, the `std/*` modules) report an unknown member (`CP3305`) with candidate names — the error message enumerates the valid members.

A few further names resolve as **annotation types only** (`TextEncoder`, `TextDecoder`, `URL`, `TcpSocket`): the type names are seeded ambient so annotations resolve, but the *values* require their standard-library imports.

## The honest note: three declared names without a taught surface

The built-in table also declares `print`, `Symbol`, and `worker`. The compiler's name tables describe `print` as an output function and `Symbol`/`worker` as global constructs, but the test suite contains **no runnable call of any of them that this course could verify**, so this chapter deliberately teaches no example for them:

- To print, import the console module: `import console from "std/console";` then `console.log(...)` — the idiom every test and example uses. (See [Console](/standard-library/01-console).)
- For threads/workers, use the `Worker` constructor (taught in [Workers and Threads](/language/13-async-programming/parallel/02-workers-and-threads) as a name, with depth in the standard library's [Concurrency chapter](/standard-library/25-concurrency/)).

Treat those three names as reserved-by-declaration: usable as identifiers today, undocumented as call surfaces until the compiler grows (and tests pin) their behaviour.

## How to tell, at a glance

| Requirement | Ambient? | How |
| --- | --- | --- |
| `Object.keys`, `Promise.all`, `setTimeout`, `parseTo` | Yes | Use directly |
| `new Date(0)`, `new EventEmitter()`, `Buffer.from("hi")` | Yes | Use directly (also importable from their std modules where they exist) |
| `console.log`, `Math.floor`, `JSON.parse` | **No** | `import console from "std/console";` etc. first |
| `new Map<string, f64>()`, `new Queue<f64>()` | **No** | `import { Map, Queue } from "std/collections";` first — collections are stdlib classes, not built-ins |
| A user-declared name with the same spelling as a built-in | Shadows it | Declare it; built-in handling steps aside in that scope |

## Recap

- Global built-ins are ambient names the language declares itself — grouped above, each taught in its topic chapter (timers in [Async Programming](/language/13-async-programming), threading in the standard library's [Concurrency chapter](/standard-library/25-concurrency/)).
- `console`/`Math`/`JSON` are imports, not built-ins; bare use errors with the import shown.
- A user binding shadows a built-in in its scope.
- `print`/`Symbol`/`worker` are declared but have no verified call surface — print via the imported console.

Next lesson: [EventEmitter](/language/15-global-built-ins/01-event-emitter).
