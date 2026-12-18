---
title: Reassigning Variables
---
## What this lesson covers

The previous lesson created labels. This lesson moves them: **assignment** (putting a new value behind an existing name), the short-hand updates (`+=`, `++`, `--`), and the precise list of changes CP3 rejects so a mistaken change never silently becomes a running bug.

## The words in plain language

- **Assignment** is the statement `name = value;`. Interpret it as "the label `name` now points at this value", never as an equality claim in the mathematical sense. The `=` in CP3 is an action (performed at that point), not a claim (valid forever).
- A **compound assignment** such as `+=` combines reading the current value, applying an operation, and storing the result: `total += 5;` means exactly `total = total + 5;`, in one line.
- **Increment** (`++`) adds one; **decrement** (`--`) subtracts one. As a *statement* (`count++;`) they update the binding. As an *expression* (`let next = count++;`) the value of the expression is the value *before* the update — and `++count` is the value *after*. The example below states the complete rule.
- A **const reassignment error** is the compiler refusing any attempt to move a `const` label, however it is disguised (`=`, `+=`, `++`, or from inside a closure). One rule, every disguise rejected.

## The core pattern, combined

```ts
import console from "std/console";

let total = 0;
total = total + 5;
total += 3;
total++;

let before = total++;
let after = ++total;

console.log(`${total} ${before} ${after}`);
```

Expected output:

```text
11 9 11
```

Step by step:

1. `total = total + 5;` — plain assignment. `total` becomes 5.
2. `total += 3;` — compound assignment, identical meaning. `total` becomes 8.
3. `total++;` — increment as a statement. `total` becomes 9. (The old value is thrown away; nobody asked for it.)
4. `let before = total++;` — increment as an *expression*. A **postfix** increment (`total++`, operator after the name) yields the value **before** the update: `before` gets 9, and only then does `total` become 10.
5. `let after = ++total;` — a **prefix** increment (`++total`, operator before the name) updates first, then yields: `total` becomes 11, and `after` gets 11.

So the printed line is `11` (the final `total`), `9` (`before`), `11` (`after`).

This is exactly the distinction the example exists to show: prefix versus postfix is readily misread while skimming. The safe habit is to use `++`/`--` **only as standalone statements** (`total++;`), never inside a larger expression, until the difference is second nature. Then the rule costs nothing: postfix yields the old value, prefix yields the new one.

## What the compiler rejects — every disguise

All four of these are compile errors (`CP3408`, "cannot reassign to const"):

```ts
const limit = 10;
// limit = 20;      // plain reassignment
// limit += 1;      // compound reassignment
// limit++;         // increment

function sneaky(): undefined {
  // limit = 30;   // reassignment from inside a function that captured it
}
```

The last one is the surprising case: capturing a `const` name in a function (a **closure** — defined in the [Functions chapter](/language/08-functions-and-closures/05-closures)) does not unlock it. A captured `const` stays read-only forever, wherever it is touched. A captured `let`, by contrast, may be updated through the closure, and the change is visible both inside and outside — the closures lesson proves this with running code.

## Assignment still obeys the type

Assignment never changes a binding's kind. The annotated or inferred type from the declaration lesson guards every assignment:

```ts
let title = "Draft";
// title = 42; // compile-time error: type mismatch (string vs f64)

let chosen: f64 | undefined = undefined;
chosen = 12; // fine: 12 is a f64, and numbers are allowed
```

Notice the second example: when the declaration annotation admits several kinds (a **union**, written with `|`), assignments may use any of them. Without such an annotation, "inferred once, fixed forever" is the rule.

## Updating fields and elements is a different action

Assignment moves a *label*. Writing through a label to change what it points at is a separate operation, and `const` does not block it:

```ts
import console from "std/console";

const scores: f64[] = [7, 8];
scores[1] = 9;
scores.push(10);

const config = { retries: 2 };
config.retries = 3;

console.log(`${scores.length} ${scores[1]} ${config.retries}`);
```

Expected output:

```text
3 9 3
```

The labels `scores` and `config` never moved; the *contents* changed. The [Mutability](/language/02-variables-and-constants/04-mutability-and-immutability) lesson is devoted to this distinction, because confusing the two is the root of most confusion about `const`.

## Assignment order

In `total = total + 5;` the right-hand side is fully evaluated *first* (reading the old `total`), and only then is the label moved. That is why self-referential updates like `count = count + 1;` work, and why swaps need a third name or the destructuring trick taught in [Destructuring](/language/02-variables-and-constants/06-destructuring):

```ts
let left = 1;
let right = 2;
let temp = left;
left = right;
right = temp;
```

`left` is now 2 and `right` is 1. (Destructuring assignment does the same swap in one line — see that lesson.)

## Fresh literals and native updates

Two further contexts:

- **Assignment to a field of a fresh object literal** is checked against the literal's shape: adding a brand-new field name to a value whose shape is already fixed is an excess-property error. The [object shapes lesson](/language/05-values-and-objects/objects/02-object-shapes-and-interfaces) covers exactly when extra fields are allowed.
- **Numeric updates** are range-checked at the width of the type: incrementing a `u8` that already holds 255 throws at run time instead of wrapping to 0. This is taught, with catchable traps, in [Numeric rules](/language/04-numbers/03-numeric-rules).

## Common mistakes

- **Using `++` inside a larger expression while skimming.** It changes the value mid-expression. Use it as its own statement.
- **Reassigning a `const` through a closure.** Captured `const` names stay locked everywhere.
- **Assigning a new kind to a `let`.** Replace the value, never the kind — or annotate a union at declaration.
- **Rebinding instead of mutating.** `scores = [9, 9];` moves the label (needs `let`); `scores[1] = 9;` changes a contents slot (works through `const`). Choose the intended action.

## Recap

- `name = value;` moves the label to a new value; the right side runs first.
- `+=` is `= (+)` spelled shorter; `name++` as a statement adds one.
- Prefix `++name` yields the new value; postfix `name++` yields the old — use them as statements only until the difference is second nature.
- Every disguise of const reassignment (`=`, `+=`, `++`, through a closure) is a compile error.
- Changing contents through a label (`scores[1] = 9`) is not reassignment, and `const` allows it.

Next lesson: [`var`: the legacy way](/language/02-variables-and-constants/03-the-var-keyword-and-hoisting) — the older keyword and its one surprising behaviour.
