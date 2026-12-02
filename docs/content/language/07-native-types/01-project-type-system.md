---
title: Selecting the project type mode
---
# Selecting the project type mode

CP3 has two type modes, selected per package by the `typeSystem` field in
`package.json`. Both modes are the same language; they differ only in the numeric
vocabulary and the checking rules that go with it. This page explains the
setting, the errors you get for removed values, and how to choose.

## The setting lives in `package.json`

`typeSystem` accepts exactly two values:

```json
{
  "name": "counter-app",
  "version": "1.0.0",
  "type": "application",
  "main": "src/index.cp3",
  "typeSystem": "native"
}
```

| Value | Meaning |
| --- | --- |
| `"typescript"` | Default when the field is absent. Ordinary TypeScript-like CP3: `number` (an IEEE double), `string`, `boolean`. |
| `"native"` | Rust-like fixed-width numeric vocabulary: `i8` `i16` `i32` `i64` `i128` `isize`, `u8` `u16` `u32` `u64` `u128` `usize`, `f32` `f64`, `bool`, `string`. |

`cp3 init` writes `"typescript"` by default. Pass `--type-system native` to
scaffold a native-mode project instead. To change an existing project, edit the
`typeSystem` field in its root `package.json`; the compiler reads the manifest
when it loads project settings.

This is a type-name and checking setting. It does not select a C++ or Rust
runtime, compiler backend, ABI, or linker: CP3 always emits C++.

## `"rust"` and `"cpp"` are hard errors

The old `"rust"` and `"cpp"` values (and any other string) are rejected when the
project is loaded, with a CLI-level error in the style of the other manifest
errors:

```text
cp3c: package.json: "typeSystem": "rust" is no longer supported.
v0.3.0 has two modes: "typescript" (default) or "native".
Switch the manifest to "native" and fix the old type sites by hand
(i8/i16/i32/i64/i128/u8/.../usize/isize/f32/f64/bool).
```

The migration is deliberately manual: the two old modes carried different
numeric semantics, and there is no automatic rewrite that preserves them. Switch
the manifest to `"native"` and fix the old type sites by hand. See
[Migration notes](#migration-notes) below.

## Type-name prefixes are removed

The `r_'…'`, `c_'…'` and `ts_'…'` type-name prefixes were removed in v0.3.0. A
prefixed annotation is an error:

```text
the r_/c_/ts_ type prefixes were removed in v0.3.0.
Use the project's mode instead: "typescript" spells number/string/boolean;
"native" spells i8..i128/u8..u128/isize/usize/f32/f64/bool.
```

There are no prefixes to choose a vocabulary at a single type site. The mode of
the package decides how an unprefixed numeric type name resolves. Old prefixed
sites are fixed by hand under the same migration rule.

## `strictNumericCasts` is removed

A manifest containing `strictNumericCasts` (any value) is a hard error:

```text
"strictNumericCasts" was removed in v0.3.0.
Native mode has no implicit numeric conversions at all, and typescript mode
has no native types — delete the field.
```

Native mode already rejects every implicit numeric conversion, so the old
opt-in switch has nothing left to add; typescript mode has no native numeric
types for it to govern. Delete the field from the manifest.

## One mode per package

One mode per package. No per-expression overrides, no mixing inside a package.
Each package compiles in its own mode; the mode is recorded by that package's
own `package.json`, which already ships verbatim inside every `.cp3pak` and is
read when the dependency is loaded (there is no pak format change).

A dependency therefore keeps its own mode regardless of the consumer's mode.
Values that cross a package boundary are converted from the declared parameter
and return types on the two sides; see [Native interop](../../cli-and-compiler/07-native-interop.md).

## What each mode is for

Use TypeScript mode when portability and familiar CP3 names matter more than
fixed-width arithmetic. `number` is an IEEE double, so ordinary application
arithmetic, ratios, and counters behave as they do in JavaScript-shaped code,
and the standard library's default surface is `number`.

Use native mode when the numeric boundaries mirror Rust or C: binary formats,
protocol fields, byte counts, file offsets, exact large integers, and native
APIs. Native mode is Rust-like — fixed-width integers and floats, checked
arithmetic, and no implicit numeric conversions between widths or signednesses.
See [Numeric rules](./03-numeric-rules.md).

Do not switch a whole application to native mode only to change one variable.
Since there is one mode per package, keep a narrow native-mode package behind a
small wrapper when only one boundary needs fixed-width types, and let the rest
of the program stay in typescript mode.

## Standard-library integer widths

Integer-valued standard-library results use one semantic-width table.
Typescript mode keeps `number` on every row; native mode uses the exact native
width. Modules never choose these spellings themselves, so typing and editor
documentation stay in sync.

| Kind | Native type (`"native"` mode) | Used by |
| --- | --- | --- |
| Status | `u16` | HTTP/WebSocket status codes, close codes |
| Port | `u16` | listen/bind ports, URL/peer ports |
| Pid | `u32` | process ids |
| ExitCode | `i32` | exit codes, child exit status |
| Timestamp | `i64` | epoch milliseconds (`Date.now`, `getTime`, `setTime`, `diffMs`, setters) |
| FileSize | `u64` | file/byte sizes (`stat().size`, memory totals) |
| Length | `usize` | lengths (`array.length`, `string.length`, typed-array `.length`, `Buffer.length`, `readFileStream` chunk sizes, `randomBytes(n)`) |
| Index | `usize` | typed-array/collections index parameters |
| Count | `usize` | counts (`cpus()`, `os.cpus`, event counts) |
| Checksum32 | `u32` | `crc32`, `crc32c`, `fnv1a32` |
| Checksum64 | `u64` | `fnv1a64`, `xxhash64` |
| ByteValue | `u8` | single-byte values (`byteAt`, `uuidVersion`) |
| SignedIndex | `isize` | `indexOf`-style results, `-1` sentinels, buffer/typed-array offsets |
| CodeUnit | `u16`† | `charCodeAt` — superseded: the NaN off-end sentinel keeps `number` |
| CodePoint | `u32` | `codePointAt` |

Matching parameters (for example `res.status(code)` and `app.listen(port)`) use
the same row. In native mode a value of one native numeric type never flows into
a slot of another without `parseTo`; see [Numeric rules](./03-numeric-rules.md).

## How to verify a project's mode

1. Locate the `package.json` that belongs to the project being compiled.
2. Read `typeSystem` and check it is `"typescript"`, `"native"`, or absent.
3. Confirm your source spelling matches the mode: `number`/`string`/`boolean`
   in typescript mode, `i8`…`u128`/`isize`/`usize`/`f32`/`f64`/`bool` in native
   mode.
4. Run `cp3 check` on the same project entry point, so the manifest is loaded.
5. If a native name is rejected in a typescript package, check
   [Numeric rules](./03-numeric-rules.md) — native integer types are only
   available in a native-mode package.

Do not infer the type mode from the operating system or the installed
`g++`/`rustc`. It comes from the CP3 project setting.

## Common configuration mistakes

| Mistake | Why it fails | Correction |
| --- | --- | --- |
| Leaving `"typeSystem": "rust"` or `"cpp"` | Both values are hard errors in v0.3.0 | Use `"native"`, and fix the old type sites by hand |
| Leaving `strictNumericCasts` in the manifest | The field was removed in v0.3.0 (any value is an error) | Delete the field |
| Writing `r_'u64'` / `c_'int'` / `ts_'number'` | The type prefixes were removed in v0.3.0 | Use the mode's own spelling (`u64` in native mode, `number` in typescript mode) |
| Using `i64` in a typescript package | Native integer types are only available in a native-mode package | Switch the package to `"native"`, or keep the value as `number` |
| Putting `"native"` in `"type"` | `type` selects application/package project kind | Put it in `typeSystem` |
| Expecting native mode to generate Rust | This selects names and checking only; CP3's backend remains C++ | Configure the native toolchain separately if linking is needed |

## Migration notes

Moving a v0.2.6 project to v0.3.0 is a short, mechanical pass:

1. Change `"typeSystem": "rust"` to `"typeSystem": "native"`. The Rust scalar
   spellings are unchanged; the semantics tighten (no implicit conversions, no
   integral promotions, checked overflow).
2. Delete `"typeSystem": "cpp"` projects' C++-spelling vocabulary: `int`,
   `unsigned`, `long long`, `size_t`, `std::string` and friends are no longer
   type names. Rewrite those annotations with the native list, or move the file
   to a typescript-mode package if it only used `number`-shaped values.
3. Rewrite every `r_'`/`c_'`/`ts_'` annotation with the mode's own spelling.
4. Delete `strictNumericCasts`; native mode rejects implicit conversions
   unconditionally.
5. Re-run `cp3 check` and fix each reported site. Expect the new
   implicit-conversion errors (`CP3411`) where a `number` used to flow into a
   native slot; the fix is `parseTo<T>(x)`.

## Related pages

- [Types and inference](../01-variables-and-bindings/02-types.md) explains ordinary CP3 types.
- [Numeric rules](./03-numeric-rules.md) explains literals, checked arithmetic, `parseTo`, arrays and indices.
- [Limitations and diagnostics](./04-limitations.md) lists unsupported forms and common diagnostics.
- [Native interop](../../cli-and-compiler/07-native-interop.md) covers the C-library boundary and the package-boundary conversion table.