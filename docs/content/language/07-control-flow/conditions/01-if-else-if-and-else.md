---
title: if, else if, and else
---
## What this lesson covers

`if` is the program's fork in the road: *if* the question is true, run this block; *else*, run that one. Its quieter superpower is **narrowing** â€” after a check, the compiler proves more about a value, which is what makes optional values (`T | undefined`) usable at all. This lesson teaches both, from the ground up.

## The words in plain language

- A **condition** is the expression inside `if (...)`: usually a `bool` question answering `true` or `false` (the boolean rule below states what else is accepted, and what is banned).
- A **block** is the `{ â€¦ }` group of statements that runs when the condition's branch is chosen.
- A **union type** such as `{ a: f64 } | undefined` means that the value is one of these kinds, without yet determining which one.
- **Narrowing** is the compiler eliminating kinds that a guard has ruled out. After `if (box === undefined) { return -1; }`, every surviving kind is non-`undefined`, so the rest of the function may treat `box` as `{ a: f64 }`.
- An **arm** is one branch of an `if` (the true arm, the false arm). After the `if`, the compiler merges what the arms concluded.

## The shape

```ts
import console from "std/console";

let count = 0;
if (count > 0) {
  console.log("items available");
} else {
  console.log("empty"); // empty
}
```

An `else if` chain is just nested `if`s â€” read it top to bottom: the first true condition wins, and the final `else` catches everything else.

```ts
import console from "std/console";

function grade(score: f64): string {
  if (score >= 90) {
    return "A";
  } else if (score >= 75) {
    return "B";
  } else if (score >= 60) {
    return "C";
  }
  return "retry";
}

console.log(grade(88)); // B
console.log(grade(40)); // retry
```

### The boolean rule (CP3 is stricter than JavaScript here)

The condition of `if` (and of `while`, `doâ€¦while`, `for`, and the ternary `?:`) must not be a **number**: `if (3)` or `if (count)` with a numeric `count` is a compile error (`CP3809`) â€” write `if (count > 0)`. It may not be a `void` result either (`CP3415`). Everything else passes: `bool` conditions do the everyday work, nullable guards such as `if (box)` are accepted, and string, array, and object conditions pass by truthiness. It is only the *condition position* that is strict: inside `!`, `&&`, and `||`, operands keep JavaScript truthiness (see [Logical Operators](/language/06-operators/03-logical-operators)).

## Narrowing: proofs the compiler accepts

These guards are all narrowing sites â€” patterns where the checker can eliminate union members:

- `typeof x === "f64"`, `"i32"`, `"string"`, `"bool"` â€” the exact declared name â€” (and the `!==` forms). `typeof x === "object"` narrows to the object-like members, `null` included.
- `x === undefined` / `x !== undefined`, `x === null` / `x !== null` (the loose `==` forms match only the *same flavour* â€” `null == undefined` is `false` in CP3, unlike JavaScript; see [Logical Operators](/language/06-operators/03-logical-operators)).
- `if (x)` / `if (!x)` for a boolean `x`; for a *nullable* `x` (a union with `null`/`undefined`), the true branch narrows to the held-value subset.
- **Assignment narrowing:** after `v = 4`, a later read of `v` is known to be a `f64`.
- **Member and chain receivers:** `if (node.next !== null) { node.next.value }` narrows through the chain.
- `bus.isValidEventName(name)`-style type guards from the standard library narrow a `string` to a declared key set (see [Global builtins](/language/15-global-built-ins)).

```ts
function firstPresent(box: { a: f64 } | undefined): f64 {
  if (box === undefined) {
    return -1;
  }
  return box.a; // box is { a: f64 } here â€” the undefined arm already returned
}
```

### How the arms merge (and why early returns help)

After an `if`, the compiler sees the **union** of what each arm concluded. An arm that `return`s, `throw`s, `break`s, or `continue`s never reaches the merge â€” which is why the *guard-clause* style above ("rule out the bad case, then continue") narrows so cleanly: past the `if`, only the surviving kinds remain.

```ts
import console from "std/console";

function describe(v: string | undefined): string {
  if (v === undefined) {
    return "nothing here";
  }
  return `text: ${v}`; // v is string here
}

console.log(describe(undefined)); // nothing here
console.log(describe("hi")); // text: hi
```

## Common pitfalls

1. **Using a number as the condition.** `if (count)` â†’ `CP3809`. Write the comparison.
2. **Reading a possibly-absent value without a guard.** `function f(x: string | undefined) { return x.length; }` is a compile error until a guard (`x !== undefined`, `if (x)`, â€¦) narrows `x`. The error is the teacher: add the check.
3. **Expecting tag-based narrowing CP3 does not do.** There is **no** discriminated-union narrowing on literal tags: `if (shape.kind === "circle")` does *not* narrow a union of object shapes by `kind`. Test membership the supported ways (`typeof`, nullish checks, truthiness of the value itself, assignment) â€” or model the choices with a class hierarchy and `instanceof` (see [Inheritance](/language/05-values-and-objects/objects/05-class-inheritance-and-abstract-classes)).
4. **Testing a chain you then re-read differently.** Narrowing follows the exact receiver expression (`node.next`); storing `const n = node.next` first and guarding `n` is the reliable idiom when the chain is long.

## One combined example

```ts
import console from "std/console";

function label(v: f64 | string | undefined): string {
  if (v === undefined) {
    return "missing";
  }
  if (typeof v === "f64") {
    return `f64 ${v}`; // v: f64 here
  }
  return `text ${v}`; // v: string here â€” the last surviving kind
}

console.log(label(undefined)); // missing
console.log(label(7)); // f64 7
console.log(label("hi")); // text hi
```

## How it works underneath

The analyzer walks each arm with a *refined* type environment: entering the true arm applies the guard's elimination, entering the false arm applies its complement, and leaving the `if` joins (unions) the environments of arms that can fall through. Because `return`/`throw`/`break`/`continue` arms cannot fall through, guard clauses are the strongest narrowing tool â€” the code after them has exactly one surviving environment.

## How narrowing changes over time

Narrowing is **flow-sensitive, not declaration-sensitive**: reassigning a variable discards earlier narrowing (assignment narrowing replaces it with the assigned value's kind), and a closure that could run later does not inherit the narrowing of the point where it was written. Store the narrowed value in a fresh `const` when you need it to survive into a callback.

## Recap

1. `if`/`else if`/`else` choose one branch by a condition â€” numbers as bare conditions are `CP3809`; other kinds pass by truthiness.
2. Supported guards (`typeof`, nullish equality, truthiness on booleans/nullables, assignment, member chains) narrow union types inside their branches.
3. Arms merge by union; arms that exit never merge â€” hence guard clauses.
4. Literal-tag discriminated-union narrowing does not exist in CP3.

Next lesson: [The switch Statement](/language/07-control-flow/conditions/02-the-switch-statement) â€” choosing among many labelled cases at once.
