---
title: Error Handling
---
## What this chapter covers

Real programs fail: input is malformed, a range is exceeded, a file is missing. This chapter teaches how failures are raised, caught, and cleaned up at run time — `throw` (only `Error` objects may fly), `try`/`catch`/`finally`, the `Error` family of throwable classes, and how async failures reject a promise until `await` rethrows them. Compile-time **diagnostics** are a different thing entirely: they stop the build before anything runs, and no `try` block can catch one.

## The words in plain language

- A **diagnostic** is a compiler message found *before* the program runs — a type error, a missing name. Diagnostics cannot be caught; fix them in the source.
- An **exception** is a run-time failure that unwinds to the nearest handler. To **throw** is to raise one deliberately; in CP3 only `Error` objects (or subclasses) may be thrown.
- A **catch binding** names the thrown `Error` in the handler block: `catch (reason) { ... }`. A bare `catch { ... }` is also legal when the error itself is not needed.
- A **`finally`** block runs whenever control leaves the `try` — by falling through, by `return`, or by a throw — which makes it the cleanup primitive.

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

- [Throwing and Catching Errors](/language/11-error-handling/01-throwing-and-catching-errors) — `throw` only `Error` objects, `try`/`catch`/`finally`, run-time failures the language itself raises, async failures as rejections, and the reliable-error-paths checklist.
- [Error Objects](/language/11-error-handling/02-error-objects) — the ambient `Error` family and subclasses, their fields (`message`, `name`, `stack`, `cause`, `errors`), `Error.captureStackTrace`, and choosing a subclass.

## Recap

- Compile-time diagnostics stop the build and cannot be caught; run-time exceptions unwind to a handler.
- Only `Error` values may be thrown; `catch` receives them typed as `Error`; `finally` always runs.
- A throw inside an async function rejects its promise; `await` rethrows at the awaiting line.

Next lesson: [Throwing and Catching Errors](/language/11-error-handling/01-throwing-and-catching-errors).
