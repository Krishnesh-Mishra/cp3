---
title: "Numbers, precisely (native types)"
---
## What this lesson covers

The everyday number in CP3 is the friendly `f64`, and a bare `42` starts life as an `i32`. This chapter is for the moments that is not enough: a count that must stay exact past 2^53, a byte-sized value on a wire, a size that must be machine-width, or an error message that names the exact width you chose. These are the **native scalar types** -- fixed-width spellings with checked arithmetic.

Read this chapter when precision or width starts to matter, not before your first program. The [Kinds of values](../01-variables-and-bindings/02-types/index.md) chapter teaches the everyday kinds; this chapter goes deeper on numbers.

## The words in plain language

- A **fixed-width** kind holds a stated range and nothing outside it: `u8` holds 0 to 255, `i64` holds large signed whole numbers exactly.
- **Checked arithmetic** means an operation whose result would leave the range *throws*, instead of silently wrapping to a wrong value. `.wrappingAdd()` and friends are the explicit opt-in to wrapping.
- A **conversion** changes one kind to another. CP3 never converts silently: write `parseTo<T>(x)` for text, or a checked `x as T` cast for numbers.

| Types | Use |
| --- | --- |
| `i8 i16 i32 i64 i128` | Signed integers |
| `u8 u16 u32 u64 u128` | Unsigned integers |
| `isize usize` | Machine-width integers for sizes and offsets |
| `f32 f64` | Floating-point values |
| `bool` | `true` and `false` |

```ts
const ratio = 0.5;
const count: u32 = 3;
const total = ratio * (count as f64);
```

## The map of this chapter

- [Numeric types in every CP3 project](./01-project-type-system.md) -- the same scalar kinds in files, projects, and packages, how literals get their kind, and checked parsing with `parseTo<T>`.
- [Numeric rules](./03-numeric-rules.md) -- bare-literal kinds, when arithmetic traps, explicit conversion, index/length kinds, and exact integers in JSON.
- [Native type limitations and diagnostics](./04-limitations.md) -- the complete supported spelling list, the refusals for borrowed Rust/C++ spellings, and the diagnostic codes.
- [Exact integers and decimal text](./05-decimal-string.md) -- keeping a wide exact integer (such as a `u64` id) intact across packages, and turning it to and from decimal text.

## Recap

- Use `f64` for fractions and integer types for values that must remain exact.
- A checked integer operation throws on overflow; wrapping is available only when asked for by name.
- Conversions are always written out -- there is no silent kind-changing anywhere in CP3.

Next lesson: [Numeric types in every CP3 project](./01-project-type-system.md). After this chapter comes [Working with bytes: Buffer, Blob and File](../08-buffer/index.md), the built-in tools for raw bytes.
