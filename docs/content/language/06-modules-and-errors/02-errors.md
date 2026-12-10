---
title: "Errors and exceptions"
---
## What this lesson covers

Programs fail in two completely different ways, and confusing them is the root of most error-handling bugs:

1. **Compile-time diagnostics** — the checker found a problem in your source and refuses to build the program. No `try` block can catch these; they happen *before* the program exists.
2. **Run-time failures (exceptions)** — the program is running and something goes wrong that only running can reveal: a file that does not exist, an array index past the end, a value you `throw` yourself.

This lesson covers the second category in detail: CP3's strict `throw` rule, `try`/`catch`/`finally`, the `Error` type and its subclasses, async rejection, and the hard failures that terminate the program.

## The words in plain language

- A **diagnostic** is a compiler message with a stable code (`CP3509`), a file, line, and column. It prevents the build.
- An **exception** is a run-time signal that unwinds execution to the nearest matching handler.
- To **throw** is to raise an exception deliberately.
- A **`try` block** is a guarded region: "run this; if it throws, jump to my handler".
- A **`catch` clause** is the handler. Its binding (if you declare one) holds the thrown `Error`.
- A **`finally` block** is cleanup that runs whenever control leaves the `try` — normally, by throw, or by `return`.
- An **Error object** carries a `message` (what happened), a `name` (the kind), a `stack` (where it happened), and an optional `cause` (the error this one wraps).
- A promise **rejects** when an async operation fails instead of producing a value; `await` turns that rejection back into a throw at the `await` site.

## First: compile-time diagnostics (not catchable)

When the compiler rejects a program it prints a stable line — source path, line, column, severity, code, message — and, in the CLI, writes a standalone HTML page to the operating system temp directory ranking three documentation sections by text similarity (scores are overlap, not confidence). Fix the *earliest* relevant diagnostic first; later ones are often follow-on noise. `cp3 docs` browses the bundled guide.

No source-level construct catches a diagnostic, because the program was never built. A `try` block never intercepts a `CP3…` diagnostic; the source must be corrected.

## `throw`: only `Error` objects may fly

CP3 restricts thrown values more strictly than JavaScript: **only `Error` objects (or subclasses) may be thrown**. Throwing a string, a number, or anything else is a compile error (`CP3509`), reported before the program is ever built:

```ts
import console from "std/console";

try {
  throw new Error("unavailable");
} catch (reason) {
  console.log(reason.message); // unavailable
}
```

```ts
// throw "boom";  // CP3509 — strings cannot be thrown
// throw 42;      // CP3509 — numbers cannot be thrown
```

(The conformance suite pins exactly this: `catch_thrown_string` and `catch_thrown_number` are expected `CP3509` errors, while `catch_thrown_from_function` exercises the legal path through a function boundary.)

## `catch`: with and without a binding

The caught binding is typed `Error` directly — no narrowing or `instanceof` needed to read `.message`. Its scope is the catch body only. And a binding is **optional**: bare `catch { … }` is legal when you only need to react, not inspect:

```ts
import console from "std/console";

try {
  throw new Error("x");
} catch {
  console.log("caught"); // caught — no binding declared
}

try {
  throw new TypeError("wrong kind");
} catch (e) {
  console.log(e.name); // TypeError
  console.log(e.message); // wrong kind
}
```

Error subclasses available as built-ins, all extending `Error`: `TypeError`, `RangeError`, `SyntaxError`, `ReferenceError`, `EvalError`, `URIError`, and `AggregateError` (which additionally carries a list of contained errors — it is what multi-way promise combinators reject with). Printing an error shows `Name: message` (a caught `new Error("boom")` prints `Error: boom`).

A throw raised inside a function propagates to the enclosing handler; a throw inside a `catch` propagates to the *next outer* handler; `throw`ing the caught value again (rethrow) is the way to add context without losing the original:

```ts
import console from "std/console";

function load(): number {
  throw new RangeError("index 9 out of range");
}

try {
  try {
    load();
  } catch (e) {
    console.log(`inner saw: ${e.message}`);
    throw e; // rethrow — outer handler decides
  }
} catch (outer) {
  console.log(`outer saw: ${outer.message}`);
}
// inner saw: index 9 out of range
// outer saw: index 9 out of range
```

## `finally` and `return` inside `finally`

The `finally` block runs when control leaves its `try`/`catch` by **any** route: normal completion, a caught throw, or a `return`. Use it for symmetric cleanup (closing, releasing, restoring):

```ts
import console from "std/console";

function loadValue(): number {
  try {
    return 7;
  } finally {
    console.log("cleanup"); // cleanup — runs before the return completes
  }
}

console.log(`${loadValue()}`); // cleanup (printed first), then 7
```

> **CP3 differs from JavaScript here — read carefully.** A `return` *inside* `finally` does **not** override the pending completion in CP3. The `finally` block runs, the `finally`'s return value is **discarded**, and the original completion (the `try`/`catch`'s return or throw) proceeds. The compiler warns (`CP3510`): "in TS/JS, `return` inside `finally` overrides a pending return/catch completion; in cp3 the value is ignored". Do not return from cleanup code.

## Run-time failures from the language itself

Not every failure is a `throw` you wrote. The runtime raises catchable `Error`s for value-dependent failures, among them:

- **Array index out of range** read/write: throws an `Error` naming the index and length (`index 3 out of range for length 3`) — catchable with `try` (see [Creating, reading, and length](/language/04-values-and-objects/04-arrays/01-creating-and-indexing)).
- **Standard-library failures** (filesystem, crypto envelopes, dynamic encodings, typed-buffer access): each API page states whether the failure throws synchronously, rejects a promise, or resolves with a result object carrying a status (for example `process.exec` rejects when a process cannot launch, but a child that exits non-zero *resolves* with its `exitCode`).

And some failures are **hard stops** — not catchable at all. They print `cp3: RangeError: …` / `cp3: TypeError: …` to stderr and exit the process, because no meaningful recovery exists at that point:

- String `text[i]` out of range (byte index) — hard RangeError.
- `String.fromCodePoint` with an invalid Unicode number — hard RangeError.
- `matchAll` with a non-global pattern; `replaceAll` with a non-global pattern — hard TypeError.

Hence the practical rule: **guard what you index, and pass a `g` flag to patterns** — those two habits avoid nearly every hard stop that comes up in practice.

## Async failures: rejection is throw-at-await

An `async` function that throws does not throw at the call site; its promise **rejects**. `await` re-raises that rejection in the awaiting code, so the same `try`/`catch` shape works:

```ts
import console from "std/console";

async function fail(): Promise<number> {
  throw new Error("x");
}

try {
  await fail();
} catch (e) {
  console.log("async-caught"); // async-caught
} finally {
  console.log("async-finally"); // async-finally
}
```

Unhandled rejections (a rejected promise nobody awaits or catches) terminate the program with the error's message at exit — the runtime treats them as fatal, by design, so failures never vanish silently.

## One combined example

```ts
import console from "std/console";

function parsePort(text: string): number {
  const n = Number(text); // (global conversion — see Global builtins)
  if (n !== n) {
    throw new Error(`not a number: ${text}`);
  }
  return n;
}

try {
  console.log(`${parsePort("8080")}`); // 8080
  console.log(`${parsePort("eighty")}`); // throws before printing
} catch (e) {
  console.log(`failed: ${e.message}`); // failed: not a number: eighty
} finally {
  console.log("done"); // done
}
```

## Writing reliable error paths (checklist)

1. Decide per operation — deliberately — whether failure is a thrown/rejected error, a returned result, or a status in a result object. Read that API's contract; never write one generic catch policy for all APIs.
2. Catch only where you will *recover, translate, or clean up*. A catch that swallows and continues usually converts a loud bug into quiet corruption.
3. Preserve the original `Error` (message, cause, stack) when adding context; rethrow rather than replacing, unless translation is the point.
4. Use `finally` for symmetric cleanup across success, failure, and `return` paths — without returning from it.
5. Test the failure branch you documented: thrower, propagator, nearest handler, rethrow, and `finally`-on-return are all pinned in `tests/cases/errors` — mirror them in your own tests.

## Common pitfalls

1. **`throw "boom"` / `throw 42`** → `CP3509`. Only `new Error(…)` and subclasses fly.
2. **Catching compiler diagnostics** — impossible; diagnostics happen before the program exists.
3. **`return` in `finally`** → discarded, with `CP3510`. Cleanup only.
4. **Assuming every runtime failure is catchable** — string byte-index and invalid-code-point failures are hard exits. Guard indexes; validate code points.
5. **Catching and discarding** — where nothing changes, do not catch; let the exception propagate to a handler that acts.

## How throwing is represented in generated code

"Thrown" values in the generated code are boxed `Error` handles with a discriminated payload; the compiler restricts the static type of `throw` expressions to `Error` and its subclasses, types the catch binding as `Error`, and lowers `try` to the runtime's exception machinery while `finally` is implemented as an explicit completion-preserving wrapper (which is exactly why a `return` inside it cannot override). The `CP3510` warning marks the point where this design differs from JavaScript, so that the difference is explicit rather than silent.

## Recap

- Diagnostics (compile time, `CP3…` codes) are uncatchable; exceptions (run time) are handled by `try`/`catch`/`finally`.
- Only `Error` objects may be thrown (`CP3509` otherwise); the catch binding is an `Error` with `message`, `name`, `stack`, `cause`; bare `catch {}` is legal.
- `finally` always runs; `return` inside it is discarded (`CP3510`).
- Async failures reject, and `await` raises them where you can catch them; unhandled rejections are fatal.
- Some language-level failures are hard exits (string byte index, invalid code point, non-global pattern) — programme around them by guarding, not catching.

Next chapter: [Native types](/language/07-native-types/00-overview/) — fixed-width numbers, typed arrays, and byte-level data.
