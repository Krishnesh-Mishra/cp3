---
title: Global builtins
---
## What this lesson covers

Some names are always in scope in every CP3 file — no import is needed. These are the **global builtins**: the names the language itself declares. This chapter lists every ambient name, grouped by purpose, with the mode differences that matter, coverage of the small utilities, and references to the chapters that cover the large surfaces (collections, typed arrays, dates) in depth.

## The words in plain language

- A **global builtin** (or *ambient* name) is declared by the language itself. The name is used directly — `Object.keys(o)`, `setTimeout(...)` — with no `import` line.
- **Shadowing**: a user-declared binding with the same name takes precedence inside its scope. A user `console`, a local `Promise`, a parameter named `Object` — each hides the builtin until the inner scope ends. The checker distinguishes the cases (builtin handling is skipped for a user binding of the same name).
- An **imported module** is the opposite thing: `console`, `Math`, and `JSON` are *not* builtins. They live in standard-library modules (`"std/console"`, `"std/math"`, `"std/json"`) and must be imported. Writing bare `Math.floor(...)` without the import is an undefined-name error whose message shows the exact import to add. The rule is: if this chapter lists the name, it is ambient; otherwise import it.

## The complete ambient map

Every name below is declared ambient by the compiler's builtin table (`declareBuiltins` in sema). Grouped, with the page that teaches each group:

| Group | Names | Taught in |
| --- | --- | --- |
| Conversions & parsing | `String`, `Boolean`, `Number`, `Array`, `parseInt`, `parseFloat`, `parseTo`, `isNaN`, `isFinite`, `NaN`, `Infinity`, `atob`, `btoa` | [Numbers, text, and conversions](./01-numbers-text-and-conversions.md) |
| Object / Promise / Error | `Object`, `Promise`, `Error` (+ `TypeError`, `RangeError`, `SyntaxError`, `ReferenceError`, `EvalError`, `URIError`, `AggregateError`), `structuredClone` | [Objects, promises, and errors](./02-objects-promises-and-errors.md) |
| Timers, events, parallel | `setTimeout`, `setInterval`, `clearTimeout`, `clearInterval`, `sleep`, `queueMicrotask`, `setImmediate`, `EventEmitter`, `parallel` | [Timers, events, and parallel](./03-timers-events-and-parallel.md) |
| Import-free constructors | `Map`, `Set`, `LRUCache`, `MultiMap`, `ConcurrentMap`, `Queue`, `Stack`, `PriorityQueue`, `RingBuffer`, `BitSet`; typed arrays (`Int8Array` … `BigUint64Array`, `ArrayBuffer`, `SharedArrayBuffer`, `DataView`); `Date`; `Worker`, `Thread` | [Import-free constructors](./04-import-free-constructors.md) |
| Declared, no proven call surface | `print`, `Symbol`, `worker` | see the honest note below |

Closed surfaces (collections, `EventEmitter`, the `std/*` modules) report an unknown member (`CP3305`) with candidate names — the error message enumerates the valid members.

## The one mode-dependent corner

Two names exist in only one mode: `parseInt` and `parseFloat` are `"typescript"`-mode globals only. In a `"native"` package they are not declared at all, and using one is an unknown-name error pointing at `parseTo`. Everything else in the table above is ambient in both modes (the numeric *widths* inside results still follow the package mode — see [Native types](../07-native-types/00-overview.md)).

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

- Global builtins are ambient names the language declares itself — grouped above, taught over the next four lessons.
- `console`/`Math`/`JSON` are imports, not builtins; bare use errors with the import shown.
- A user binding shadows a builtin in its scope.
- `parseInt`/`parseFloat` are typescript-mode only; `print`/`Symbol`/`worker` are declared but have no verified call surface — print via the imported console.

Next lesson: [Numbers, text, and conversions](./01-numbers-text-and-conversions.md).
