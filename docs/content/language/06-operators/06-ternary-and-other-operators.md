---
title: The Ternary Operator and Other Operators
---
## What this lesson covers

The remaining operators: the **ternary** `cond ? a : b`, membership **`in`**, class tests **`instanceof`**, the **`typeof`** query, integer **ranges** `a..b`, **optional chaining** `?.`, two assertions (`!` and `as`), and one banned operator (`delete`).

## The ternary operator: `cond ? a : b`

The ternary picks one of two values by a condition — an expression form of `if`/`else` for when both branches produce values:

```ts
import console from "std/console";

console.log(5 < 3 ? "y" : "n"); // n
const a: f64 = 3;
const b: f64 = 7;
const m = a < b ? a : b;
console.log(`${m}`); // 3
let c = true;
let v: f64 | string = c ? 1 : "x";
console.log(v); // 1
```

- **Only the chosen branch runs.** The other branch's expression is not evaluated.
- The condition obeys condition-position rules: a bare number is refused (`CP3809`) — write `count > 0 ? ...`.
- Ternaries nest on the right: `a ? b : c ? d : e` groups as `a ? b : (c ? d : e)`. For readability beyond one nesting level, prefer `if`/`else` statements (see [if, else if, and else](/language/07-control-flow/conditions/01-if-else-if-and-else)).

## Membership: `in`

`key in container` asks whether a key or index is present — for arrays (indexes), `Map` keys, `Set` elements, and object field names:

```ts
import console from "std/console";
import { Map } from "std/collections";

const list = [10, 20, 30];
console.log(0 in list);  // true
console.log(3 in list);  // false — indexes run 0..2

const m = new Map<string, f64>();
m.set("a", 1);
console.log("a" in m);   // true
console.log("b" in m);   // false

const o = { a: 1 };
console.log("a" in o);   // true
console.log("b" in o);   // false
```

Do not confuse the `in` **operator** with the `for...in` **loop**: the loop enumerates arrays, `Set` indexes, and `Map` keys, and plain objects are banned as its source — while `"a" in o` on an object is perfectly fine. See [The for...in Loop](/language/07-control-flow/loops/04-the-for-in-loop).

## Class tests: `instanceof`

`value instanceof ClassName` is `true` when the value's actual class is `ClassName` (or a subclass of it). The right side must be a class name. Two honest limits: `instanceof` **does not narrow** the value's type in the true branch — after `if (x instanceof Dog)`, `x` is still typed as the declared kind, and subclass-only members remain errors (see [Type Narrowing](/language/09-advanced-types/02-type-narrowing)); and it answers a question, it does not convert anything.

## The `typeof` query

`typeof value` returns a `string` naming the value's **exact kind**:

| Value kind | `typeof` result |
| --- | --- |
| `i8`…`i128`, `isize` | `"i8"` … `"i128"`, `"isize"` (each width its own name) |
| `u8`…`u128`, `usize` | `"u8"` … `"u128"`, `"usize"` |
| `f32`, `f64` | `"f32"`, `"f64"` |
| `string` | `"string"` |
| `bool` | `"bool"` |
| `undefined` / `null` | `"undefined"` / `"null"` |
| arrays, objects, class instances | `"object"` |
| functions | `"function"` |

There is no `"number"` or `"boolean"` result — those spellings are retired type names (see [Rejected Type Names](/language/03-data-types/04-rejected-type-names)). `typeof` is also a **narrowing guard**: `typeof x === "string"` proves the kind inside the branch.

## Ranges: `a..b`

`a..b` builds the array of integers from `a` up to but not including `b`:

```ts
import console from "std/console";

const r = 0..5; // [0, 1, 2, 3, 4]
console.log(`${r.length}`); // 5
for (const n of r) {
  console.log(`${n}`);
}
```

Ranges are ordinary array expressions anywhere an array fits — and they are also the range form `parallel.for` consumes (see [parallel.for, parallel.reduce, and parallel.run](/language/13-async-programming/parallel/01-parallel-for-reduce-and-run)).

## Optional chaining: `?.`, and the two assertions

- **Optional chaining** reads through a possibly-absent value without throwing: `box?.name` is `undefined` when `box` is. The same form works for indexes and calls — `box?.items[0]`, `box?.make()` — taught with unions in [Nullable and Union Types](/language/09-advanced-types/01-nullable-and-union-types).
- **Postfix `!`** asserts a possibly-absent value is present (`box!`): it narrows the type for the checker and throws at run time if the value really is absent. Use it only where presence is guaranteed by your own logic.
- **`as` casts** convert between kinds where conversion is meaningful: checked for numbers (`x as f64`, throwing/rejecting inexact results per [Numeric Rules](/language/04-numbers/03-numeric-rules)), a relabelling for classes. `as const` keeps literal kinds (see [Literal Types](/language/09-advanced-types/05-literal-types)).

## Banned: `delete`

There is no `delete` operator (`CP3801`). CP3 objects have declared shapes, so there is no runtime property to remove; rebuild the value without the field, or use a `Map` when keys come and go.

## Recap

- `cond ? a : b` evaluates only the chosen branch; chain sparingly, prefer statements for deep nesting.
- `in` tests presence in arrays, `Map`/`Set` keys, and object fields — distinct from the `for...in` loop.
- `instanceof` tests the actual class but does not narrow types; `typeof` returns exact kind names and does narrow.
- `a..b` is a general integer-array expression; `?.` reads safely through absent values; `!` and `as` assert/convert; `delete` does not exist (`CP3801`).
