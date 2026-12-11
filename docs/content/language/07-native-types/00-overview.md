---
title: Native scalar types
---
## What this lesson covers

CP3 has **two numeric vocabularies** — two sets of spellings for numbers — and every package picks exactly one. This chapter explains the choice: when the everyday vocabulary is right, when fixed-width integer types earn their keep, and the strict checking rules that come with them. Readers who never need exact integer widths can treat this whole chapter as reference-only; nothing earlier in the course depends on it.

## The words in plain language

- A **numeric vocabulary** is a set of type *spellings* for numbers. The package's mode decides which spellings mean what.
- The **`"typescript"` vocabulary** (the default) has one numeric kind: `number`, a 64-bit floating-point value — fractions welcome, whole numbers exact only up to 9007199254740991 (see [`number`](../01-variables-and-bindings/02-types/01-primitive-types/01-number.md)).
- The **`"native"` vocabulary** has *fixed-width* kinds: integers that always occupy a stated number of bits — `i8`/`u8` (8 bits), `i32`/`u32`, `i64`/`u64`, `i128`/`u128`, plus machine-width `isize`/`usize` — and floats `f32`/`f64`. The letter says signedness (`i` signed, `u` unsigned); the number says width. A fixed-width value outside its range is an *error*, never a silent wrap (unless wrapping arithmetic is requested explicitly — the [Numeric rules](./03-numeric-rules.md) page covers how).
- **Implicit conversion** means the compiler silently changing one numeric kind to another (`i32` becoming `i64` because an operator felt like it). Native mode has **none**: every width change is written out with `parseTo<T>(x)` (or a checked numeric `as` cast), and the compiler rejects mixes with `CP3411`.

The two modes are mutually exclusive per package: inside a package, only its vocabulary is valid. Packages still exchange values — a dedicated conversion table at the package boundary is covered in [Decimal String](./05-decimal-string.md) — but a single file never mixes vocabularies.

## The two modes at a glance

| Mode (`typeSystem`) | Numeric spellings | Character |
| --- | --- | --- |
| `"typescript"` (default when the field is absent) | `number`, `string`, `boolean` | Ordinary floating-point arithmetic; `parseInt`/`parseFloat` for deliberate loose parses; `parseTo` for checked conversion. Native spellings (`i32`, …) are refused with `CP3414`. |
| `"native"` | `i8 i16 i32 i64 i128 isize`, `u8 u16 u32 u64 u128 usize`, `f32 f64`, `bool`, `string` | Rust-like fixed-width arithmetic: checked overflow, no implicit conversions, `parseTo<T>` as the conversion tool. `number`/`boolean` spellings are refused (use `f64`/`bool`); `parseInt`/`parseFloat` do not exist. |

One mode per package, recorded in that package's own `package.json` — which ships verbatim inside every `.cp3pak`, so a dependency keeps its own mode no matter who imports it. There are no per-expression overrides and no type-name prefixes (`r_'i32'` and friends were removed; see [Selecting the project type mode](./01-project-type-system.md)). The mode selects *spellings and checking*: CP3 compiles through its C++ backend either way. It is not a Rust/C++ backend switch, an ABI, or a linker setting.

## Choosing a mode

Use `"typescript"` (the default) when:

- the program is ordinary application code — counters, prices, measurements, game logic, servers;
- the standard library's familiar `number`-shaped surface is required, including `parseInt`/`parseFloat` where a loose parse is intended.

Use `"native"` when the numbers *are* the point:

- binary file formats and protocol fields, where a field is defined as "an unsigned 16-bit count";
- byte counts, file offsets, lengths that must be machine-width (`usize`);
- identifiers and quantities above `9007199254740991`, where a `number` would silently round;
- hashing and checksums that intentionally rely on wrapping arithmetic at a stated width.

Do not switch a whole application to native mode to change one variable. Since the mode is per-package, put the fixed-width boundary in its own small package behind a wrapper, and let the rest of the program stay in the default vocabulary.

## A short example in both vocabularies

```ts
// In a "typescript" package:
let ratio: number = 0.5;
let count: number = 3;

// In a "native" package, the same ideas with fixed widths:
// let scale: f64 = 0.5;
// let retries: u32 = 3;
// let big: u128 = 340282366920938463463374607431768211455;
```

`retries` is a 32-bit unsigned integer with checked arithmetic; `count` is a double. The source spellings look similar — the package mode decides which vocabulary is legal.

## The pages of this chapter

- [Selecting the project type mode](./01-project-type-system.md) — the `package.json` field, the removed old values (`"rust"`, `"cpp"`, prefixes, `strictNumericCasts`) and their exact errors, the choice guidance, and the standard-library width table.
- [Numeric rules in both modes](./03-numeric-rules.md) — literals and widening, checked arithmetic, wrapping forms, index rules, `parseTo`, JSON exactness, and the boolean-condition rule.
- [Decimal String](./05-decimal-string.md) — how wide native integers travel into a `"typescript"` package without losing digits.
- [Native type limitations and diagnostics](./04-limitations.md) — unsupported spellings, pointer/reference non-forms, the union restriction, and the diagnostic codes.

## Related lessons

- Ordinary types and inference (the default vocabulary's home): [Types and inference](../01-variables-and-bindings/02-types/index.md).
- The package boundary and native interop in depth: [Native interop](/package-management/03-native-libraries/).
- When the mode is decided: [Compilation pipeline](/internal-engineering/08-compilation-pipeline/).

## Recap

- One numeric vocabulary per package: `number` (default) or fixed-width native kinds.
- Native mode = checked arithmetic, zero implicit conversions, `parseTo<T>` for every width change.
- The backend is C++ either way; the mode governs spellings and checking only.

Next lesson: [Selecting the project type mode](./01-project-type-system.md).
