---
title: "`if`/`else` and narrowing"
---
## What this lesson covers

`if` is the program's fork in the road: *if* the question is true, run this block; *else*, run that one. Its quieter superpower is **narrowing** — after a check, the compiler proves more about a value, which is what makes optional values (`T | undefined`) usable at all. This lesson teaches both, from the ground up.

## The words in plain language

- A **condition** is a `boolean` expression: a question answering `true` or `false`.
- A **block** is the `{ … }` group of statements that runs when the condition's branch is chosen.
- A **union type** such as `{ a: number } | undefined` means that the value is one of these kinds, without yet determining which one.
- **Narrowing** is the compiler eliminating kinds that a guard has ruled out. After `if (box === undefined) { return -1; }`, every surviving kind is non-`undefined`, so the rest of the function may treat `box` as `{ a: number }`.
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

An `else if` chain is just nested `if`s — read it top to bottom: the first true condition wins, and the final `else` catches everything else.

```ts
import console from "std/console";

function grade(score: number): string {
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

The condition of `if` (and of `while`, `do…while`, `for`, and the ternary `?:`) must be a `boolean`. `if (3)` or `if (count)` with a numeric `count` is a compile error (`CP3809`) — write `if (count > 0)`. This ban applies in both package modes. It is only the *condition position* that is strict: inside `!`, `&&`, and `||`, operands keep JavaScript truthiness (see [Boolean operators](./03-boolean-operators.md)).

## Narrowing: proofs the compiler accepts

These guards are all narrowing sites — patterns where the checker can eliminate union members:

- `typeof x === "number"` / `"string"` (and the `!==` forms). `typeof x === "object"` narrows to the object-like members, `null` included.
- `x === undefined` / `x !== undefined`, `x === null` / `x !== null` (the loose `==` forms match only the *same flavour* — `null == undefined` is `false` in CP3, unlike JavaScript; see [Boolean operators](./03-boolean-operators.md)).
- `if (x)` / `if (!x)` for a boolean `x`; for a *nullable* `x` (a union with `null`/`undefined`), the true branch narrows to the held-value subset.
- **Assignment narrowing:** after `v = 4`, a later read of `v` is known to be a `number`.
- **Member and chain receivers:** `if (node.next !== null) { node.next.value }` narrows through the chain.
- `bus.isValidEventName(name)`-style type guards from the standard library narrow a `string` to a declared key set (see [Global builtins](/language/99-global-builtins)).

```ts
function firstPresent(box: { a: number } | undefined): number {
  if (box === undefined) {
    return -1;
  }
  return box.a; // box is { a: number } here — the undefined arm already returned
}
```

### How the arms merge (and why early returns help)

After an `if`, the compiler sees the **union** of what each arm concluded. An arm that `return`s, `throw`s, `break`s, or `continue`s never reaches the merge — which is why the *guard-clause* style above ("rule out the bad case, then continue") narrows so cleanly: past the `if`, only the surviving kinds remain.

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

1. **Using a number as the condition.** `if (count)` → `CP3809`. Write the comparison.
2. **Reading a possibly-absent value without a guard.** `function f(x: string | undefined) { return x.length; }` is a compile error until a guard (`x !== undefined`, `if (x)`, …) narrows `x`. The error is the teacher: add the check.
3. **Expecting tag-based narrowing CP3 does not do.** There is **no** discriminated-union narrowing on literal tags: `if (shape.kind === "circle")` does *not* narrow a union of object shapes by `kind`. Test membership the supported ways (`typeof`, nullish checks, truthiness of the value itself, assignment) — or model the choices with a class hierarchy and `instanceof` (see [Inheritance](/language/04-values-and-objects/02-classes-and-interfaces/03-inheritance-and-abstract)).
4. **Testing a chain you then re-read differently.** Narrowing follows the exact receiver expression (`node.next`); storing `const n = node.next` first and guarding `n` is the reliable idiom when the chain is long.

## One combined example

```ts
import console from "std/console";

function label(v: number | string | undefined): string {
  if (v === undefined) {
    return "missing";
  }
  if (typeof v === "number") {
    return `number ${v}`; // v: number here
  }
  return `text ${v}`; // v: string here — the last surviving kind
}

console.log(label(undefined)); // missing
console.log(label(7)); // number 7
console.log(label("hi")); // text hi
```

## How it works underneath

The analyzer walks each arm with a *refined* type environment: entering the true arm applies the guard's elimination, entering the false arm applies its complement, and leaving the `if` joins (unions) the environments of arms that can fall through. Because `return`/`throw`/`break`/`continue` arms cannot fall through, guard clauses are the strongest narrowing tool — the code after them has exactly one surviving environment.

## How narrowing changes over time

Narrowing is **flow-sensitive, not declaration-sensitive**: reassigning a variable discards earlier narrowing (assignment narrowing replaces it with the assigned value's kind), and a closure that could run later does not inherit the narrowing of the point where it was written. Store the narrowed value in a fresh `const` when you need it to survive into a callback.

## Recap

1. `if`/`else if`/`else` choose one branch by a `boolean` condition — numbers as conditions are `CP3809`.
2. Supported guards (`typeof`, nullish equality, truthiness on booleans/nullables, assignment, member chains) narrow union types inside their branches.
3. Arms merge by union; arms that exit never merge — hence guard clauses.
4. Literal-tag discriminated-union narrowing does not exist in CP3.

Next lesson: [`switch`](./02-switch.md) — choosing among many labelled cases at once.
