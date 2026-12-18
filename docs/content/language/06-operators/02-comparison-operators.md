---
title: Comparison Operators
---
## What this lesson covers

`<`, `>`, `<=`, `>=` order two values; `==`, `!=`, `===`, `!==` test sameness. CP3's comparison rules are stricter than JavaScript's in two places (mixed numeric kinds never compare implicitly, and the loose operators do **not** equate `null` with `undefined`) and value-based in one (union operands coerce under `==`). This page states each operator's contract.

## The words in plain language

- **Relational** operators (`< > <= >=`) ask *which comes first*. They work on two numbers of compatible kinds, or on two strings. Mixing kinds — `"a" < 1` — is a compile error.
- **Loose equality** (`==`, `!=`) asks sameness with one narrow coercion (below). **Strict equality** (`===`, `!==`) asks sameness with no coercion at all: kinds must match too.
- String comparison is **byte-lexicographic**: it compares the UTF-8 bytes one by one. `"Z" < "a"` is `true` (uppercase bytes sort before lowercase), and `"10" < "9"` is `true` (the first bytes `1` and `9` decide it; this is text order, not numeric order).

## Relational operators

```ts
import console from "std/console";

console.log(1 < 2);    // true
console.log(2 <= 2);   // true
console.log(3 >= 4);   // false
console.log("a" < "b"); // true
console.log("Z" < "a"); // true — byte order
console.log("10" < "9"); // true — text order, not numeric
```

Mixed numeric kinds do not compare implicitly: comparing an `i32` variable with an `f64` variable is `CP3411`, even though a fitting *literal* adopts the variable's kind (`x >= 42` is fine when `x` is a number kind). Convert explicitly first — see [Numeric Rules](/language/04-numbers/03-numeric-rules).

## Strict equality: `===` and `!==`

No coercion, ever. Kinds must match and values must be the same:

```ts
import console from "std/console";

console.log(1 === 1);      // true
console.log(1 === true);   // false — different kinds
console.log('a' === "a");  // true — quote style is not a kind
console.log(null === undefined); // false — different nothings
let x: f64 | string = 1;
console.log(x === "1");    // false — number 1 is not text "1"
```

## Loose equality: `==` and `!=`, with CP3's two exceptions

For plain values of differing primitive kinds, `==` answers `false`, exactly like `===`: `1 == true` is `false`. Two narrow rules give `==` its own meaning:

1. **Nullish comparisons are flavour-specific.** Comparing against a `null` or `undefined` literal earns warning `CP3520` and matches only that flavour: `null == undefined` is **`false`** (unlike JavaScript). Write `x === undefined` / `x === null` to say which nothing you mean — the compiler suggests exactly that.
2. **Union operands coerce.** When an operand's kind is a union, `==` compares by numeric coercion where `===` requires the same held alternative:

```ts
import console from "std/console";

let x: f64 | string = 1;
console.log(x == "1");   // true — union operand coerces "1" to a number
console.log(x === "1");  // false — strict: kinds differ
let y: f64 | string = "1";
console.log(y == 1);     // true
console.log(y === 1);    // false
```

And the floating-point special values behave as IEEE requires: `NaN !== NaN` (and `NaN == NaN` is `false` — `NaN` equals nothing, not even itself), while `-0 === 0` is `true`. Test for `NaN` with `isNaN` (see [Parsing and Formatting Numbers](/language/04-numbers/06-parsing-and-formatting-numbers)).

## Common pitfalls

- **Writing `x == undefined` out of JavaScript habit.** It matches only `undefined`, warns `CP3520`, and never catches `null`. State the flavour: `x === undefined`.
- **Comparing mixed numeric variables.** `i32` against `f64` is `CP3411`. Convert one side explicitly.
- **Expecting `"10" < "9"` to be false.** String order is byte order; pad numbers before comparing them as text, or compare them as numbers.

## Recap

- Relational operators pair numbers with numbers or strings with strings (byte-lexicographic); mixed kinds are errors.
- `===` never coerces. `==` matches `===` for plain differing kinds, with two narrow rules: nullish comparisons are flavour-specific (`CP3520`), and union operands coerce numerically.
- `NaN` equals nothing; `-0` equals `0`.
