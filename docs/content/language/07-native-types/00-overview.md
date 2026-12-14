---
title: Native scalar types
---

CP3 uses fixed-width integer and floating-point types in every project. Numeric literals infer a type from context. For a bare literal without context, an integer starts at `i32` and a fractional value defaults to `f64`.

| Types | Use |
| --- | --- |
| `i8 i16 i32 i64 i128` | Signed integers |
| `u8 u16 u32 u64 u128` | Unsigned integers |
| `isize usize` | Machine-width integers for sizes and offsets |
| `f32 f64` | Floating-point values |
| `bool` | `true` and `false` |

Use `f64` for fractions and integer types for values that must remain exact. A checked integer operation throws on overflow. For intentional wrapping, use `.wrappingAdd()`, `.wrappingSub()`, or `.wrappingMul()`.

```ts
const ratio = 0.5;
const count: u32 = 3;
const total = ratio * (count as f64);
```

See [Numeric rules](./03-numeric-rules.md) for conversions and inference, and [Numeric types in every CP3 project](./01-project-type-system.md) for the full scalar model.
