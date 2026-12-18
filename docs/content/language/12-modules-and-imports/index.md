---
title: Modules and Imports
---
## What this chapter covers

Real programs span several files. This chapter teaches how files share code through a public surface: every **import** form (default, named, namespace, combined, side-effect), every **export** form (declarations, lists, re-exports, barrels, the one default), specifiers and resolution, live bindings, one-time initialisation in dependency order, and export cycles.

## The words in plain language

- A **module** is one source file with a boundary: what it **exports** goes out, what it **imports** comes in, and everything else stays inside.
- A **specifier** is the string naming where to load from, such as `"std/console"` or `"./math.cp3"`. A specifier starting with `./` or `../`, or ending in `.cp3`, names a local file; any other bare specifier names a package or a standard module.
- A **default export** is a module's one unnamed export, which importers name themselves; **named exports** carry fixed names.
- A **live binding** means an imported `let` reflects later changes made by the exporting module — the import observes the same variable, not a copy of its first value.

```ts
import console from "std/console";
import { add } from "./math.cp3"; // named import from a sibling file

console.log(`${add(2, 3)}`);
```

```ts
// math.cp3
export function add(a: f64, b: f64): f64 {
  return a + b;
}
```

Expected output:

```text
5
```

## The map of this chapter

- [Importing and Exporting Modules](/language/12-modules-and-imports/01-importing-and-exporting-modules) — every import and export form, specifiers, live bindings, one-time initialisation, type-only imports, and export cycles.

Related, in neighbouring chapters: [Throwing and Catching Errors](/language/11-error-handling/01-throwing-and-catching-errors) (failures at run time — this chapter's counterpart), and workers as specialised modules, taught in the standard library's [Concurrency chapter](/standard-library/25-concurrency/02-workers.md).

## Recap

- A module decides its public surface with exports; importers reach it by specifier, default, named, or namespace imports.
- Bindings are live; modules initialise once, in dependency order; the graph is type-checked whole before generation.

Next lesson: [Importing and Exporting Modules](/language/12-modules-and-imports/01-importing-and-exporting-modules).
