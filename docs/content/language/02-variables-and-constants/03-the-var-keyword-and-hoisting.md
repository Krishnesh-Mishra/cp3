---
title: The var Keyword and Hoisting
---
## What this lesson covers

CP3 accepts a third declaration keyword, `var`, inherited from JavaScript. It mostly behaves like `let` — with one surprising difference that every CP3 reader must understand before trusting code that uses it: a `var` name exists (holding `undefined`) *before* its declaration line is reached. This lesson teaches that rule precisely, where `var` names are visible, and why new code should still prefer `let` and `const`.

## The words in plain language

- **Hoisting** is the compiler lifting a name's *existence* above its line, while leaving its *value* behind. In other words: the label is stuck on the wall early, but the box it points at only arrives when the declaration line runs. (The compiler term is "hoisted" because the name is treated as if it were declared at the top of its function.)
- `undefined` is CP3's "no value yet" marker — the same absent value a `let name;` declaration starts with (see [Declaring names](/language/02-variables-and-constants/01-declaring-variables-with-let-and-const)).
- A `var` binding belongs to the enclosing **function** (or the top level of the module), not to the small block it was written in. Where a name can be seen is its **scope** — the full picture is in [Scope and initialization](/language/02-variables-and-constants/05-scope-hoisting-and-initialization).

## The one surprising behaviour, with proof

```ts
import console from "std/console";

console.log(early);
var early = 5;
console.log(early);
```

Expected output:

```text
undefined
5
```

The statements, in order:

1. The first `console.log(early)` runs *before* the declaration line. With `let` or `const` this is a compile error (the scope lesson proves it). With `var` it is legal — and prints `undefined`, because the name was hoisted but its initializer (`= 5`) has not run yet.
2. The declaration line runs: the initializer assigns `5`.
3. The second print shows `5`.

In other words: **only the name is hoisted; the value is not.** The whole declaration does not move up — the first printed line proves it.

## Where a var name can be seen

Because `var` belongs to the enclosing function (or module top level), blocks do not contain it. The compiler collects `var` names by walking nested blocks, loop bodies, branches, and `try` bodies — but it never descends into a nested function: a `var` inside a function belongs to that function alone, not to the function that contains it.

An earlier read can observe the value before initialization.

```ts
function total(): f64 {
  var acc: f64 = 0;
  if (true) {
    var bonus: f64 = 2;
  }
  acc = acc + bonus;
  return acc;
}
```

`bonus` is usable after its `if` block, because it was never block-scoped — it belongs to `total`. Writing code this way is unnecessary. Recognising it is necessary when reading older JavaScript-shaped code, because `let bonus` in the same position would make the last lines a compile error.

## var is still a normally-checked binding

Hoisting changes *when the name exists*, not *how values are checked*:

- `var` names may be reassigned (`var total = 0; total = total + 2;`).
- The kind is still remembered: a `var` inferred as `i32` cannot later hold a string — or an `f64`.
- Writing `bonus = 3;` where `bonus` was declared `var bonus = 2;` inside a block is fine — it is the same function-scoped binding.

## Why this course still recommends let and const

The hoisted-`undefined` behaviour hides a class of bugs: a misspelled or premature read silently yields `undefined` instead of stopping the program. With `let`/`const`, reading a name before its declaration is a compile error, so the mistake is caught during writing. That is the entire argument:

| Keyword | Read before declaration line | Visible after its block ends? |
| --- | --- | --- |
| `let` / `const` | Compile error | No — block-scoped |
| `var` | Legal; value is `undefined` | Yes — function-scoped |

Use `const` when a name stays bound to the same value and `let` for reassignment. Use `var` when the declaration requires function scope.

## Common mistakes

- **Assuming the initializer hoists with the name.** It does not: before the line runs, the value is `undefined`.
- **Assuming `var` is block-scoped like `let`.** It is function-scoped; the name outlives its block.
- **Reading a `var` in a nested function and expecting the outer function's `var`.** Each function owns its own `var` names.
- **Porting `var` code mechanically.** When modernising old code, replace `var` with `let`/`const` block by block and let the compiler's "used before declaration / not in scope" errors identify where the old hoisting was load-bearing.

## Recap

- `var` hoists the *name* to the top of its function (or module); the *initializer* still runs at its own line.
- Reading a hoisted `var` before its line prints `undefined` — legal, and usually a smell.
- `var` is function-scoped: blocks, loops, and branches do not contain it; nested functions do not share it.
- New code: `const` by default, `let` when reassignment is needed.

Next lesson: [Types and inference](/language/03-data-types) — what kinds of values bindings may hold, and how the compiler checks them.
