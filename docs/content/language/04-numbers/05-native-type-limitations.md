---
title: Native Type Limitations
---
## Scalar types

| Kind | Types |
| --- | --- |
| Signed integer | `i8`, `i16`, `i32`, `i64`, `i128`, `isize` |
| Unsigned integer | `u8`, `u16`, `u32`, `u64`, `u128`, `usize` |
| Floating point | `f32`, `f64`, `f128` |
| Logical value and text | `bool`, `string` |

`isize` and `usize` follow the target's pointer width. The 128-bit integers require native support for 128-bit integer operations. `f128` requires IEEE binary128 support and the corresponding text conversions.

A native binding maps the declared C or C++ type to its CP3 representation for the selected target. Inspect the generated declaration before choosing the type of an argument.

## Pointers, references, and array declarators

CP3 annotations name scalar **values**. Consequently:

- `i32[]` is a perfectly ordinary CP3 array-of-`i32` type — the supported spelling for a list of scalars.
- There is no `*T` pointer spelling, no `&T` reference spelling, and no C-style array declarator spelling in annotations. Where a foreign API provides a pointer, model the boundary explicitly with the interop mechanism and document which side owns and frees the resource — see [Native interop](/package-management/03-native-libraries/). CP3 arrays are the owned-collection spelling inside CP3 code.

## The heterogeneous-union rule

A nullish union over one native type, such as `u32 | undefined` or `i64 | null`, uses an optional value and needs no acknowledgement. A union with multiple non-nullish native alternatives — different widths (`i64 | u32`) or a native kind beside `string`/`bool` (`i32 | string`) — is a **heterogeneous union**: stored as an inline tagged value, it works once acknowledged with `// @allowPerfCost("heterogeneous-union")` immediately above the declaration (or on its alias, or at the generic instantiation site that creates it), or with `"heterogeneous-union"` in `compiler.allowPerfCost` in the declaring package's `config/build.json`. Without acknowledgement it is `CP3422`. Value unions (`f64 | string` and family) and tagged unions from native imports need no acknowledgement; in the importing file you can annotate a value with the same alternatives as a native import's result. [Heterogeneous unions and arrays](/language/09-advanced-types/03-heterogeneous-unions-and-arrays) teaches the syntax, exact-name `typeof` guards, and limits — including that a heterogeneous union containing both `null` and `undefined` is not supported yet (`CP3422` even when acknowledged). [Return a tagged C union](/package-management/03-native-libraries/02-native-data/03-structs-and-unions/03-unions/#return-a-tagged-c-union)

## Diagnostic codes for this chapter

| Code | Meaning |
| --- | --- |
| `CP3302` | Cannot find a type name (plain unknown spelling, with a suggestion where one is close) |
| `CP3414` | Unsupported scalar name or prefix |
| `CP3411` | Implicit numeric conversion or mixed-kind arithmetic — convert explicitly with `parseTo<T>(x)` (or a checked numeric `as`) |
| `CP3401` | Type mismatch — including unrepresentable `parseTo` string literals and literal indices out of range |
| `CP3422` | Heterogeneous union without acknowledgement (or with both `null` and `undefined`, not yet supported) |
| `CP3423` | Heterogeneous array without acknowledgement |
| `CP3424` | Unknown `allowPerfCost` category, with a did-you-mean suggestion |
| `CP3406` | Operator does not exist on a native type (`**`, `>>>`) |
| `CP3809` | Numeric condition (`if (count)`) — banned in CP3 |
| `CP3521` | Warning: `parseTo` with a non-literal string outside a `try` block |

## Native calls

The width of a value is only one part of the calling convention. Check the generated declaration, the target of the linked library and the lifetime of any returned storage. [Native data](/package-management/03-native-libraries/02-native-data/) covers these requirements.

Back to: [Numbers overview](/language/04-numbers) · [Numeric Rules](/language/04-numbers/03-numeric-rules) · [Data Types](/language/03-data-types).
