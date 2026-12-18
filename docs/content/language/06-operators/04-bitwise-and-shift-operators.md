---
title: Bitwise and Shift Operators
---
## What this lesson covers

`&`, `|`, `^`, `~`, `<<`, `>>`, `>>>` — the operators that work on the individual bits of an integer, plus the shifts that move bits sideways. They run in two worlds, like arithmetic: on `f64`-family values they are JavaScript-style 32-bit operations, and on native integer kinds they are same-kind checked operations (with `>>>` refused).

## The words in plain language

- A **bit** is one binary digit (`0` or `1`) inside a number. `&` (and), `|` (or), `^` (xor) combine two numbers bit by bit; `~` flips every bit of one number.
- A **shift** moves bits left (`<<`, multiplying by powers of two) or right (`>>`, dividing; `>>>` is the unsigned right shift that fills with zeros instead of sign bits).
- **Flags** are single bits used as yes/no switches packed into one number: bit 0 = "readable", bit 1 = "writable", and so on. `|` sets a flag, `&` tests one, `^` toggles one.

## The operators on `f64`-family values

```ts
import console from "std/console";

console.log(5 & 3);   // 1 — 101 & 011 = 001
console.log(5 | 3);   // 7 — 101 | 011 = 111
console.log(5 ^ 3);   // 6 — 101 ^ 011 = 110
console.log(~5);      // -6
console.log(1 << 4);  // 16
console.log(256 >> 2); // 64
console.log(-8 >> 1); // -4 — sign-extending right shift
console.log(-1 >>> 0); // 4294967295 — unsigned: all 32 bits set
```

On `f64`-family values these are **32-bit** operations, exactly as in JavaScript: operands are converted to 32-bit integers, the shift count is taken modulo 32, and `>>>` reinterprets the result as unsigned. Hence the pinned surprises: `1 << 40` is `256` (40 mod 32 = 8, and 2⁸ = 256) and `1 << 31` is `-2147483648` (the sign bit, read as signed).

```ts
import console from "std/console";

console.log(1 << 40);  // 256 — shift count taken modulo 32
console.log(1 << 31);  // -2147483648
console.log(-1 >>> 28); // 15
```

## On native integer kinds

On native integers (`i32`, `u8`, …) the bitwise operators require both operands to be the **same kind** — no implicit conversions, as everywhere else — with one convenience: a fitting integer literal adopts the other operand's kind, so `flags | 2` works when `flags` is a `u8`. Shifts likewise take a same-kind operand or a fitting literal count. And **`>>>` does not exist on native kinds** (`CP3406` — use `>>`): the unsigned shift is an `f64`-family operation only. Convert to `f64` first if you truly need it.

## Flags, worked

```ts
import console from "std/console";

const READ = 1;
const WRITE = 2;
let perms = 0;
perms |= READ;                 // set the READ flag
perms |= WRITE;                // set the WRITE flag too
console.log(`${perms & READ}`);  // 1 — READ is set
console.log(`${perms & 4}`);     // 0 — no such flag set
perms ^= READ;                 // toggle READ off
console.log(`${perms & READ}`);  // 0
```

## Common pitfalls

- **Confusing `&` with `&&`.** `flags & READ` is a number test (non-zero means set); `ready && open` is a logical question. They are different operators with different precedence (`&` binds tighter than `&&`'s cousins — see the [Operators overview](/language/06-operators)).
- **Expecting 64-bit shifts on `f64`.** The `f64` family shifts modulo 32 bits. For exact widths, use native kinds.
- **Writing `>>>` on integers.** Refused on native kinds (`CP3406`); use `>>`, or convert to `f64` deliberately.

## Recap

- `& | ^ ~` combine bits; `<< >> >>>` shift them. On `f64`-family values all of this is 32-bit JavaScript-style arithmetic (shift counts modulo 32; `>>>` unsigned).
- On native kinds: same-kind operands only (fitting literals adopt), and `>>>` is refused (`CP3406`).
- Flags idiom: `|=` sets, `&` tests, `^` toggles.
