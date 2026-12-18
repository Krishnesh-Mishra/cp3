---
title: Native Type Limitations
---
## What this lesson covers

CP3 deliberately has a *small scalar tier*: a closed list of numeric spellings with exact checking, not a parser for arbitrary Rust or C++ declarations. This lesson states what is supported, what spellings mean nothing (and what error results instead), the heterogeneous-union rule, and the diagnostic codes — so a refusal is always predictable.

## The words in plain language

- The **native scalar list** is the complete supported vocabulary: `i8 i16 i32 i64 i128 isize`, `u8 u16 u32 u64 u128 usize`, `f32 f64`, `bool`, `string`. `f64`/`bool`/`string` are spellings of the existing floating-point, boolean, and text kinds; the integer kinds and `f32` carry their fixed widths.
- **Unsupported** here means two different refusals, and the message states which:
  - *Unknown name* — the spelling is not in the vocabulary at all. A did-you-mean suggestion is produced from the supported list (for example `u33` suggests `u32`).
  - *Retired alias* — `number` or `boolean` written as a type annotation. Use `f64` or `bool`. Both are `CP3414`.
- There is no **pointer/reference annotation spelling** in CP3 source. Annotations name CP3 value kinds; borrowing/ownership belongs to the interop boundary (see below), not to a type declarator.

## What is supported — and its one platform note

Everything in the scalar list above, including `i128`/`u128` (backed by `__int128` on x86_64; a target without that type reports a clear compile error rather than silently narrowing). `isize`/`usize` are machine-width (64-bit on the supported targets). Other language kinds include: `undefined`, `null`, `object`, arrays, classes, interfaces, nullish unions over one native type (below), generics, enums, promises.

Anything outside the list is not a native CP3 value type. In particular, spellings borrowed from Rust/C++ declarations — `char`, `str`, `long double`, `wchar_t` and friends, `auto`, `std::string_view`, `f128`, the multi-word `long long`, and every `r_'…'`/`c_'…'`/`ts_'…'` prefix — resolve to the *unknown name* refusal (with a suggestion from the actual list) or, for prefixes, the removal diagnostic. The checker never guesses a representation for them: recognizing a name would mean promising ownership, layout, and conversion rules CP3 does not have for that spelling.

## Pointers, references, and array declarators

CP3 annotations name scalar **values**. Consequently:

- `i32[]` is a perfectly ordinary CP3 array-of-`i32` type — the supported spelling for a list of scalars.
- There is no `*T` pointer spelling, no `&T` reference spelling, and no C-style array declarator spelling in annotations. Where a foreign API provides a pointer, model the boundary explicitly with the interop mechanism and document which side owns and frees the resource — see [Native interop](/package-management/03-native-libraries/). CP3 arrays are the owned-collection spelling inside CP3 code.

## The heterogeneous-union rule

A nullish union over one native type, such as `u32 | undefined` or `i64 | null`, uses an optional value and needs no acknowledgement. A union with multiple non-nullish native alternatives — different widths (`i64 | u32`) or a native kind beside `string`/`bool` (`i32 | string`) — is a **heterogeneous union**: stored as an inline tagged value, it works once acknowledged with `// @allowPerfCost("heterogeneous-union")` immediately above the declaration (or on its alias, or at the generic instantiation site that creates it), or with `"heterogeneous-union"` in `compiler.allowPerfCost` in the declaring package's `package.json`. Without acknowledgement it is `CP3422`. The existing value unions (`f64 | string` and family) and tagged unions from native imports are grandfathered and need no acknowledgement; in the importing file you can annotate a value with the same alternatives as a native import's result. [Heterogeneous unions and arrays](/language/09-advanced-types/03-heterogeneous-unions-and-arrays) teaches the syntax, exact-name `typeof` guards, and limits — including that a heterogeneous union containing both `null` and `undefined` is not supported yet (`CP3422` even when acknowledged). [Return a tagged C union](/package-management/03-native-libraries/03-adapt-native-apis/#return-a-tagged-c-union)

## Diagnostic codes for this chapter

| Code | Meaning |
| --- | --- |
| `CP3302` | Cannot find a type name (plain unknown spelling, with a suggestion where one is close) |
| `CP3414` | Retired alias or prefix spelling, or `bigint` — with a supported suggestion in the message |
| `CP3411` | Implicit numeric conversion or mixed-kind arithmetic — convert explicitly with `parseTo<T>(x)` (or a checked numeric `as`) |
| `CP3401` | Type mismatch — including unrepresentable `parseTo` string literals and literal indices out of range |
| `CP3422` | Heterogeneous union without acknowledgement (or with both `null` and `undefined`, not yet supported) |
| `CP3423` | Heterogeneous array without acknowledgement |
| `CP3424` | Unknown `allowPerfCost` category, with a did-you-mean suggestion |
| `CP3406` | Operator does not exist on a native type (`**`, `>>>`) |
| `CP3809` | Numeric condition (`if (count)`) — banned in CP3 |
| `CP3521` | Warning: `parseTo` with a non-literal string outside a `try` block |

Use the code to search the test suite for the pinned behaviour; use the source span to find the first declaration or expression that caused the mismatch. Message wording may evolve; the distinction — unknown name, retired alias, illegal conversion, unacknowledged union — is the stable contract.

## The safe documentation rule

Do not describe a type as ABI-compatible merely because its name resembles a Rust or C type. A scalar annotation documents *checking*; widths on the wire, calling conventions, ownership, and linking live at the [interop boundary](/package-management/03-native-libraries/) and must be verified there (generated declaration, platform-width assumptions, linked implementation).

## Recap

- Supported spellings are a closed list; everything else is an unknown-name or wrong-mode refusal with a suggestion — never a guessed representation.
- No pointer/reference/declarator spellings in annotations; `T[]` is the CP3 array kind, and foreign ownership is an interop concern.
- One native type may join a nullish union with no acknowledgement. Heterogeneous unions (multiple non-nullish native alternatives) need the `CP3422` acknowledgement; imported tagged unions are grandfathered.
- The codes above are the chapter's whole refusal vocabulary — read the message and apply the named fix.

Back to: [Numbers overview](/language/04-numbers) · [Numeric Rules](/language/04-numbers/03-numeric-rules) · [Data Types](/language/03-data-types).
