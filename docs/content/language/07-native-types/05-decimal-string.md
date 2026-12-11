---
title: Decimal String
---
## What this lesson covers

Wide native integers cannot travel into a `"typescript"` package as numbers — a `number` would round them. Instead they cross as text with every digit preserved: a string kind the editor displays as **`DecimalString (i128)`** (with the originating width). This lesson states exactly which values cross this way, what may be done with the result on the typescript side, and how the return trip (typescript text into a native integer parameter) is checked.

## The words in plain language

- A **DecimalString** is a string value that secretly remembers it came from a wide native integer (`i64`, `u64`, `isize`, `usize`, `i128`, `u128`). In source code the spelling is `string`; in the editor the hover shows the origin, for example `DecimalString (i128)`.
- The **package boundary** is where a value passes from a package compiled in one mode to a package compiled in the other. Each package keeps its own mode (see [Selecting the project type mode](./01-project-type-system.md)); the boundary projection — not the consuming code — decides the travelling kind.
- **Preserving every digit** means the text is the integer's exact decimal spelling, minus sign included: `-42` stays `-42`, and `18446744073709551615` (u64 max) stays twenty digits, where a `number` would have rounded the tail away.

## The boundary rule, in one table

When a `"native"` package exports a value (a binding, or a function's result) to a `"typescript"` consumer, the consumer sees:

| Native kind (exported result) | Seen by the typescript consumer |
| --- | --- |
| `number`-family spellings (`number`/`f64`, `string`, `boolean`/`bool`) | Themselves (`number`, `string`, `boolean`) |
| Narrow native integers/floats — 32 bits or fewer (`i8…i32`, `u8…u32`, `f32`) | `number` |
| Wide native integers — more than 32 bits (`i64`, `u64`, `isize`, `usize`, `i128`, `u128`) | `DecimalString (<kind>)` — a string preserving every digit |

And in the other direction, *parameters* of an exported native function are seen by the typescript caller as text spellings: an integer parameter appears as a plain `string`, and the boundary converts that text back to the declared native kind, checking syntax and range as it goes (invalid text → `SyntaxError`; out of range → `RangeError`). A native *float* parameter has no such textual projection — that import shape is refused at the boundary rather than guessed.

## Working with a DecimalString on the typescript side

Schematic (the package name is illustrative — the boundary behaviour is the real content):

```ts
import { nextId, findById } from "id-store";

const id = nextId();                  // DecimalString (i128) in the editor
const text: string = id;              // it IS a string: assignable, comparable, storable
findById(text);                       // native i128 parameter, checked at the boundary
```

Step by step:

1. `nextId()` is declared by a native package to return `i128`. On this side of the boundary its kind is the DecimalString. The editor shows the origin width; the source-level kind is `string`.
2. `const text: string = id;` is an ordinary string assignment — a DecimalString may be stored, compared, printed, and sent onwards as text without ever losing a digit.
3. `findById(text)` passes the text back into a native `i128` parameter. The boundary re-parses it exactly: malformed text throws `SyntaxError`; a value outside `i128` throws `RangeError`. To preserve an identifier exactly, keep it as text until it returns to a native parameter.

What about turning it into a `number`? Assigning a DecimalString to a `number` slot is a **type mismatch with a tailored message**: the checker explains that the DecimalString preserves the exact native integer and suggests keeping it as a string (or deliberately using a one-argument `parseInt(id)` — see below — accepting precision loss knowingly). There is no implicit DecimalString → `number` flow, ever.

## Deliberate precision loss, spelled out

When — and only when — an approximate `number` is required, state so in code:

```ts
const approximate = parseInt(id);   // one argument: the text; result is number
```

`parseInt` takes exactly one argument (a second argument is `CP3403`, in both the global and any spelling) and exists only in `"typescript"` packages. Its result is a `number`, rounded past the safe-integer boundary exactly as JavaScript numbers are. The deliberate-loss spelling keeps the honest cases (a display label, a bucket index) separate from the exact pipeline above. (The parse family is taught in [Numbers, text, and conversions](../99-global-builtins/01-numbers-text-and-conversions.md).)

## Native C/C++ bindings at the boundary

Native interop bindings use their mapped fixed-width kinds directly *inside* a native package: a C++ `long long` surface is `i64` there, an `unsigned long long` is `u64`. If such a value is exported onward to a typescript package, it crosses by the same table above — narrow kinds as `number`, wide kinds as DecimalString. The interop mapping itself belongs to [Native interop](/package-management/03-native-libraries/); this page covers only the travelling kind.

## Common pitfalls

- **Converting a DecimalString to `number` for comparison.** Comparison of the text is exact; comparison after `parseInt` is approximate. Compare as strings, or convert back through the native parameter.
- **Writing `parseInt(id, 10)`.** There is no radix argument in CP3: exactly one argument, or `CP3403`.
- **Assuming every native integer crosses as text.** 32-bit-or-narrower results arrive as `number`; only the wide kinds become DecimalStrings.
- **Letting the value pass through `number` "temporarily".** Every trip through `number` past 9007199254740991 rounds. Text in, text out, until the native boundary.

## Recap

- Wide native integers (`i64`/`u64`/`isize`/`usize`/`i128`/`u128`) cross into typescript packages as DecimalStrings: `string` in source, `DecimalString (kind)` in the editor, digits exact.
- Narrow results cross as `number`; integer parameters are seen as `string` and re-parsed with range checks at the boundary.
- DecimalString → `number` assignment is refused with guidance; deliberate loss is spelled `parseInt(text)` (one argument), never implicit.

See also: [Selecting the project type mode](./01-project-type-system.md) · [Numeric rules](./03-numeric-rules.md) · [Native interop](/package-management/03-native-libraries/).
