---
title: Selecting the project type mode
---
## What this lesson covers

The mode decision is one line in one file: `typeSystem` in the project's `package.json`. This lesson teaches that setting, the hard errors for removed values (`"rust"`, `"cpp"`, the old prefixes, `strictNumericCasts`), how to verify which mode a project is in, the standard-library width table, and a mechanical migration path for old manifests.

## The words in plain language

- **`package.json`** is the project's manifest: name, version, entry point — and the `typeSystem` field that selects the numeric vocabulary (the two vocabularies from the [chapter overview](./00-overview.md)).
- A **manifest error** is reported when the project is *loaded*, before any source is checked: an unsupported `typeSystem` value never reaches the type checker at all.
- The **standard-library width table** is the one mapping every standard module uses for integer-flavoured results (ports are `u16`, lengths are `usize`, timestamps are `i64`, …) so that a value's width is the same everywhere it appears. In `"typescript"` mode every row reads `number`.

## The setting

`typeSystem` accepts exactly two string values:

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
| `"typescript"` | The default when the field is absent. `number` (IEEE double), `string`, `boolean` — plus the loose parsers `parseInt`/`parseFloat`. |
| `"native"` | Fixed-width vocabulary: `i8 i16 i32 i64 i128 isize`, `u8 u16 u32 u64 u128 usize`, `f32 f64`, `bool`, `string`. Checked arithmetic; no implicit conversions; no `parseInt`/`parseFloat`. |

To choose native mode today, write `"typeSystem": "native"` into an existing project's `package.json` by hand — the manifest loader accepts exactly `"typescript"` and `"native"`. (Honest note for bug reports: `cp3 init` still advertises scaffolding with the removed `cpp`/`rust` choices, which then fail to load; the working path is editing the manifest field as shown above.)

## Removed values are hard errors

**`"rust"` and `"cpp"`** (and any other string) are rejected when the manifest loads:

```text
cp3c: package.json: "typeSystem": "rust" is no longer supported.
v0.3.0 has two modes: "typescript" (default) or "native".
Switch the manifest to "native" and fix the old type sites by hand
(i8/i16/i32/i64/i128/u8/.../usize/isize/f32/f64/bool).
```

The migration is deliberately manual: the two old modes carried different semantics, and no automatic rewrite preserves them.

**Type-name prefixes** (`r_'u64'`, `c_'int'`, `ts_'number'`) are removed as well; wherever one appears in an annotation the checker reports the removal (`CP3414`) and spells out both vocabularies. There is no per-site vocabulary choice — the package mode decides.

**`strictNumericCasts`** is removed: a manifest containing the field (any value) fails to load, because native mode already rejects every implicit conversion unconditionally and typescript mode has no native kinds for a cast-strictness switch to govern. Delete the field.

This setting chooses spellings and checking rules only. CP3 emits C++ in both modes; see [Native interop](/package-management/03-native-libraries/) for the separate foreign-function boundary.

## One mode per package, dependencies keep theirs

Each package compiles in the mode its own `package.json` declares — the manifest ships verbatim inside every `.cp3pak` and is read when the dependency loads, so there is no pak-format change. A dependency therefore keeps its mode regardless of the consumer's. Values crossing that boundary are projected through a conversion table (small integers arrive as `number`, wide integers as decimal strings, integer parameters are seen as strings) — taught in [Decimal String](./05-decimal-string.md) and [Native interop](/package-management/03-native-libraries/).

## Standard-library integer widths

One semantic-width table serves every standard module, so typing and editor documentation agree everywhere ("modules never choose spellings themselves"). `"typescript"` mode reads every row as `number`; `"native"` mode uses the exact width:

| Kind | Native width | Used by |
| --- | --- | --- |
| Status | `u16` | HTTP/WebSocket status codes, close codes |
| Port | `u16` | listen/bind ports, URL/peer ports |
| Pid | `u32` | process ids |
| ExitCode | `i32` | exit codes, child exit status |
| Timestamp | `i64` | epoch milliseconds (`Date.now`, `getTime`, setters) |
| FileSize | `u64` | file/byte sizes (`stat().size`, memory totals) |
| Length | `usize` | `.length` of arrays, strings, typed arrays, buffers; chunk sizes |
| Index | `usize` | typed-array/collection index parameters |
| Count | `usize` | counts (`cpus()`, event counts) |
| Checksum32 | `u32` | `crc32`, `crc32c`, `fnv1a32` |
| Checksum64 | `u64` | `fnv1a64`, `xxhash64` |
| ByteValue | `u8` | single-byte values (e.g. `byteAt`) |
| SignedIndex | `isize` | `indexOf`-style results with a `-1` sentinel, offsets |
| CodeUnit (parameter) | `u16` | `String.fromCharCode(...)` arguments |
| CodePoint (parameter) | `u32` | `String.fromCodePoint(...)` arguments |

One deliberate exception, proved in the checker: `charCodeAt` and `codePointAt` *results* stay `number` in both modes, because their off-the-end sentinel is `NaN`, which no integer kind can hold. The CodeUnit/CodePoint rows govern the `String.from*` parameters above.

Matching parameters (`res.status(code)`, `app.listen(port)`) use the same row. In native mode a value never flows between widths without `parseTo` — see [Numeric rules](./03-numeric-rules.md).

## How to verify a project's mode

1. Find the `package.json` belonging to the project being compiled (the nearest manifest to the entry point).
2. Read `typeSystem`: `"typescript"`, `"native"`, or absent (absent means `"typescript"`).
3. Confirm the spellings match: `number`/`string`/`boolean` there vs. `i8`…`u128`/`isize`/`usize`/`f32`/`f64`/`bool` in native.
4. Run `cp3 check` on the same entry point so the manifest actually loads.
5. If a native name is refused (`CP3414`), the package is in typescript mode — the message reports the mode, not a spelling error.

Never infer the mode from the host OS or the installed `g++`/`rustc`.

## Common configuration mistakes

| Mistake | Why it fails | Correction |
| --- | --- | --- |
| `"typeSystem": "rust"` / `"cpp"` left in the manifest | Hard load error (removed in v0.3.0) | `"native"`, then fix type sites by hand |
| `strictNumericCasts` still present | Field removed (any value) | Delete the field |
| `r_'u64'` / `c_'int'` / `ts_'number'` annotations | Prefixes removed (`CP3414`) | Use the mode's own spelling |
| `i64` written in a default package | Native names are native-mode-only (`CP3414`) | Switch the package to `"native"`, or keep `number` |
| `number` written in a native package | Spelling retired there; suggestion is `f64` | Write `f64` (or `bool` for `boolean`) |
| `"native"` placed in `"type"` | `type` selects application/package kind | Put it in `typeSystem` |
| Expecting native mode to emit Rust | It selects names/checking; backend stays C++ | Configure the toolchain separately if linking is needed |

## Migration notes (from the removed modes)

1. Change `"typeSystem": "rust"` to `"typeSystem": "native"`. The Rust scalar spellings survive; the semantics tighten (no implicit conversions, no integral promotions, checked overflow).
2. For old `"cpp"` projects, the C++-spelling vocabulary (`int`, `unsigned`, `long long`, `size_t`, `std::string`, …) is gone as type names. Rewrite annotations with the native list — or move number-only files into a typescript-mode package.
3. Rewrite every prefixed annotation with the mode's own spelling.
4. Delete `strictNumericCasts`.
5. Re-run `cp3 check` and fix each site. Expect `CP3411` where a widening used to flow silently; the fix is `parseTo<T>(x)`.

## Recap

- `typeSystem` is `"typescript"` (default) or `"native"` — one per package, manifest-loaded, dependency-stable.
- Old values, prefixes, and `strictNumericCasts` are hard errors with migration text, never silent fallbacks.
- Standard-library widths follow one table (all `number` in typescript mode), with `charCodeAt`/`codePointAt` results as the documented `NaN`-sentinel exception.

Next lesson: [Numeric rules in both modes](./03-numeric-rules.md).
