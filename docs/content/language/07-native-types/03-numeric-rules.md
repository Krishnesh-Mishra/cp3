---
title: Numeric rules in both modes
---
# Numeric rules in both modes

CP3 has two numeric vocabularies, selected per package by `typeSystem`. This
page states the rules for each mode: literal defaults, arithmetic, conversions,
conditions, arrays and indices, and `parseTo`.

## The two modes at a glance

| Mode | Numeric vocabulary | Numeric character |
| --- | --- | --- |
| `"typescript"` (default) | `number` (an IEEE double), `string`, `boolean` | Ordinary TypeScript-like arithmetic; `parseInt`/`parseFloat` for deliberate precision-losing parses, `parseTo` for checked conversions |
| `"native"` | `i8` `i16` `i32` `i64` `i128` `isize`, `u8` `u16` `u32` `u64` `u128` `usize`, `f32` `f64`, `bool`, `string` | Rust-like fixed-width integers and floats; checked arithmetic; no implicit numeric conversions |

There are no type-name prefixes in either mode. The mode of the package decides
how an unprefixed numeric type name resolves.

## Native mode: types and representation

The complete native scalar list:

```text
i8  i16 i32 i64 i128   isize
u8  u16 u32 u64 u128   usize
f32 f64
bool
string
```

The generated C++ spelling:

| cp3 type | C++ type |
| --- | --- |
| `i8` / `i16` / `i32` / `i64` | `std::int8_t` / `std::int16_t` / `std::int32_t` / `std::int64_t` |
| `u8` / `u16` / `u32` / `u64` | `std::uint8_t` / `std::uint16_t` / `std::uint32_t` / `std::uint64_t` |
| `i128` / `u128` | `__int128` / `unsigned __int128` (clang x86_64; a clear compile error on targets without it) |
| `isize` / `usize` | `std::ptrdiff_t` / `std::size_t` (both 64-bit on the supported x86_64 targets) |
| `f32` / `f64` | `float` / `double` |
| `bool` / `string` | `bool` / `std::string` |

There is no `number`, `bigint`, `Number()`, `parseInt`, or `parseFloat` in this
mode. `number` and `boolean` are unknown type names with suggestions (`f64`,
`bool`); `parseInt` and `parseFloat` are unknown names pointing at `parseTo`.
Non-numeric types (`undefined`, `null`, `void`, `object`, arrays, classes,
interfaces, unions with at most one non-nullish native alternative, generics,
enums, promises) are unchanged.

`i128` and `u128` are backed by `__int128` on x86_64. They are native-mode types
only: they never cross to typescript mode as numbers (they cross as decimal
strings, see [Native interop](../../cli-and-compiler/07-native-interop.md)).

## Native mode: literals

- An integer literal defaults to `i32`. An un-annotated binding widens in this
  order until the literal fits: `i32 → i64 → u64 → i128 → u128`. A literal that
  does not fit `u128` is a compile error.
- In a binary operation the literal takes the other operand's type when it fits
  that type, so `u8Value + 1` is a `u8` operation checked at `u8`.
- Float literals default to `f64`; `f32` only through an annotation. A float
  literal outside `f64` range is a compile error.
- The fit check reads the literal's exact source spelling (decimal, `0x`, `0b`,
  `0o`, `_` separators, optional sign), so 64/128-bit boundaries initialize
  exactly:

```ts
const maxI64: i64 = 9223372036854775807;
const minI64: i64 = -9223372036854775808;
const maxU64: u64 = 18446744073709551615;
const maxU128: u128 = 340282366920938463463374607431768211455;
```

`18446744073709551615` exceeds the exact integer range of a double but still
fits `u64`, and the negative `i64` boundary is accepted because the fit check
reads the literal's exact magnitude.

## Native mode: arithmetic has no implicit conversions

There are no implicit numeric conversions. `i32 + f64`, `i32 + i64`,
`u8 + i8`, `usize + u64`, `f32 + f64`, and every mixed-signedness operation are
compile errors (`CP3411`) naming both types and suggesting `parseTo<T>(x)`.

The same rule applies to assignments, arguments, and returns: a value of one
native numeric type never flows into a slot of another native numeric type
without `parseTo`.

The old integral promotions are gone. `u8 + u8` is a `u8` operation, checked at
`u8` — not an `i32` operation:

```ts
const a: u8 = 200;
const b: u8 = 100;
const sum: u8 = a + b;   // a u8 operation: traps at u8 if the sum overflows
```

Integer arithmetic traps on overflow (`+ - * / %`, unary `-`, `++`, `--`, and
the compound assignments): a cp3 `Error` is thrown. The compiler drops the check
where it proves the range cannot overflow (the `opt_guard` machinery). Division
by zero and `INT_MIN / -1` throw. Division truncates toward zero and `%` takes
the dividend's sign:

```ts
const a: i32 = -7;
const q: i32 = a / 2;   // -3
const r: i32 = a % 2;   // -1
```

Unary `-` on an unsigned type is a compile error. Shifts keep their v0.2.6
checked behavior.

Hashing code that intentionally relies on modulo-2^N arithmetic can use the
wrapping forms, which wrap at the receiver's width and never trap:

```ts
let hash: u64 = 14695981039346656037;
hash = hash ^ 97;
hash = hash.wrappingMul(1099511628211);
hash = hash.wrappingAdd(1);
hash = hash.wrappingSub(1);
```

`wrappingMul` already existed; `wrappingAdd` and `wrappingSub` are new in v0.3.0.
Every other operator remains checked.

## Native mode: arrays, indices, and lengths

- An array index must be an integer type. A `number`/float index in native mode
  is a compile error.
- A negative index, or an index `>= length`, throws a runtime `Error` naming the
  index and the length: `index -1 out of range for length 3`.
- A literal index that is out of range on a statically known length (array or
  typed-array literal) is a compile error.
- `.length` is `usize` in native mode — for arrays, strings, and typed arrays.
  Collections' `.size()` is `usize` too.

## Native mode: `parseTo` is the only conversion

`parseTo<T>(value)` and `parseTo(value, T)` exist in both modes and never lose
information silently. In native mode the target is any native numeric type —
string→`i8..i128`/`u8..u128`/`isize`/`usize`/`f32`/`f64`, and numeric→numeric
(including numeric→`string`).

- A string-literal source is checked at compile time; an unrepresentable literal
  is a compile error (`CP3401` family).
- A runtime string that is not valid text throws `SyntaxError`.
- A value out of the target's range, or an inexact conversion (fraction →
  integer), throws `RangeError` naming the value and the target. Never a silent
  truncation.

```ts
const small: i8 = parseTo<i8>("127");        // ok
const wide: u128 = parseTo<u128>(bigText);   // checked at runtime
const text: string = parseTo(u64Value, string);
```

A non-literal `string` source that is not inside a `try` block draws the
`CP3521` warning:

```text
CP3521 (warning): parseTo with a non-literal string argument outside a try
block can throw SyntaxError/RangeError at runtime.
```

Wrap the call in `try`/`catch` when the text is not known at compile time.

## Native mode: `JSON`

`JSON.parse<T>` in native mode parses every integer-typed value in `T` — a
field, a nested field, or an array element whose type is
`i8..i128`/`u8..u128`/`isize`/`usize` — as an exact integer:

- a fraction in an integer slot throws `SyntaxError` naming the field;
- a value outside the type's range throws `RangeError` naming the field and the
  range.

`f32`/`f64` fields accept any decimal text `f64` can hold; a magnitude beyond
`f64` range throws `RangeError`. `string`/`bool`/object fields are unchanged.
`JSON.stringify` writes native integers as their exact decimal text; floats keep
today's number formatting.

## Conditions are boolean — in both modes

`if`, `while`, `do-while`, `for`, and the ternary test must be `bool`, in both
typescript and native mode. `if (3)` is a compile error; `if (3 > 0)` is fine.
The diagnostic is `CP3809`:

```text
CP3809: a condition must be a boolean; a numeric condition is banned
JavaScript syntax — write `if (x > 0)` instead of `if (x)`.
```

`!`, `&&`, and `||` operands keep JavaScript truthiness (unchanged).

## Typescript mode: `number` and deliberate parses

Typescript mode is ordinary TypeScript-like CP3: `number` is an IEEE double,
integer literals are `number` (no native defaulting), and the standard library's
default surface is `number`. There are no native integer types in this mode:
`i32` and friends are unknown type names with the suggestion that native integer
types are only available in a native-mode package (`"typeSystem": "native"`).

Use `parseInt` / `parseFloat` when you deliberately want a precision-losing
parse with JavaScript semantics; use `parseTo` when you want a checked
conversion.

```ts
const approx: number = parseFloat(text);     // JS semantics, may lose precision
const exact: number = parseTo<number>(text); // checked: SyntaxError / RangeError
```

`parseTo<number>(x)` / `parseTo(x, number)` handles string→number and
number→number as today. Numeric conditions are banned in this mode too
(`CP3809`), and array indexing is unchanged (a `number` index with today's
bounds behavior).

## Debugging a numeric mismatch

When a type error appears:

1. Read the reported source location and identify whether each operand is a
   literal, a `number`, or a native type.
2. Check the current `typeSystem` field in the active project's manifest.
3. Determine whether the operator requires integral operands.
4. Decide on one common representation at the boundary, and convert with
   `parseTo<T>(x)`.
5. Re-run `cp3 check` before compiling or benchmarking.

## Related pages

- [Select the project mode](./01-project-type-system.md) configures `typeSystem`.
- [Limitations and diagnostics](./04-limitations.md) lists unsupported forms.
- [Types and inference](../01-variables-and-bindings/02-types.md) explains CP3's ordinary types.
- [Global builtins](../99-global-builtins.md) documents `parseTo`, `parseInt`, and `parseFloat`.