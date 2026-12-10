---
title: "`number`"
---
## What this lesson covers

`number` is CP3's everyday numeric kind — the one used for prices, measurements, ratios, counts, and scores. This lesson teaches what a `number` value *is*, how to write numeric literals in their several spellings, the one boundary (exact integers) where `number` quietly stops being exact, and how division behaves.

## The words in plain language

- A **`number`** in CP3 is a 64-bit floating-point value — the same broad family as JavaScript's `number`. "Floating point" means the value is stored approximately, like a measurement on a ruler with very fine marks: fractions are normal (`12.5`, `0.08`), and very large whole numbers lose their last digits (explained below).
- A **literal** is a value written directly in the source: `42`, `0.08`, `0xff`. The spelling chosen (decimal digits, `0x` for hex, underscores as visual separators) does not change the kind — all of these are ways of writing a `number`.
- **Integer division** would mean "divide and throw the fraction away". CP3's `/` on two `number` values is *not* that: it is ordinary numeric division, fraction included. (`10 / 4` is `2.5`, proved below.)

## The core pattern

```ts
import console from "std/console";

const taxRate: number = 0.08;
const total = 125 * (1 + taxRate);
const flags = 0b0000_0101;
const mask = 0xff_00;

console.log(`${total}`);
console.log(`${flags} ${mask}`);
console.log(`${10 / 4}`);
```

Expected output:

```text
135
5 65280
2.5
```

Things to notice:

1. `125 * (1 + taxRate)` is `135` — a whole-looking result printed without a trailing `.0`, exactly as JavaScript prints whole doubles.
2. `0b0000_0101` is binary (5) and `0xff_00` is hexadecimal (65280). Underscores inside a literal are visual grouping only; they carry no meaning and may appear anywhere between digits.
3. `10 / 4` prints `2.5`. Division of numbers keeps fractions. Truncating integer division, where needed, is a deliberate operation on native integer types (see the [Numeric rules page](../../../07-native-types/03-numeric-rules.md)) — or `Math.trunc`-style rounding from the standard library; `/` must never be assumed to truncate.

## Literal spellings

All of these are `number` literals in a default (`"typescript"`) package, each verified by the test suite:

| Spelling | Example | Value |
| --- | --- | --- |
| Decimal integer | `42` | 42 |
| Fraction | `3.5`, `.5` (via `parseFloat`) | 3.5, 0.5 |
| Exponent | `1e3`, `1.5e-3` | 1000, 0.0015 |
| Hexadecimal | `0xff`, `0xFF` | 255 |
| Binary | `0b1010_1010` | 170 |
| Octal | `0o17` | 15 |
| Separators | `1_000_000` | 1000000 |

In a `"native"` package the *kind* of a bare integer literal changes (an un-annotated binding widens through `i32 → i64 → u64 → i128 → u128` until the literal fits), but the spellings above are read identically — the [Numeric rules page](../../../07-native-types/03-numeric-rules.md) teaches those defaults step by step.

## The exact-integer boundary

A double has 53 bits of exact integer precision. In practice:

- Every integer from `-9007199254740991` to `9007199254740991` is represented *exactly*. CP3 exposes these bounds as `Number.MAX_SAFE_INTEGER` and `Number.MIN_SAFE_INTEGER`.
- Above that bound, neighbouring integers collapse into the same stored value: `9007199254740992` and `9007199254740993` are the *same* `number`. No error is raised — the digits cease to be distinguishable, which is why the boundary is silent.

```ts
import console from "std/console";

console.log(`${Number.MAX_SAFE_INTEGER === 9007199254740991}`);
console.log(`${Number.isSafeInteger(9007199254740991)} ${Number.isSafeInteger(9007199254740992)}`);
```

Expected output:

```text
true
true false
```

Rule of thumb: counters, prices in cents, and measurements live comfortably inside the safe range. Identifiers, byte counts near the 64-bit edges, and money in large units do not — those belong on fixed-width types in a `"native"` package (or travel as decimal text across a package boundary; see [Decimal String](../../../07-native-types/05-decimal-string.md)). Never round-trip a large exact integer *through* `number` and expect its low digits to survive.

## The Number namespace

Two spellings always exist with no import:

- The values `NaN` (not-a-number, the result of failed parses) and `Infinity` / `-Infinity`.
- The `Number` namespace for questions and constants: `Number.isInteger`, `Number.isSafeInteger`, `Number.isFinite`, `Number.isNaN`, plus `Number.MAX_SAFE_INTEGER`, `Number.EPSILON`, `Number.POSITIVE_INFINITY`, and friends.

The full conversion family (`Number(text)`, `Number.isInteger` semantics, `parseInt`/`parseFloat` versus the checked `parseTo`) is taught once, in [Global builtins](../../../99-global-builtins/01-numbers-text-and-conversions.md) — consult it when conversion between text and numbers is required.

## Common pitfalls

- **Expecting `10 / 4` to be `2`.** It is `2.5`. Truncation is a separate, deliberate step.
- **Storing a 64-bit id in a `number`.** Past 9007199254740991 the value stops being exact without any warning.
- **Reading `0b`, `0o`, `0x` literals as different kinds.** They are the same `number`; only the spelling differs.
- **Treating printouts as proof of exactness.** A whole double prints without `.0`, which looks exact even when low digits were rounded away. Check with `Number.isSafeInteger` when it matters.

## Recap

- `number` is a 64-bit float: fractions welcome, division keeps fractions.
- Literals may be decimal, hex (`0x`), binary (`0b`), octal (`0o`), exponential, and may contain `_` separators.
- Integers are exact only up to `9007199254740991` in magnitude; beyond that, use a native width.

Next lesson: [`string`](./02-string.md).
