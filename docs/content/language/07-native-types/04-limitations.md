---
title: Native type limitations and diagnostics
---
## What this lesson covers

Native mode is deliberately a *small scalar tier*: a closed list of numeric spellings with exact checking, not a parser for arbitrary Rust or C++ declarations. This lesson states what is supported, what spellings mean nothing (and what error results instead), the union restriction, and the diagnostic codes — so a refusal is always predictable.

## The words in plain language

- The **native scalar list** is the complete supported vocabulary: `i8 i16 i32 i64 i128 isize`, `u8 u16 u32 u64 u128 usize`, `f32 f64`, `bool`, `string`. `f64`/`bool`/`string` are spellings of the existing floating-point, boolean, and text kinds; the integer kinds and `f32` carry their fixed widths.
- **Unsupported** here means two different refusals, and the message states which:
  - *Unknown name* — the spelling is not in the vocabulary at all. A did-you-mean suggestion is produced from the supported list (for example `u33` suggests `u32`).
  - *Right name, wrong mode* — `number` written in a native package (suggestion: `f64`), or `i32` written in a typescript package (the message names the mode switch). Both are `CP3414`.
- There is no **pointer/reference annotation spelling** in CP3 source. Annotations name CP3 value kinds; borrowing/ownership belongs to the interop boundary (see below), not to a type declarator.

## What is supported — and its one platform note

Everything in the scalar list above, including `i128`/`u128` (backed by `__int128` on x86_64; a target without that type reports a clear compile error rather than silently narrowing). `isize`/`usize` are machine-width (64-bit on the supported targets). Non-numeric kinds are unchanged from the default mode: `undefined`, `null`, `object`, arrays, classes, interfaces, nullish unions over one native kind (below), generics, enums, promises.

Anything outside the list is not a native CP3 value type. In particular, spellings borrowed from Rust/C++ declarations — `char`, `str`, `long double`, `wchar_t` and friends, `auto`, `std::string_view`, `f128`, the multi-word `long long`, and every `r_'…'`/`c_'…'`/`ts_'…'` prefix — resolve to the *unknown name* refusal (with a suggestion from the actual list) or, for prefixes, the removal diagnostic. The checker never guesses a representation for them: recognizing a name would mean promising ownership, layout, and conversion rules CP3 does not have for that spelling.

## Pointers, references, and array declarators

Native-mode annotations name scalar **values**. Consequently:

- `i32[]` is a perfectly ordinary CP3 array-of-`i32` type — the supported spelling for a list of scalars.
- There is no `*T` pointer spelling, no `&T` reference spelling, and no C-style array declarator spelling in annotations. Where a foreign API provides a pointer, model the boundary explicitly with the interop mechanism and document which side owns and frees the resource — see [Native interop](/package-management/03-native-libraries/). CP3 arrays are the owned-collection spelling inside CP3 code.

## The union restriction (the one structural limit)

A nullish union over **one** native kind is supported and backed by an optional value: `u32 | undefined`, `i64 | null` both work (and `typeof` of such a value reads `"number"` — widths are compile-time only). A union with **two** non-nullish native alternatives — `i64 | u32` — is rejected (`CP3401`, "a native value type cannot share a non-nullish union"): the backend defines no stable tagged representation or coercion policy for arbitrary native alternatives. Convert to one common kind first (`parseTo`), then union with the required nothings.

## Diagnostic codes for this chapter

| Code | Meaning |
| --- | --- |
| `CP3302` | Cannot find a type name (plain unknown spelling, with a suggestion where one is close) |
| `CP3414` | Type name unavailable in this mode, removed prefix spelling, or `bigint` — with the mode-correct suggestion in the message |
| `CP3411` | Implicit numeric conversion or mixed-kind arithmetic — convert explicitly with `parseTo<T>(x)` (or a checked numeric `as`) |
| `CP3401` | Type mismatch — including unrepresentable `parseTo` string literals, literal indices out of range, and the two-native-alternative union above |
| `CP3406` | Operator does not exist on a native kind (`**`, `>>>`) |
| `CP3809` | Numeric condition (`if (count)`) — banned in both modes |
| `CP3521` | Warning: `parseTo` with a non-literal string outside a `try` block |

Use the code to search the test suite for the pinned behaviour; use the source span to find the first declaration or expression that caused the mismatch. Message wording may evolve; the distinction — unknown name, wrong-mode name, illegal conversion, illegal union — is the stable contract.

## The safe documentation rule

Do not describe a type as ABI-compatible merely because its name resembles a Rust or C type. A scalar annotation documents *checking*; widths on the wire, calling conventions, ownership, and linking live at the [interop boundary](/package-management/03-native-libraries/) and must be verified there (generated declaration, platform-width assumptions, linked implementation).

## Recap

- Supported spellings are a closed list; everything else is an unknown-name or wrong-mode refusal with a suggestion — never a guessed representation.
- No pointer/reference/declarator spellings in annotations; `T[]` is the CP3 array kind, and foreign ownership is an interop concern.
- One native kind may join a nullish union; two non-nullish native kinds may not.
- The codes above are the chapter's whole refusal vocabulary — read the message, apply the named fix.

Back to: [Native types overview](./00-overview.md) · [Numeric rules](./03-numeric-rules.md) · [Types and inference](../01-variables-and-bindings/02-types/index.md).
