# CP3 — LLM quick reference

CP3 is a statically typed language that compiles `.cp3` source ahead of time to a
native executable through C++. It is TypeScript-shaped but not TypeScript: the
type surface is closed, and there is no `any`, no `bigint`, and no runtime
JavaScript.

## Type modes (v0.3.0)

`package.json` `typeSystem` accepts exactly two values:

| Value | Meaning |
| --- | --- |
| `"typescript"` | Default when absent. Ordinary TypeScript-like CP3: `number` (an IEEE double), `string`, `boolean`. |
| `"native"` | Rust-like fixed-width numeric vocabulary: `i8` `i16` `i32` `i64` `i128` `isize`, `u8` `u16` `u32` `u64` `u128` `usize`, `f32` `f64`, `bool`, `string`. |

One mode per package, recorded by each package's own `package.json`. There are no
type-name prefixes (`r_'`/`c_'`/`ts_'` are removed and are errors), and
`strictNumericCasts` is removed and is an error. The old `"rust"`/`"cpp"` values
are hard errors — switch to `"native"` and fix the old type sites by hand.

## Native numeric rules

- Integer literals default to `i32`; an un-annotated binding widens
  `i32 → i64 → u64 → i128 → u128`; a literal that does not fit `u128` is a
  compile error.
- Float literals default to `f64`; `f32` only through an annotation.
- No implicit numeric conversions: `i32 + f64`, `i32 + i64`, mixed signedness, and
  a native value into another native slot are compile errors (`CP3411`); the fix
  is `parseTo<T>(x)`.
- No integral promotions: `u8 + u8` is a `u8` operation checked at `u8`.
- Integer arithmetic traps on overflow; `wrappingAdd`/`wrappingSub`/`wrappingMul`
  are the hashing escape hatch.
- `i128`/`u128` are backed by `__int128` on x86_64 and are native-mode only.
- Conditions must be boolean in **both** modes (`CP3809`): `if (3)` is a compile
  error, `if (x > 0)` is fine.
- Array indices must be integers in native mode; `.length`/`.size()` are `usize`;
  a negative or `>= length` index throws a runtime `Error`
  (`index -1 out of range for length 3`); a literal out-of-range index on a
  statically known length is a compile error.

## `parseTo` (both modes)

`parseTo<T>(value)` / `parseTo(value, T)` is checked and never lossy:

- A string-literal source is checked at compile time (unrepresentable → `CP3401`
  family compile error).
- A runtime string that is not valid text throws `SyntaxError`.
- An out-of-range value or an inexact fraction → integer conversion throws
  `RangeError` naming the value and the target.
- A non-literal `string` argument outside a `try` block draws the `CP3521`
  warning.

`parseInt`/`parseFloat` are **typescript-mode** globals (deliberate precision
loss); native mode has no `parseInt`/`parseFloat` — use `parseTo`.

## `JSON`

Native-mode `JSON.parse<T>` range-checks every integer-typed field:
a fraction in an integer slot throws `SyntaxError`, an out-of-range value throws
`RangeError` naming the field and the range. `f32`/`f64` fields accept any decimal
text `f64` can hold (a magnitude beyond `f64` range throws `RangeError`).
Typescript mode is unchanged (number fields are doubles; no range checks).

## `import native` (C libraries)

Native-mode packages only: `cp3 native-install` and `import native "id" as alias`
are refused in a typescript package. Parameters and returns map through one static
C-type table (`signed char` → `i8`, `int` → `i32`, `size_t` → `usize`,
`ptrdiff_t` → `isize`, `long`/`unsigned long` per the binding target's data model,
plain `char` per target signedness). Any other C type is a compile error only when
the function or field that uses it is referenced.

## Package boundaries

Each package compiles in its own mode. Conversions at a package boundary depend
only on the declared types on the two sides:

| Direction | Declared types | Conversion |
| --- | --- | --- |
| native → typescript | `i8 i16 i32 u8 u16 u32 f32 f64` | `number` (exact) |
| native → typescript | `i64 u64 isize usize i128 u128` | decimal `string` (exact) |
| typescript → native | `number` → `f64` | exact |
| typescript → native | `string` → integer parameter | parsed at the boundary (`SyntaxError`/`RangeError`) |
| typescript → native | `number` → integer parameter | compile error (no silent truncation) |

64-bit-and-wider integers cross as decimal strings.

## Standard-library widths

A `"typescript"` package keeps `number` on every row; a `"native"` package uses
one kind table: Status `u16`, Port `u16`, Pid `u32`, ExitCode `i32`, Timestamp
`i64`, FileSize `u64`, Length/Index/Count `usize`, Checksum32 `u32`, Checksum64
`u64`, ByteValue `u8`, SignedIndex `isize`, CodeUnit `u16`, CodePoint `u32`, and
`f64` everywhere in `std/math`.

## Caching

The incremental fragment cache carries a semantics epoch; v0.3.0 bumps it, so the
first build after upgrading recompiles from source.

## See also

- `docs/design/type-modes.md` — the v0.3.0 contract.
- `docs/content/language/07-native-types/` — the native-types chapter.
- `docs/content/cli-and-compiler/07-native-interop.md` — the C-type table and package boundaries.