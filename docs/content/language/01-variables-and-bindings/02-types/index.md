---
title: "Types and inference"
---
CP3 checks values before it generates the native program. A type describes which values a binding can hold and which operations are valid. The analyzer uses explicit annotations and inferred types together; inference saves repetition but does not make the program dynamically typed.

## Common value types

| Type | Meaning | Example |
| --- | --- | --- |
| `number` | CP3's general numeric value; represented as a 64-bit floating-point number | `let price: number = 12.5;` |
| `string` | Text | `const name: string = "Mira";` |
| `boolean` | `true` or `false` | `let ready: boolean = false;` |
| `undefined` | The absent-value sentinel | `let x: number \| undefined = undefined;` |
| `null` | A separate null value, distinct from `undefined` | `let x: string \| null = null;` |
| `object` | An untyped value: it stores whatever the initializer holds, but has no members | `let data: object = response;` |

The distinction between `null` and `undefined` is intentional. A union such as `number | undefined` does not accept `null`, and a union such as `number | null` does not accept `undefined`.

## In this section

### Primitive types

- [`number`](./01-primitive-types/01-number.md)
- [`string`](./01-primitive-types/02-string.md)
- [`boolean`](./01-primitive-types/03-boolean.md)
- [`undefined` and `null`](./01-primitive-types/04-undefined-and-null.md)

### Inference and unions

- [Inference and annotation](./02-inference-and-unions/01-inference-and-annotation.md)
- [Nullable and union types](./02-inference-and-unions/02-nullable-and-union-types.md)
- [Type narrowing](./02-inference-and-unions/03-type-narrowing.md)

### Composite types

- [Arrays and tuples](./03-composite-types/01-arrays-and-tuples.md)
- [Object shapes and interfaces](./03-composite-types/02-object-shapes-and-interfaces.md)
- [Function types and aliases](./03-composite-types/03-function-types-and-aliases.md)
- [Literal types and enums](./03-composite-types/04-literal-types-and-enums.md)

- [Retired type names: `any`, `void`, `unknown`](./04-retired-type-names.md)
- [Resolving type errors](./05-resolving-type-errors.md)

## Quick selection table

| Need | Prefer |
| --- | --- |
| General application arithmetic (default mode) | `number` |
| Preserve exact values above the usual floating-point integer range | Native mode: `i64`/`u64`/`i128`/`u128` |
| Match a Rust-facing scalar declaration | `"typeSystem": "native"` |
| Match a C/C++ scalar declaration | `"typeSystem": "native"` plus the interop C-type table |
| Keep ordinary CP3 numeric types | `"typeSystem": "typescript"` (the default) |
| Describe an optional native scalar | `nativeType \| undefined` or `nativeType \| null` |
| Describe a pointer, borrow, or array declarator | Not a native value type; use a supported interop boundary |

## Native interoperability types

Native scalar annotations are ordinary type names in a native-mode package: there
is no prefix and no per-site vocabulary switch. See the
[native types chapter](../../07-native-types/00-overview.md) for the supported
names, numeric rules, and limitations, and
[Native interop](../../../cli-and-compiler/07-native-interop.md) before using them in
an application API or a foreign-function boundary.

A scalar annotation can express the checker's native numeric type. It does not by
itself import a header, resolve a symbol, define a calling convention, transfer
ownership, or prove that a target platform uses the same width for `long` or
`size_t`. Those concerns belong to the interop boundary.

## Type design checklist

Before publishing a type in a module API, decide:

1. Is the value always present, or can it be `undefined` or `null`?
2. Is this ordinary numeric work (`number`) or a fixed-width native boundary?
3. Is the collection mutable, and can another binding alias it?
4. Is the object a named fixed shape, a class instance, or a dynamic-key collection?
5. Does the function perform asynchronous work or return a promise?
6. Does a native spelling depend on the project's mode?
7. Are conversions between numeric widths explicit (`parseTo`)?
8. Which compiler tests demonstrate the feature's supported syntax?

## Related pages

- [Bindings and declarations](../01-bindings.md)
- [Mutability and immutability](../03-mutability.md)
- [Native type-system selection](../../07-native-types/01-project-type-system.md)
- [Native numeric behavior](../../07-native-types/03-numeric-rules.md)
- [Native limitations and diagnostics](../../07-native-types/04-limitations.md)
