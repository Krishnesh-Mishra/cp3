---
title: Native scalar types
---
# Native scalar types

CP3 has two type modes, selected per package by the `typeSystem` field in
`package.json`. Both modes are the same language; they differ only in the
numeric vocabulary and the checking rules that go with it. There are no type-name
prefixes — a package's mode decides how an unprefixed numeric type name resolves.

## The two modes

| Mode | Numeric vocabulary | Use it for |
| --- | --- | --- |
| `typescript` (default) | `number` (an IEEE double), `string`, `boolean` | Portable CP3 code, ordinary application arithmetic, and interop with the JavaScript-shaped standard library |
| `native` | `i8` `i16` `i32` `i64` `i128` `isize`, `u8` `u16` `u32` `u64` `u128` `usize`, `f32` `f64`, `bool`, `string` | Code whose numeric boundaries mirror Rust or C: binary formats, protocol fields, byte counts, exact large integers, and native APIs |

One mode per package. No per-expression overrides, no mixing inside a package.
Each package compiles in its own mode; the mode is recorded by that package's own
`package.json`, which already ships verbatim inside every `.cp3pak` and is read
when the dependency is loaded.

Native mode is Rust-like: fixed-width integers and floats with checked arithmetic
and no implicit numeric conversions. TypeScript mode is ordinary TypeScript-like
CP3: `number` is a double, and `parseInt`/`parseFloat` keep their JavaScript
semantics.

## Pages in this guide

- [Select the project mode](./01-project-type-system.md): configure `typeSystem` in `package.json` and the errors for removed settings.
- [Apply numeric rules](./03-numeric-rules.md): literal widening, checked arithmetic, `parseTo`, arrays and indices, and the typescript-mode section.
- [Understand limitations](./04-limitations.md): unsupported native names, pointers and references, unions, and diagnostics.

## A short example

```ts
// In a "typescript" package, ordinary CP3.
let ratio: number = 0.5;
let count: number = 3;

// In a "native" package, the same code uses the native vocabulary.
let scale: f64 = 0.5;
let retries: u32 = 3;
let big: u128 = 340282366920938463463374607431768211455;
```

The value in `count` is a double; the value in `retries` is a 32-bit unsigned
integer with checked arithmetic. Nothing in the source names a prefix — the
mode of the package decides which spelling is valid.

## Start with the project setting

`typeSystem` accepts exactly `"typescript"` and `"native"`. `"typescript"` is
the default when the field is absent. The old `"rust"` and `"cpp"` values are
hard errors: switch the manifest to `"native"` and fix the old type sites by
hand. See [Select the project mode](./01-project-type-system.md).

## Understand the representation trade-off

Native integers preserve integer values in a fixed-width representation and
never silently convert to another width. Ordinary `number` is convenient and
matches the standard library's default surface, but it has only 53 bits of exact
integer precision. Crossing between the two modes happens only at a package
boundary, under the conversion table, and values wider than 53 bits cross as
strings. Choose the representation before data is parsed or stored.

Native values do not automatically make a benchmark faster. Their semantic
benefit is precise numeric representation and honest interop declarations.

## Related type guides

- [Types and inference](../01-variables-and-bindings/02-types.md) explains CP3's ordinary types and type checking.
- [Native interop](../../cli-and-compiler/07-native-interop.md) explains the C-library boundary.
- [Compiler pipeline](../../cli-and-compiler/02-compilation-pipeline.md) explains when type resolution happens.