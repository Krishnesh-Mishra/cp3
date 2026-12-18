---
title: Type Narrowing
---
## What this lesson covers

A union value (`f64 | string`, `Node | null`) is precise — but unusable until the code proves which case it is in *at that point*. That proof is **narrowing**: after a supported check, the compiler knows more about the value on the following lines and permits use at the narrower kind. This lesson covers every supported guard, the two ways narrowing is lost, and the explicit override (`!`) for cases where presence is certain but cannot be proven by the checker.

## The words in plain language

- **Narrowing** means the compiler shrinking a union to the members still possible after the check. After `if (typeof v === "f64")`, inside that branch `v` is known to be a `f64` — even though its declared kind is still the union everywhere else.
- A **guard** is the check that does the proving: a `typeof` test, an `=== undefined` test, a truthiness test, an assignment, or one of the special documented calls below.
- An **arm** is one branch of an `if`. Each arm narrows independently; after the `if`, the compiler merges what the arms concluded. An arm that always leaves the function (`return`, `throw`, `break`, `continue`) never reaches the merge, which is why the early-return pattern below works.
- The **non-null assertion** `value!` is an explicit override stating that the value is present. It removes the nullish members from the kind at that spot — and if that statement is wrong, it throws at run time. It is an assertion by the programmer, not a proof by the compiler.

## The core pattern

```ts
import console from "std/console";

let v: f64 | string = 5;

if (typeof v === "f64") {
  console.log("num");
} else {
  console.log("str");
}

let maybe: f64 | undefined = undefined;
if (maybe !== undefined) {
  console.log(`${maybe + 1}`);
} else {
  console.log("none");
}
```

Expected output:

```text
num
none
```

1. `typeof v === "f64"` proves the f64 case in the true arm (and the string case in the else arm). Inside the true arm, arithmetic on `v` would be legal; outside any guard, `v + 1` is a type mismatch error, because `v` might be text.
2. `maybe !== undefined` proves presence in the true arm. The else arm keeps the `undefined` case — and the merge point after the `if` restores the full union, because neither arm assigned anything.

## The supported guards, complete list

Each of these narrows in CP3 today:

| Guard | What it proves |
| --- | --- |
| `typeof x === "f64"` (or any exact scalar name — `"i32"`, `"u32"`, `"f32"`, …), `"string"`, `"bool"` (and the `!==` forms) | `x` is exactly that kind in the true arm |
| `x === undefined` / `x !== undefined` | `x` is / is not the absent value |
| `x === null` / `x !== null` | `x` is / is not the explicit empty value |
| `if (x)` / `if (!x)` | Truthy/falsy subset: for nullable values, the true arm is present; for `bool`, the kind itself |
| Assignment: `v = 4;` then reading `v`; field assignment `this.v = 10;` then reading `this.v` in the same method | Reads after an assignment see the assigned value's narrowed kind — for a field, via the field's declared union |
| Member chains: `node.next !== null`, `this.n === undefined` | The checked member (`node.next`, `this.n`) is narrowed inside the arm |
| `bus.isValidEventName(name)` on a typed `EventEmitter` | `name` is one of the declared event names inside the arm (see [Global builtins](/language/15-global-built-ins/01-event-emitter)) |

The **early-return pattern** is the everyday idiom these guards enable:

```ts
import console from "std/console";

class Node {
  value: f64;
  constructor(value: f64) {
    this.value = value;
  }
}

function valueOf(n: Node | null): f64 {
  if (n === null) {
    return 0;
  }
  return n.value;
}

console.log(`${valueOf(new Node(2))} ${valueOf(null)}`);
```

Expected output:

```text
2 0
```

After the `if` returns on the null case, every surviving path has a present `n`, so `n.value` is legal with no `else` needed. (This is the exact shape of a compiler-suite test.)

## How narrowing is lost

Narrowing is a *local proof*, and CP3 discards it the moment the proof stops being true:

1. **Assignment invalidates.** `if (n.next !== null) { n.next = null; n.next.value }` is an error (`CP3401`, "may be null"): the assignment inside the arm destroyed the very fact the guard proved. Test files pin this exact scenario.
2. **Leaving the arm restores the union.** Code after the `if` sees the declared union again (merged from both arms), unless an arm left the function.

In other words: narrowing is not a property the value carries around; it is knowledge the compiler holds *at a point in the code*, valid until something changes the value.

## The non-null assertion

```ts
const n: { value: f64 } | null = { value: 42 };
console.log(`${n!.value}`);
```

`n!` asserts "present" and reads `.value` directly. If the value is actually `null`, the assertion throws a catchable error at run time instead of reading a field of nothing (the test suite catches exactly this). Use `!` only where presence is guaranteed by something the compiler cannot see — and prefer a guard whenever a guard can see it, because a guard documents *why* the value is safe.

Related spellings in class code: `value!: f64` on a field is a **definite-assignment** marker — "a constructor will assign this before use" — which lets a field skip its initializer check. And `expr as Type` is a **cast**: for class types it re-labels the kind without verifying it (verify with `instanceof` when it matters); for native numeric types it performs a *checked conversion* that throws when the value does not fit — taught in [Numeric rules](/language/04-numbers/03-numeric-rules).

## Two boundaries of narrowing

Two boundaries:

- CP3 does **not** implement discriminated-union narrowing by literal tags: there is no implicit partition on `x.kind === "a"`. Guard on the value itself (`x === undefined`, `typeof x`, field presence) instead.
- A union made only of string literals (`"a" | "b"`) is judged at assignability sites as its base family; narrow it with ordinary `===` comparisons, exactly as with `string`.

## Common pitfalls

- **Using a union member directly.** `let w = v + 1;` where `v: f64 | string` is a compile error until a `typeof` guard proves the `f64` case.
- **Assigning inside a guarded arm, then reading the old proof.** The assignment voids the narrowing; re-guard after assigning.
- **Reaching for `!` as a first resort.** Every `!` is a potential runtime throw if the underlying assumption stops holding. Prefer the guard that explains itself.
- **Expecting narrowing to survive the `if`.** After the merge point the union is back — unless the arm returned, threw, broke, or continued.

## Recap

- Narrowing = a guard proves a narrower kind *at that point*; arms merge afterwards, and early exits skip the merge.
- Supported guards: `typeof`, nullish equality, truthiness, assignment, member/`this` chains, and documented narrowing calls such as `isValidEventName`.
- Assignment inside an arm invalidates the proof.
- `value!` asserts presence and throws when wrong — use sparingly, guard preferably.

Next lesson: [Heterogeneous unions and arrays](/language/09-advanced-types/03-heterogeneous-unions-and-arrays).
