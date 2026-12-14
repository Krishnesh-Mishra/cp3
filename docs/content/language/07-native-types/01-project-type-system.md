---
title: Migrating to native-only CP3
---

CP3 uses one type system for standalone files, projects, and dependencies. A project's `package.json` needs no numeric configuration.

## Update the project

1. Remove `typeSystem` from `package.json` and remove `--type-system` from scripts that call `cp3 init`.
2. Replace `number` annotations with `f64` for floating-point values or a suitable integer type for exact values. Replace `boolean` with `bool`.
3. Check arithmetic that previously used implicit doubles. An unconstrained `const n = 1` now infers `i32`. Use `const n: f64 = 1` when the value participates in floating-point arithmetic. For example, after `const units = 5`, `units / 2` uses integer division. Annotating `units: f64` gives floating-point division.
4. Run `cp3 check` and resolve width mismatches. For loops that count up to `xs.length`, declare the counter as `usize`. Use `for…of` when you only need the elements.
5. Rebuild packages from migrated source and reinstall them. The native-only compiler expects format 3 `.cp3pak` archives. Build caches from earlier compilers need to be regenerated.

## Replace numeric built-ins

Use `parseTo<i64>(text)` to parse an exact integer or `parseTo<f64>(text)` to parse a floating-point value. Each parser checks the entire input. For example, the former loose parser returned `42` for `"42px"`, while checked parsing rejects that input. Trim any intentional suffix before parsing, and review handling of `SyntaxError` and `RangeError` where the old code expected `NaN`.

`isNaN(value)` and `isFinite(value)` take an `f64`. Use `NaN`, `Infinity`, and `-Infinity` for floating-point sentinels. Formatting methods such as `.toFixed()` and `.toString()` remain available.

## Standard-library integer widths

| API | Type |
| --- | --- |
| Lengths, sizes, and collection counts | `usize` |
| Signed search results such as `indexOf()` | `isize` |
| Network ports and status codes | `u16` |
| File sizes and 64-bit checksums | `u64` |
| Epoch timestamps | `i64` |
| Process IDs and exit codes | `u32` and `i32` |
| Byte values | `u8` |

`charCodeAt()` and `codePointAt()` return `f64`, which can represent the out-of-range `NaN` sentinel. Package exports preserve their declared types, including exact integers larger than 2⁵³.

See [Numeric rules](./03-numeric-rules.md) for inference, arithmetic, and checked conversions.
