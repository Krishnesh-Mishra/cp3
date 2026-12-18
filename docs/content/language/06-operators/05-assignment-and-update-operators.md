---
title: Assignment and Update Operators
---
## What this lesson covers

`=` assigns; the compound forms (`+=`, `*=`, `&&=`, `??=`, …) assign-and-combine in one step; `++` and `--` step a value up or down. Two facts organise the whole page: **assignment is an expression** (it produces a value and chains), and **rebinding a `const` is refused in every form** — plain, compound, update, and through a closure (`CP3408`).

## The words in plain language

- An **assignment expression** stores a value and *yields* it: `b = a = 5` stores `5` in both. Destructuring assignment works the same way: `const value = ([c] = [7]);` assigns and yields the right-hand array.
- A **compound assignment** (`x += 2`) means `x = x + 2` — with the current value read once, at the assignment point.
- **Update operators** `++`/`--` add or subtract one. **Prefix** (`++x`) yields the *new* value; **postfix** (`x++`) yields the *old* value, then updates.

## The compound forms

| Form | Meaning | Requires lhs to be… |
| --- | --- | --- |
| `+= -= *= /= %= **=` | arithmetic combine (`x **= 3` is `x = x ** 3`) | a `let` binding, member, or index |
| `&= \|= ^= <<= >>= >>>=` | bitwise/shift combine | same |
| `&&=` | assign only if the current value is truthy: `x &&= 7` keeps `x` when falsy, else sets `7` | same |
| `\|\|=` | assign only if the current value is falsy | same |
| `??=` | assign only if the current value is `null` or `undefined` (`0` counts as present and is kept) | same |

```ts
import console from "std/console";

let a = 1;
let b = 0;
b = a = 5;               // assignment is an expression — chains right to left
console.log(`${a} ${b}`); // 5 5

let x = 10;
x -= 4;
console.log(x);          // 6
x *= 3;
console.log(x);          // 18

let y = 0;
y ||= 7;
console.log(y);          // 7 — 0 is falsy, so the fallback assigns
y &&= 9;
console.log(y);          // 9 — 7 is truthy, so the new value assigns

let z: f64 | null = null;
z ??= 5;
console.log(z);          // 5 — null triggers the fallback
z ??= 99;
console.log(z);          // 5 — present now, kept
```

Expected output for the whole block:

```text
5 5
6
18
7
9
5
5
```

String compound assignment works too: `let s = "a"; s += "b";` gives `"ab"` (string `+` rules apply).

## Update operators: `++` and `--`

```ts
import console from "std/console";

let i = 5;
console.log(i++); // 5 — postfix yields the OLD value…
console.log(i);   // 6 — …then the variable has moved
console.log(++i); // 7 — prefix yields the NEW value
i--;
console.log(i);   // 6
```

Targets may be identifiers, members, and indexes: `c.n++`, `++a[1]`, and typed-array elements (`u[0]++`) all update in place. On a `const` binding every form is refused (`CP3408`), as is updating a `const` captured by a closure.

## Common pitfalls

- **Reassigning a `const` in disguise.** `count++`, `count += 1`, and `count &&= 2` on a `const` are all `CP3408`, not just `count = 1`. If the compiler refuses, the declaration needs to be `let` (see [Reassigning Variables](/language/02-variables-and-constants/02-reassigning-variables)).
- **Reading `x++` as the new value.** Postfix yields the old value first; `let a = i--` copies the old `i`.
- **Expecting `??=` to fire on `0` or `""`.** Only `null` and `undefined` trigger it — `0 ??= 5` keeps the `0`.

## Recap

- Assignment is an expression: it yields the assigned value, chains (`b = a = 5`), and works through destructuring patterns.
- Compound forms cover arithmetic, bitwise/shift, and the three conditional assigns (`&&=`, `||=`, `??=`), each reading the current value once.
- `++`/`--`: postfix yields the old value, prefix the new one; targets include members and indexes. Every form on a `const` is `CP3408`.
