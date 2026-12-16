---
title: Numbers
---
## What this chapter covers

Everything about numbers in CP3, in one place: the everyday numeric kinds, the **native fixed-width types** (`i8` … `u128`, `f32`) for exact boundaries, the **numeric rules** (literal inference, checked arithmetic, conversions, overflow), exact integers as text, the limitations and diagnostics, and parsing/formatting numbers from and to text.

The everyday number is the friendly `f64`, and a bare `42` starts life as an `i32`. Read the first lessons for daily work; open the fixed-width lessons when precision or width starts to matter — a count that must stay exact past 2⁵³, a byte-sized value on a wire, a size that must be machine-width.

## The words in plain language

- A **fixed-width** kind holds a stated range and nothing outside it: `u8` holds 0 to 255, `i64` holds large signed whole numbers exactly.
- **Checked arithmetic** means an operation whose result would leave the range *throws*, instead of silently wrapping to a wrong value. `.wrappingAdd()` and friends are the explicit opt-in to wrapping.
- A **conversion** changes one kind to another. CP3 never converts silently: write `parseTo<T>(x)` for text, or a checked `x as T` cast for numbers.
- **Literal inference** is how a bare literal gets its kind: integer literals widen from `i32` to the smallest kind that fits exactly; fractional and exponent literals default to `f64`.

| Types | Use |
| --- | --- |
| `i8 i16 i32 i64 i128` | Signed integers |
| `u8 u16 u32 u64 u128` | Unsigned integers |
| `isize usize` | Machine-width integers for sizes and offsets |
| `f32 f64` | Floating-point values |

```ts
const ratio = 0.5;
const count: u32 = 3;
const total = ratio * (count as f64);
```

## The map of this chapter

- [Number Types](./01-number-types.md) — the numeric kinds at a glance: integers for exact counts, `f64` for fractions, checked arithmetic, and no silent conversion.
- [Native Fixed-Width Types](./02-native-fixed-width-types.md) — the same scalar kinds in files, projects, and packages; how literals get their kind; checked parsing with `parseTo<T>`.
- [Numeric Rules](./03-numeric-rules.md) — bare-literal kinds, when arithmetic traps, explicit conversion, index/length kinds, and exact integers in JSON.
- [Exact Integers and Decimal Text](./04-exact-integers-and-decimal-text.md) — keeping a wide exact integer (such as a `u64` id) intact across packages, and turning it to and from decimal text.
- [Native Type Limitations](./05-native-type-limitations.md) — the complete supported spelling list, the refusals for borrowed Rust/C++ spellings, and the diagnostic codes.
- [Parsing and Formatting Numbers](./06-parsing-and-formatting-numbers.md) — `parseTo<T>` from text, `isNaN`/`isFinite`, and the `f64` formatting methods (`toFixed`, `toPrecision`, `toExponential`, radix `toString`, `toLocaleString`).

Arithmetic and comparison operators (`+ - * / % **`, `< <= > >=`, the division-by-inference trap) are taught in [Operators](/language/07-operators).

## Recap

- Use `f64` for fractions and integer types for values that must remain exact.
- A checked integer operation throws on overflow; wrapping is available only when asked for by name.
- Conversions are always written out — there is no silent kind-changing anywhere in CP3.

Next lesson: [Number Types](./01-number-types.md).
