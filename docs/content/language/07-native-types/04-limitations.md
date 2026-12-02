---
title: Native type limitations and diagnostics
---
# Native type limitations and diagnostics

Native mode is deliberately a small scalar tier. It is not a parser for arbitrary
Rust or C++ declarations. Recognizing a name means the analyzer has a CP3 value
representation and rules for that type; it does not mean the compiler can import
a class, template, pointer, reference, or platform ABI automatically.

## What native mode supports

The complete native scalar list is `i8` `i16` `i32` `i64` `i128` `isize`,
`u8` `u16` `u32` `u64` `u128` `usize`, `f32` `f64`, `bool`, `string`. `i128`
and `u128` are supported and backed by `__int128` on x86_64; a target without
that type reports a clear compile error rather than silently narrowing.

Anything outside this list is not a native CP3 value type. The diagnostic often
explains a safe direction:

| Requested spelling | Reason | Suggested direction |
| --- | --- | --- |
| Rust `char` | Rust's Unicode scalar type is not CP3's plain character type | Use `u32` for a code point, or `string` for text |
| Rust `str` | Unsized borrowed string view with lifetime semantics CP3 does not express here | Use `string` |
| C/C++ `long double` | No CP3 native value mapping | Use `f64` if its precision is adequate |
| C/C++ `wchar_t`, `char8_t`, `char16_t`, `char32_t` | Encoding and platform representation are not modeled by this value tier | Use a documented integer or code point, or `string` |
| C++ `auto` | Deduction placeholder, not a concrete declared value type | Write the concrete type |
| `std::string_view` | Non-owning view with lifetime requirements | Use `string` when an owned string is intended |
| `any` | CP3 intentionally rejects unchecked arbitrary values (`CP3806`) | Use `object` or a concrete type |
| `f128` and `char` | Not cp3 types | Use `f64`, or `i8`/`u8` for a byte |

These limits protect the front end from claiming ownership, layout, or conversion
semantics it cannot guarantee.

## Pointer, reference, and array-declarator spellings

Native mode annotates scalar values only. The analyzer rejects `*`, `&`, and `[]`
in a type annotation: `int*`, `&i32`, and `char[]` are not CP3 value types. This
avoids treating a borrowed pointer or a C array declarator as a self-contained
CP3 value.

Use CP3 arrays for owned CP3 collections. For native pointers, define a small
foreign-function boundary using the supported interop mechanism, and document
which side owns and frees each resource. See
[Native interop](../../cli-and-compiler/07-native-interop.md).

## Unknown name versus unsupported type

The compiler distinguishes an unrecognized spelling from a known but unsupported
one. A typo such as `u33` is an unknown type name and may include a suggestion.
A name outside the native set (for example `char` or `f128`) reports why that
type has no CP3 representation. Correct the spelling or choose the suggested
supported scalar.

In a typescript-mode package, a native name such as `i32` is an unknown type
name with the suggestion that native integer types are only available in a
native-mode package (`"typeSystem": "native"`).

## Union restrictions

A nullish union with one non-nullish native alternative is supported, such as
`u32 | undefined`. A union with two non-nullish native alternatives, such as
`i64 | u32`, is rejected: the current backend does not define a stable tagged
representation and coercion policy for arbitrary native alternatives. Convert to
one common supported type before combining values.

## Numeric conversion diagnostics

Native mode has no implicit numeric conversions. Combining values of different
native numeric types — in arithmetic, assignment, arguments, or returns —
reports `CP3411`, which names both types and suggests `parseTo<T>(x)`.

Even in typescript mode, integral-only operations still reject non-integral or
`number` operands where an integer is required.

## Diagnostic codes and source locations

A type diagnostic includes a stable CP3 code and a source span. Use the code when
searching tests or compiler diagnostics; use the source span to find the first
declaration or expression that caused the mismatch. The exact diagnostic text can
evolve, while the semantic distinction — unknown name, unsupported name, invalid
union, illegal conversion — should guide the repair.

| Code | Meaning |
| --- | --- |
| `CP3411` | Implicit numeric conversion or mixed-type arithmetic; convert with `parseTo<T>(x)` |
| `CP3401` | Type mismatch, including an unrepresentable `parseTo` string literal and an out-of-range literal array index |
| `CP3809` | A condition is not boolean (banned JavaScript syntax) |
| `CP3521` | Warning: `parseTo` with a non-literal string outside a `try` block |
| `CP3302` / `CP3414` | Unknown name or type, with mode-aware suggestions |

## Safe documentation rule

Do not describe a type as ABI-compatible solely because its name resembles a Rust
or C type. Verify the compiler's generated declaration, platform-width
assumptions, call ABI, ownership, and linked implementation. The type vocabulary
documents scalar checking; the
[compiler's interop guide](../../cli-and-compiler/07-native-interop.md) documents
the separate foreign boundary.

## Related pages

- [Select the project mode](./01-project-type-system.md)
- [Numeric rules](./03-numeric-rules.md)
- [Types and inference](../01-variables-and-bindings/02-types.md)
- [Diagnostics and generated help](../../cli-and-compiler/06-diagnostics.md)