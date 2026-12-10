---
title: "Arrays and tuples"
---
## Writing an array type

An array type writes the element type followed by `[]`; `Array<T>` is the equivalent generic spelling:

```ts
const ids: number[] = [3, 5, 8];
const labels: Array<string> = ["north", "south"];
```

## Tuples

A tuple describes a fixed sequence of element types. It can appear anywhere an array type can, including as a return type:

```ts
type Point = [number, number];
const origin: Point = [0, 0];
const [x, y] = origin;
```

Tuples are positional; element access and destructuring are checked against each position's type. A general array has one element type rather than one per position. Spreading a general array into a fixed-arity call is accepted (`add(...xs)` for `number[]` into two `number` parameters).

## Arrays and element types

An array type is written as `ElementType[]` or `Array<ElementType>`. Every item is checked against that element type. For example, `number[]` cannot be assigned a string element. An empty array needs an annotation because there is no element from which to infer a type.

```ts
const scores: number[] = [10, 12, 15];
const names: string[] = [];
names.push("Asha");
```

Arrays are mutable reference-shaped values. `const` prevents rebinding the array variable; it does not freeze the array contents. Two bindings can refer to the same array, so a mutation through either binding is visible through the other. An annotation may carry the `readonly` qualifier — `readonly number[]` or `readonly [number, number]` — which accepts only an array or tuple type. It is a compile-time read marker only: there is no runtime representation difference and CP3 does not track per-array mutability through the type. See [Arrays and objects](../../../04-values-and-objects/01-arrays-and-objects.md) and [Mutability](../../03-mutability.md).

`Array<number>(n)` constructs a length-form array. A bare `new Array(n)` requires a `.fill(...)` chain or an annotation that pins the element type; an un-annotated length-form binding is rejected with `CP3401`. Only value-like element types (primitives, nullish/union types of those) can be default-initialized — reference-shaped element types must be filled.
