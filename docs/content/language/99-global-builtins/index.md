---
title: "Tools that are always there (built-ins)"
---
## What this lesson covers

Some names are always in scope in every CP3 file — no import is needed. These are the **global builtins**: the names the language itself declares. This chapter lists every ambient name, grouped by purpose, with coverage of the small utilities, and references to the chapters that cover the large surfaces (collections, typed arrays, dates) in depth.

## The words in plain language

- A **global builtin** (or *ambient* name) is declared by the language itself. The name is used directly — `Object.keys(o)`, `setTimeout(...)` — with no `import` line.
- **Shadowing**: a user-declared binding with the same name takes precedence inside its scope. A user `console`, a local `Promise`, a parameter named `Object` — each hides the builtin until the inner scope ends. The checker distinguishes the cases (builtin handling is skipped for a user binding of the same name).
- An **imported module** is the opposite thing: `console`, `Math`, and `JSON` are *not* builtins. They live in standard-library modules (`"std/console"`, `"std/math"`, `"std/json"`) and must be imported. Writing bare `Math.floor(...)` without the import is an undefined-name error whose message shows the exact import to add. The rule is: if this chapter lists the name, it is ambient; otherwise import it.

## The complete ambient map

Every name below is declared ambient by the compiler's builtin table (`declareBuiltins` in sema). Grouped, with the page that teaches each group:

| Group | Names | Taught in |
| --- | --- | --- |
| Conversions & parsing | `String`, `Boolean`, `Array`, `parseTo`, `isNaN`, `isFinite`, `NaN`, `Infinity` | [Numbers, text, and conversions](./01-numbers-text-and-conversions.md) |
| Object / Promise / Error | `Object`, `Promise`, `Error` (+ `TypeError`, `RangeError`, `SyntaxError`, `ReferenceError`, `EvalError`, `URIError`, `AggregateError`), `structuredClone` | [Objects, promises, and errors](./02-objects-promises-and-errors.md) |
| Events | `EventEmitter` | [Events: the EventEmitter bus](./03-timers-events-and-parallel.md) |
| Import-free constructors | `Map`, `Set`, `LRUCache`, `MultiMap`, `ConcurrentMap`, `Queue`, `Stack`, `PriorityQueue`, `RingBuffer`, `BitSet`; typed arrays (`Int8Array` … `BigUint64Array`, `ArrayBuffer`, `SharedArrayBuffer`, `DataView`); `Date`; `Worker`, `Thread`; `AbortController`, `AbortSignal` | [Import-free constructors](./04-import-free-constructors.md) |
| Copying | `structuredClone` | [Copying values: structuredClone](./05-copying-values-structured-clone.md) |
| Formatting & base64 | `f64` formatting methods, `atob`, `btoa` | [Formatting numbers and text](./06-formatting-numbers-and-text.md) |
| Timers, awaiting, parallel | `setTimeout`, `setInterval`, `clearTimeout`, `clearInterval`, `sleep`, `queueMicrotask`, `setImmediate`, `parallel` | Taught in the [Asynchronous programming](../09-asynchronous-programming/index.md) chapter; signature tables stay on the [events page](./03-timers-events-and-parallel.md) as reference |
| Declared, no proven call surface | `print`, `Symbol`, `worker` | see the honest note below |

Closed surfaces (collections, `EventEmitter`, the `std/*` modules) report an unknown member (`CP3305`) with candidate names — the error message enumerates the valid members.

## The honest note: three declared names without a taught surface

The builtin table also declares `print`, `Symbol`, and `worker`. The compiler's name tables describe `print` as an output function and `Symbol`/`worker` as global constructs, but the test suite contains **no runnable call of any of them that this course could verify**, so this chapter deliberately teaches no example for them:

- To print, import the console module: `import console from "std/console";` then `console.log(...)` — the idiom every test and example uses. (See [Console](/standard-library/01-console).)
- For threads/workers, use the `Worker` constructor (taught in [Import-free constructors](./04-import-free-constructors.md) as a name, with depth in [Async and concurrency](/internal-engineering/06-optimization-inventory/02-async-and-promises)).

Treat those three names as reserved-by-declaration: usable as identifiers today, undocumented as call surfaces until the compiler grows (and tests pin) their behaviour.

## How to tell, at a glance

| Requirement | Ambient? | How |
| --- | --- | --- |
| `Object.keys`, `Promise.all`, `setTimeout`, `parseTo` | Yes | Use directly |
| `new Map()`, `new Date(0)`, `new EventEmitter()` | Yes | Use directly (also importable from their std modules) |
| `console.log`, `Math.floor`, `JSON.parse` | **No** | `import console from "std/console";` etc. first |
| A user-declared name with the same spelling as a builtin | Shadows it | Declare it; builtin handling steps aside in that scope |

## Recap

- Global builtins are ambient names the language declares itself — grouped above and taught over the next six lessons. Timers, awaiting, and parallel work live in the [Asynchronous programming](../09-asynchronous-programming/index.md) chapter.
- `console`/`Math`/`JSON` are imports, not builtins; bare use errors with the import shown.
- A user binding shadows a builtin in its scope.
- `print`/`Symbol`/`worker` are declared but have no verified call surface — print via the imported console.

Next lesson: [Numbers, text, and conversions](./01-numbers-text-and-conversions.md).
