---
title: "Inference and annotation"
---
## Inference

The analyzer infers a local type from an initializer when the result is unambiguous:

```ts
let count = 4;       // number
let message = "ok";  // string
let active = true;   // boolean
```

The type remains checked on reassignment. Inference does not mean the binding changes type as different values are assigned.

Annotate when the initializer is absent, when an empty collection gives no element type, when a boundary is easier to understand with a signature, or when inference would hide an important union:

```ts
let values: number[] = [];
let selected: string | undefined = undefined;
function findName(id: number): string | undefined { ... }
```

Under `"typeSystem": "native"`, an un-annotated binding initialized with a plain integer literal infers a native integer instead of `number`; see [Un-annotated literal bindings](#un-annotated-literal-bindings-in-native-mode) below.

## Un-annotated literal bindings in native mode

Under `"typeSystem": "native"`, an un-annotated binding whose initializer is a
**plain integer literal** (decimal, `0x`/`0b`/`0o`, `_` separators, optional
sign — `const port = 8080;`, `const a = -5;`) infers a native integer by
widening in this order until the literal fits:

- fits `i32` → **`i32`**;
- does not fit `i32` but fits `i64` → **`i64`**;
- exceeds `i64` but fits `u64` → **`u64`**;
- exceeds `u64` but fits `i128` → **`i128`**;
- exceeds `i128` but fits `u128` → **`u128`**;
- does not fit `u128` → a compile error.

Float literals default to **`f64`** in native mode; `f32` only through an
annotation.

Under `"typeSystem": "typescript"` (the default), every integer literal keeps
`number` — there is no native defaulting and no native integer type in the mode.

The native default applies to the **binding**, not to every expression: array
elements and object properties keep their declared element/property type, and a
ternary/`if` join that mixes a `number` absorbs the literal into `number`
(`parseInt` is `number`, so `const port = cond ? parseInt(s) : 8080` is
`number` too — call `parseTo<u16>(port)` at the boundary when you need the narrow
width). Negative literals (`const a = -5;`) are included, because a negated
integer literal keeps its literal type until the binding widens it.

`parseInt`/`parseFloat` are **typescript-mode globals**: they always return
cp3 `number`, and they do not exist in native mode (use `parseTo<T>`, which is
checked and never lossy). They are not wired into the native defaults.
