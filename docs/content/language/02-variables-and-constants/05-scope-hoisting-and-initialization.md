---
title: Scope, Hoisting, and Initialization
---
## What this lesson covers

Two questions that are often merged into one, separated here: *where can a name be seen* (**scope**), and *what value does it hold at a given moment* (**initialization**). This lesson teaches block scope for `let`/`const`, the read-before-declaration error, shadowing (a nested name hiding an outer one), loop scope, and how closures interact with lifetime. The `var` keyword's special hoisting was taught in [Bindings](/language/02-variables-and-constants/03-the-var-keyword-and-hoisting); this page summarises it where it belongs in the full picture.

## The words in plain language

- **Scope** is the region of code where a name can be used. A block `{ ... }` acts as a room for naming purposes: names declared inside are visible inside the room, and the room's labels cease to be visible on exit. In other words, scope states *where a label means something*.
- A **block** is a `{ ... }` group of statements: a function body, an `if` arm, a loop body, or a bare block written explicitly in the source.
- **Initialization** is a binding receiving its first value. For `let x = 5;` that happens on the declaration line. For an unannotated `let x;` CP3 starts the binding at `undefined`; a plainly annotated `let x: i32;` starts at `0` instead (see Missing initializers below). Declaration and initialization are usually the same line — but with `var` they come apart (below).
- **Shadowing** is declaring a name in a nested scope that hides an outer name of the same spelling. Inside the nested scope the inner binding wins; the outer one is untouched and reappears when the nested scope ends.
- Reading a `let`/`const` name **before its declaration** in the same scope is a compile-time error in CP3. (JavaScript programmers may know a similar rule as the temporal dead zone; CP3 refuses the program — there is no run-time "dead zone" value to observe.)

## Block scope: rooms within rooms

```ts
import console from "std/console";

function calculate(): f64 {
  let result: f64 = 1;
  {
    const temporary = 2;
    result = result + temporary;
  }
  return result;
}

console.log(`${calculate()}`);
```

Expected output:

```text
3
```

- `result` belongs to `calculate`'s room, so the inner block can read and update it.
- `temporary` belongs to the inner block's room only. After the closing `}`, the name means nothing: `console.log` of `temporary` after the block is a compile error ("cannot find the name"). Keep declarations close to their first use, inside the smallest room that needs them.

Loop headers follow the same rule: `for (let counter = 0; ...)` — `counter` lives for the loop only and does not leak afterwards (a test pins this: reading `counter` after the loop is an error). Each iteration also gets its own binding for closures to capture — the [Closures lesson](/language/10-functions-and-closures/05-closures) proves `0 1 2` with running code.

## Reading before the declaration

```ts
// console.log(value); // compile-time error with let/const
let value = 3;
```

With `let` or `const`, CP3 diagnoses the early read and refuses to build. There is no "it prints the later value" and no `undefined` surprise — the mistake is caught in `cp3 check`, at the exact line, while it can still be fixed. Write declarations before their uses.

## var, summarised in one paragraph

`var` plays by classic JavaScript rules, taught fully in [The var Keyword and Hoisting](/language/02-variables-and-constants/03-the-var-keyword-and-hoisting): the *name* is hoisted to the enclosing function (or module top level) and reads as `undefined` before its line; the *initializer* runs only when its line runs; blocks, loops, branches, and `try` bodies do not contain it; nested functions never share it. The rule in one sentence: **`let`/`const` — the name exists from its line, inside its block; `var` — the name exists from the top of its function, everywhere in that function.**

## Missing initializers

```ts
import console from "std/console";

let value;
console.log(value);
let selected: f64 | undefined;
if (value === undefined) {
  selected = 12;
}
console.log(`${selected}`);
```

Expected output:

```text
undefined
12
```

An un-annotated `let value;` starts at `undefined` (printed above). When the name will later hold a real kind, annotate the complete set of states — `f64 | undefined` — so the checker verifies both the absent start and the later assignment, and every read records that the absent case is possible. A missing initializer is never a way to opt out of the kind system. The annotated-plain case is the exception to the absent start: `let n: i32;` with no initializer starts at `0` (and `string` at `""`, `bool` at `false`, `f64` at `0.0`) — only unannotated names and unions containing `undefined` start absent.

## Shadowing, used deliberately

```ts
import console from "std/console";

let x = 1;
{
  let x = 2;
  console.log(`${x}`);
}
console.log(`${x}`);
```

Expected output:

```text
2
1
```

Inside the block, `x` means the inner binding; after it, the outer `x` is visible again, unchanged. Redeclaring the *same* name in the *same* scope is a duplicate-declaration error (`CP3303`) — shadowing is only possible across a scope boundary. Use shadowing sparingly (short-lived inner computations, loop variables); distinct names are usually clearer, and a closure defined in the inner scope keeps seeing the inner binding even after the block ends.

## Functions, modules, and lifetime

- A function body is its own scope. A nested function does **not** inherit its caller's locals merely by being called there; it sees the names of the scope where it was *written*, plus anything it captures (the closures lesson's subject).
- Module-level bindings belong to the module and can outlive any single function call; exported ones are observable by importers. Module rules live in [Modules](/language/15-modules-and-imports/01-importing-and-exporting-modules).
- Scope is about *name visibility in source*, not about where bytes live. A closure that captures a binding keeps that binding's state alive after the defining block or function returns:

```ts
function makeCounter(): () => f64 {
  let count = 0;
  return () => {
    count = count + 1;
    return count;
  };
}
```

The returned function outlives `makeCounter`, so `count` must survive too. Never infer "stack-allocated" or "freed at `}`" from scope alone — storage and lifetime are the compiler's business (see [Closure storage](/internal-engineering/06-optimization-inventory/03-ownership-and-garbage-collection) for the honest machinery).

## Common mistakes

- **Reading a `let` before its line** expecting `undefined` (that is `var`'s behaviour). With `let`/`const` it is a compile error — declare first.
- **Assuming a loop counter leaks.** `for (let i = ...)` scopes `i` to the loop.
- **Assuming `var`'s initializer hoists.** Only the name does.
- **Confusing a same-scope redeclaration with shadowing.** Same room: `CP3303` error. Nested room: legal shadow.
- **Treating block exit as proof a captured value died.** A reachable closure keeps its captures alive.

## Recap

- Scope = where a name can be seen; blocks are rooms, and `let`/`const` names live and die with their room.
- Read-before-declaration is a compile error for `let`/`const`; among value bindings only `var` hoists its name (as `undefined`) to function scope — function declarations and type aliases also hoist, within their block.
- `let x;` starts at `undefined`, but a plainly annotated `let n: i32;` starts at `0`; annotate unions (`T | undefined`) when absence is a real, readable state.
- Shadowing needs a scope boundary; closures capture by their written scope and can extend a binding's lifetime.

Next lesson: [Destructuring](/language/02-variables-and-constants/06-destructuring) — unpacking lists and objects into several names at once.
