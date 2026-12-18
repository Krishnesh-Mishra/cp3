---
title: Importing and Exporting Modules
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
import def, * as ns from "./math.cp3"; // default plus namespace at once
import "./setup.cp3"; // side-effect import: run the module, bind nothing
```

Rules that matter:

- **Standard modules** (`std/console`, `std/collections`, …) each expose specific forms — follow the [standard-library overview](/standard-library/00-overview) per module. For example `std/console` uses a default namespace (`console.log`), while `std/collections` uses named exports (`{ Map }`). Some names are not modules at all: `Buffer`, `Blob`, `File`, and `EventEmitter` are language builtins, always in reach with no import — and there is no `std/data`, `std/buffer`, or `std/events` module to import them from, so importing any of those specifiers is the same unknown-module error as importing `std/randomlib`.
- **Project modules** use relative specifiers like `"./math.cp3"`. The classification rule is mechanical: a specifier starting with `./` or `../`, or ending in `.cp3`, names a **local file** (`"x.cp3"` is a local file); any other bare specifier (`"x"` with no dot) names a **package**.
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
export { add as sum } from "./math.cp3"; // re-export one name, renamed
export * as math from "./math.cp3"; // re-export the whole module as one namespace name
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

A **worker** is a separate compilation unit with its own module state, communicating with the main thread over a typed channel (`Thread<In, Out>` on the entry arrow; payloads are deep-copied across the boundary, and the contract is enforced with its own diagnostic family, `CP3905`–`CP3916`). `Worker` and `Thread` are ambient names.

Workers are a threading facility, so they are taught once, in the standard library's [Concurrency chapter](/standard-library/25-concurrency/02-workers.md) — entry shapes (file and inline), message shapes, payload copyability, and termination rules — with the async-versus-parallel line drawn in [Workers and Threads](/language/13-async-programming/parallel/02-workers-and-threads). Do not start a worker without reading those rules: an unannotated inline entry, a computed (non-literal) path, or a function payload are all refused at check time by design.

## Type-only imports

For annotation-only use, the `std/*/types` modules (for example `std/url/types`, `std/date/types`) export type names without loading any runtime code: type-only imports exercise no runtime loader and cannot be used as values. Reach for them when a field or parameter kind names a standard type but no constructor is called in that file. (The collections family has no `std/collections/types` module — `Map`, `Set`, and friends name their types directly.)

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
- Workers are typed-channel separate units (`Thread<In, Out>`), taught in the standard library's Concurrency chapter; `std/*/types` modules provide annotation-only type names with no runtime load.

Next lesson: [Throwing and Catching Errors](/language/11-error-handling/01-throwing-and-catching-errors) — what can go wrong at run time, what the compiler forbids, and how `throw`/`try`/`catch`/`finally` fit together.
