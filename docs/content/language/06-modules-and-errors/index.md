---
title: Splitting code into files, and handling mistakes
---
## What this lesson covers

Real programs span several files, and real programs fail. This chapter covers how files share code through a public surface, and how failures at run time are raised, caught, and cleaned up -- without confusing them with the compiler's own refusal messages.

## The words in plain language

- A **module** is one source file with a boundary: what it **exports** goes out, what it **imports** comes in, and everything else stays inside.
- A **specifier** is the string naming where to load from, such as `"std/console"` or `"./math.cp3"`.
- A **default export** is a module's one unnamed export, which importers name themselves; **named exports** carry fixed names.
- A **diagnostic** is a compiler message found *before* the program runs -- no `try` block can catch one.
- An **exception** is a run-time failure that unwinds to the nearest handler. To **throw** is to raise one deliberately, and in CP3 only `Error` objects (or subclasses) may be thrown.

```ts
import console from "std/console";

try {
  throw new Error("unavailable");
} catch (reason) {
  console.log(reason.message);
}
```

Expected output:

```text
unavailable
```

## The map of this chapter

- [Modules and exports](./01-modules.md) -- every import and export form, specifiers, live bindings, one-time initialisation, and export cycles.
- [Errors and exceptions](./02-errors.md) -- `throw` only `Error` objects, `try`/`catch`/`finally`, the `Error` type, and async failures that reject a promise until `await` rethrows them.

## Recap

- A module decides its public surface with exports; importers reach it by specifier, default, named, or namespace imports.
- Compile-time diagnostics stop the build and cannot be caught; run-time exceptions unwind to a handler.
- A `finally` block runs whenever control leaves the `try`, however it leaves.

Next lesson: [Modules and exports](./01-modules.md).
