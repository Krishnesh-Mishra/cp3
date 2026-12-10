---
title: Numeric rules in both modes
---
## What this lesson covers

The rules of numeric life in CP3: what kind a bare literal gets, how arithmetic behaves (and when it *traps*), how to convert explicitly, how indices and lengths are typed, how JSON preserves exact integers, and the boolean-condition rule. The default `"typescript"` mode is taught first as the contrast; most of the page is the `"native"` mode's stricter, fixed-width contract.

## The words in plain language

- A **literal** is a number written in source (`200`, `1.5`). A literal that fits several kinds is *polymorphic* until context pins it — which is why `small + 10` below is a `u8` operation, not an `i32` one.
- **Widening** (for a binding) means choosing the first fixed width, in the order `i32 → i64 → u64 → i128 → u128`, whose range contains the literal exactly.
- **Checked arithmetic** means an operation whose result would leave the type's range *throws* instead of wrapping. A **wrap** is the silent alternative (defined modulo 2^width) that hashing code opts into explicitly with `.wrappingAdd/.wrappingSub/.wrappingMul`.
- An **implicit conversion** would silently change a value's kind. Native mode has none: mixed kinds are `CP3411`, and the fix is always written out — `parseTo<T>(x)` (text parsing included) or a checked numeric `x as T` cast.
- A **trap** here is a catchable `Error` thrown by the operation (overflow, division by zero, …), not a crash: `try`/`catch` handles it like any other error.

## Native mode: the complete scalar list

```text
i8  i16 i32 i64 i128   isize
u8  u16 u32 u64 u128   usize
f32 f64
bool
string
```

Generated C++ spellings: `i8`…`u64` map to the obvious `std::int*_t`/`std::uint*_t`; `i128`/`u128` to `__int128`/`unsigned __int128` (x86_64; a clear compile error where unavailable); `isize`/`usize` to `std::ptrdiff_t`/`std::size_t` (64-bit on supported targets); `f32`/`f64` to `float`/`double`; `bool`/`string` to `bool`/`std::string`. Note `f64` and `bool` are *spellings of* the existing `number`/`boolean` kinds internally — native mode does not invent new representations for them, it renames the annotations. There is no `number`, `bigint`, `parseInt`, or `parseFloat` in native mode: `number`/`boolean` are refused with suggestions (`f64`/`bool`, `CP3414`), `bigint` is refused outright, and the loose parsers point at `parseTo`.

## Native mode: literals

- **Binding default.** An un-annotated plain integer literal widens `i32 → i64 → u64 → i128 → u128` until it fits; beyond `u128` it is a compile error (`CP3401`). The check reads the exact source spelling (decimal, `0x`/`0b`/`0o`, `_` separators, sign), so boundaries initialise exactly:

```ts
const maxI64: i64 = 9223372036854775807;
const minI64: i64 = -9223372036854775808;
const maxU64: u64 = 18446744073709551615;
const maxU128: u128 = 340282366920938463463374607431768211455;
```

- **Operand adoption.** In a binary operation, a literal takes the other operand's kind when it fits: with `small: u8 = 200`, `small + 10` is a `u8` operation (checked at `u8`), and `wide * 1000000000` with `wide: u64 = 40` is a `u64` operation yielding `40000000000`.
- **Floats.** Fractional literals default to `f64` (the `number` kind). `f32` is reached only through an annotation (`const f: f32 = 1.5;`) or an explicit conversion.

## Native mode: arithmetic has no implicit conversions

`i32 + f64`, `i32 + i64`, `u8 + i8`, `usize + u64`, `f32 + f64`, and every mixed-signedness pair are compile errors (`CP3411`) naming both kinds and suggesting `parseTo<T>(x)`. The same law applies to assignments, arguments, and returns — a value of one native numeric kind never flows into a slot of another without an explicit conversion. Even comparisons refuse a mixed pair. Two operators do not exist on native kinds: `**` ("has no '**' operator; convert it to f64 first", `CP3406`) and `>>>` ("use '>>' or an f64 value"). Shifts themselves (`<<`, `>>`) work with a same-kind operand and literal counts, as the suite's same-type-ops case pins for every width.

The old integral promotions are gone: `u8 + u8` is a `u8` operation, **checked at `u8`** — not an `i32` operation with a later narrowing:

```ts
import console from "std/console";

const a: u8 = 200;
const b: u8 = 100;
try {
  const sum: u8 = a + b;
  console.log(`no-throw:${sum}`);
} catch (e) {
  console.log(`overflow:${e.message}`);
}
const wrapped: u8 = a.wrappingAdd(b);
console.log(wrapped.toString());
```

Expected output:

```text
overflow:integer overflow in '+'
44
```

The checked add throws a catchable `Error` (its `message` names the operator); `200 + 100` wrapped at `u8` is `44`.

**Checked operations.** Integer `+ - * / %`, unary `-`, `++`, `--`, and the compound assignments trap on overflow (the compiler elides the check only where it can prove the range safe). Division by zero throws (`integer division by zero`), and `INT_MIN / -1` counts as overflow. Division truncates toward zero; `%` takes the dividend's sign:

```ts
const a: i32 = -7;
const q: i32 = a / 2;   // -3
const r: i32 = a % 2;   // -1
```

## Native mode: wrapping arithmetic

Hashing code that *means* modulo-2^width arithmetic says so, per operation, and never traps. On a native integer receiver: `.wrappingAdd(other)`, `.wrappingSub(other)`, `.wrappingMul(other)`:

```ts
let hash: u64 = 14695981039346656037;
hash = hash ^ 97;
hash = hash.wrappingMul(1099511628211);
hash = hash.wrappingAdd(1);
hash = hash.wrappingSub(1);
```

Every other operator stays checked. (The `hash ^ 97` step is an ordinary same-kind bitwise operation, not a wrapping form.)

## Native mode: conversions are explicit — `parseTo`, and checked `as`

`parseTo<T>(value)` and the two-argument `parseTo(value, T)` exist in **both** modes and never lose information silently. In native mode the target may be any native numeric kind (text → `i8..i128`/`u8..u128`/`isize`/`usize`/`f32`/`f64`, numeric → numeric, numeric → `string`):

- A string **literal** source is checked at compile time; an unrepresentable literal is `CP3401`.
- A runtime string that is not valid number text throws `SyntaxError` (visible as `e.name`).
- An out-of-range value, or an inexact conversion (fraction → integer), throws `RangeError` naming the value and target — never a silent truncation:

```ts
const small: i8 = parseTo<i8>("127");          // ok
const wide2: u128 = parseTo<u128>(bigText);    // checked at run time
const text: string = parseTo(u64Value, string);
```

- A non-literal `string` source outside a `try` block earns warning `CP3521` ("can throw SyntaxError/RangeError at runtime"). Wrap the call in `try`/`catch` when the text is not known at compile time.

For numeric→numeric conversion there is a second explicit form: the checked cast `value as T`. `big as u16` where `big: i32 = 70000` throws (out of range for `u16`); a fraction `1.5 as i32` throws (inexact); widening `small as i64` and the deliberately precision-losing `wide as f64` succeed. Use `parseTo` for text and cross-width work that must be refused loudly; use `as` when a checked numeric reinterpretation is the intent. (Class-type `as` casts are a different, unchecked re-labelling — see [Type narrowing](../01-variables-and-bindings/02-types/02-inference-and-unions/03-type-narrowing.md).) Note also that `typeof` is coarse for native kinds: `typeof` of a `u32` value prints `"number"` — widths are a compile-time discipline, not a run-time tag.

## Native mode: arrays, indices, lengths

- An index must be an **integer** kind (`i32`, `i64`, `isize`, `usize`, … all work). A float/`number` index is a compile error (`CP3411`).
- A literal index past the end of a statically known length (`[1, 2, 3][5]`) is a compile error (`CP3401`).
- A runtime negative or too-large index on a known variable throws an `Error` naming index and length: `index -1 out of range for length 3`.
- `.length` is `usize` — arrays, strings, typed arrays — and the collections' `.size` property is `usize` too. (So `let last: usize = xs.length - 1;` type-checks without conversion.)

## Native mode: JSON stays exact

`JSON.parse<T>` in native mode parses every integer-typed field of `T` (top-level, nested, or array element) as an exact integer: a fraction in an integer slot throws `SyntaxError` naming the field; a value outside the field kind's range throws `RangeError`. `f32`/`f64` fields accept any decimal text `f64` can hold (the suite pins `1e300` parsing exactly). `JSON.stringify` writes native integers as their exact decimal text. The JSON module surface itself is taught in [JSON](/standard-library/09-json).

## Conditions are boolean-checked in both modes

`if`, `while`, `do…while`, `for` conditions, and the ternary test refuse **numeric** kinds (`CP3809`, in both modes): `if (3)` and `if (count)` where `count` is a number are compile errors — write `if (count > 0)`. Nullish guards (`if (box)` where `box` may be absent) remain legal and are the standard narrowing idiom, and `!`/`&&`/`||` keep JavaScript truthiness for their operands. A `void` condition is the separate error `CP3415`. See [Boolean](../01-variables-and-bindings/02-types/01-primitive-types/03-boolean.md).

## Typescript mode: number and deliberate parses

The default mode is ordinary floating-point CP3: integer literals are `number` (no native defaulting), the standard library's surface is `number`-typed, and native integer spellings are refused (`CP3414`, "only available in a native-mode package"). Two parse families exist, by intent:

- `parseInt` / `parseFloat` — JavaScript-semantics loose parses (longest valid prefix, `NaN` when none), typescript-mode only. Use them when precision loss is a deliberate choice.
- `parseTo<number>(...)` / `parseTo(x, number)` — the checked conversion, in both modes, throwing instead of rounding.

Array indexing in typescript mode keeps today's `number`-index behaviour and bounds rules; numeric conditions are banned here too (`CP3809`).

## Debugging a numeric mismatch

1. Read the location; classify each operand: literal, `number`, or which native kind.
2. Check the active package's `typeSystem` (nearest `package.json`).
3. Deny the assumption that any conversion is implicit — in native mode, pick *one* kind per slot and convert at the boundary with `parseTo<T>(x)`.
4. Re-run `cp3 check` before compiling or benchmarking.

## Recap

- Native literals widen `i32 → … → u128` per binding; in operations a fitting literal adopts its operand's kind.
- No implicit conversions anywhere (`CP3411`); `parseTo<T>` (and checked numeric `as`) convert explicitly, throwing `SyntaxError`/`RangeError` rather than truncating.
- Integer arithmetic traps on overflow/division faults; `.wrappingAdd/Sub/Mul` are the explicit opt-out. `**` and `>>>` do not exist on native kinds.
- Indices must be integer kinds; `.length` is `usize`; JSON integers parse exactly.
- Numeric conditions are banned in both modes (`CP3809`).

Next lesson: [Decimal String](./05-decimal-string.md).
