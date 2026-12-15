---
title: "Modules and exports"
---
## What this lesson covers

A **module** is one source file treated as a unit with a public surface: it decides what to **export** (make available to other files) and keeps everything else private. Other files **import** the exported pieces. This lesson teaches every import and export form CP3 supports, how specifiers resolve, and the behaviours (live bindings, one-time initialisation, cycles) that working programmers must understand.

## The words in plain language

- A **module** is a source file with a boundary: exports go out, imports come in, everything else stays inside.
- An **export** is a declaration marked for outside use: `export function add(…)`.
- An **import** brings exported names into your file's scope.
- A **specifier** is the string naming where to load from: `"./math.cp3"` (a project file) or `"std/console"` (a standard-library module).
- A **default export** is the *one* unnamed export a module may have; importers name it themselves. **Named exports** carry fixed names importers must match.
- A **namespace import** (`import * as math`) binds the whole export surface as one object you reach members through.
- A **barrel** is a module whose job is re-exporting: `export * from "./math.cp3"` forwards another module's named exports under its own name.

## Importing: the forms

```ts
import console from "std/console"; // default import — the name is YOUR choice
import { env } from "std/env"; // named import(s)
import double, { add } from "./math.cp3"; // both at once
import { add as sum } from "./math.cp3"; // alias: local name differs from export name
import * as math from "./math.cp3"; // namespace: math.add(...)
```

Rules that matter:

- **Standard modules** (`std/console`, `std/collections`, …) each expose specific forms — follow the [standard-library overview](/standard-library/00-overview) per module. For example `std/console` uses a default namespace (`console.log`), while `std/collections` uses named exports (`{ Map }`). Some names are not modules at all: `Buffer`, `Blob`, `File`, and `EventEmitter` are language builtins, always in reach with no import — and there is no `std/data`, `std/buffer`, or `std/events` module to import them from, so importing any of those specifiers is the same unknown-module error as importing `std/randomlib`.
- **Project modules** use relative specifiers like `"./math.cp3"`. Bare specifiers (no `./`) also resolve in the current compiler; when a package and a file both claim a bare name, the package wins.
- A **missing named export** is a compile-time error at the import site, naming what is missing — not a link failure later.
- The default import's local name is chosen by the importer: `import whatever from "./x.cp3"` binds the default export as `whatever`.

## Exporting: the forms

```ts
// math.cp3
export function add(a: f64, b: f64): f64 {
  return a + b;
}
export const PI: f64 = 3.14159;
export let count = 0; // mutable exported binding (live — see below)
export class Frame {
  id: f64;
  constructor(id: f64) {
    this.id = id;
  }
}
export interface Point {
  x: f64;
  y: f64;
}
export type Pair<T> = [T, T];
export enum Mode {
  Safe,
  Fast,
}
export default function doubleIt(n: f64): f64 {
  return n * 2;
}
```

Plus the list and re-export forms:

```ts
function helper(): f64 {
  return 1;
}
export { helper }; // export a previously declared name
export { helper as util }; // … under a different public name

// barrel.cp3
export * from "./math.cp3"; // re-export every named export (not the default)
```

Additional supported forms, all pinned by the test corpus:

- `export default` of an **object literal** — its function members are callable from the importer.
- `export default` of an **arrow function**.
- `export {}` list form.

## Live bindings: imports observe later changes

An imported `let` is a **live binding**, not a copy: if the exporting module's functions mutate it, importers reading the name see the new value.

```ts
// counter.cp3
export let count = 0;
export function increment(): undefined {
  count = count + 1;
}
```

```ts
// main.cp3
import console from "std/console";
import { count, increment } from "./counter.cp3";

increment();
increment();
console.log(`${count}`); // 2 — the importer's view tracks the exporter's binding
```

## Types across the boundary

Classes, interfaces, type aliases, and enums exported from one module work in annotation and constructor positions in another — the importer's compiler re-registers the declaration from the dependency. Imported classes are **nominal**: `new Imported()`, `instanceof`, `extends`, and `implements` all work, including for generic classes (`new Box<f64>()`).

```ts
// frame.cp3
export class Frame {
  id: f64;
  constructor(id: f64) {
    this.id = id;
  }
}
```

```ts
// main.cp3
import console from "std/console";
import { Frame } from "./frame.cp3";

const f = new Frame(7);
console.log(f.id); // 7
```

An exported object literal with arrow-function members keeps those members across the boundary — the importer can call, destructure, and read them.

## Resolution and diagnostics

- The loader considers project files, standard module names, and package metadata (packages resolve through installed packages under `.cp3/packages/`, never through npm).
- A misspelled `std/…` specifier is **not** silently treated as a global: a bare `Math` is `CP3301`; import it in the form that module's registry entry documents instead.
- A package entry module with no exports is flagged at check time (`CP3511`, a warning).
- The whole module graph is analysed **before** code generation, so a type error in an imported module is reported against that module's own source, with its import path.

## Initialisation: once, in dependency order

Imported modules' top-level statements run **once**, in dependency order, before the importing module's body. Importing the same module from many files does not re-run it.

## Cycles: allowed, fragile

Circular imports exist in the test corpus and do not by themselves invalidate a program — but initialisation order inside a cycle is a fragile design point (a module may read a binding before the cycle partner has initialised it). Prefer one-directional dependencies: leaf utilities import nothing from their consumers; shared contracts live in a low-level module both sides import.

## One combined example

```ts
// lib.cp3
export const VERSION: string = "1.0";
export function greet(name: string): string {
  return `hello ${name}`;
}
export default function main(): string {
  return "entry";
}
```

```ts
import console from "std/console";
import main, { greet, VERSION } from "./lib.cp3";

console.log(`${greet("Ada")} v${VERSION}`); // hello Ada v1.0
console.log(main()); // entry
```

## Worker modules (a specialised module form)

CP3 has a language-level **worker** construct for CPU-bound or blocking work: a separate compilation unit with its own module state, communicating with the main thread over a typed channel. `Worker` and `Thread` are ambient — no import needed. The channel is typed by one annotation, `Thread<In, Out>`, on the worker's entry arrow (`In` = main→worker payload type, `Out` = worker→main; `undefined` in a direction means "no values travel that way"):

```ts
// worker_impl.cp3
export default (thread: Thread<f64, f64>) => {
  thread.on("message", (data) => {
    thread.postMessage(data * 2);
  });
};
```

```ts
import console from "std/console";

const w = new Worker("./worker_impl.cp3");
const reply = await w.request(14); // 28
console.log(`${reply}`); // 28
w.terminate();
```

- Inline form: `new Worker((thread: Thread<f64, f64>) => { … })` — an `async`-free arrow (an `async` worker arrow is rejected, `CP3914`) that may not reference enclosing/module state (`CP3909`); top-level functions, imports, builtins, and types stay visible. The file form exists precisely to give each worker its own module state.
- Worker side: `on("message", listener)`, `postMessage(value)`. Main side: `on("message", …)`, `on("error", …)`, `postMessage(value)`, `await w.request(value)`, `w.terminate()`. A throw inside the worker surfaces as an `"error"` event, not a crash.
- Payloads are deep-copied (numbers, strings, booleans, arrays, records, enums, unions/options of those). A non-copyable payload (a function, a handle, a class instance with function members) is `CP3907`; a payload not matching the direction's type is `CP3908`; sending into an empty direction is `CP3906`. A worker module with no default-export arrow carrying the annotation is `CP3905`.

## Common pitfalls

1. **Importing a name that is not exported** — compile-time error at the import. Check the export list (or `std` registry entry) first.
2. **Assuming the default export has a fixed name** — the importer chooses the local name; only its *existence* (at most one per module) is fixed.
3. **Expecting `export *` to forward the default** — it re-exports *named* exports only.
4. **Designing import cycles** — they compile, but initialisation order inside them is fragile. Point dependencies one way.
5. **Mutating an imported `const`** — exports are live bindings; treat imported `let`s as shared state and prefer accessor functions for controlled mutation.

## Recap

- Imports: default (your name), named (`{ add }`, `{ add as sum }`), namespace (`import * as m`), and combined forms.
- Exports: declaration forms, `export { … }` lists, `export *` barrels, and at most one `export default` (function, arrow, or object literal).
- Bindings are live; modules initialise once, in dependency order; the graph is type-checked whole before generation.
- Workers are typed-channel separate units (`Thread<In, Out>`), inline or file-based.

Next lesson: [Errors and exceptions](./02-errors.md) — what can go wrong at run time, what the compiler forbids, and how `throw`/`try`/`catch`/`finally` fit together.
