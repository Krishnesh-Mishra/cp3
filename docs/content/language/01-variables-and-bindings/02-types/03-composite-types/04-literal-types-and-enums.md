---
title: "Literal types and enums"
---
## Literal types and enums

Literal values can participate in type checking. A union of all-literal members of one string family spells itself as the base family at assignability sites (`"a" | "b"` behaves as `string`); number- and boolean-literal unions behave as their base families as well (`1 | 2` is assignable to/from `number`). An `as const` assertion on an object or array literal preserves the literal types instead and gives the shape a readonly-like form; see [Generics](../../../05-generics/01-generics.md). CP3 also supports enum declarations with their backing-value rules; see the [enums page](../../../04-values-and-objects/03-enums.md) for the implemented syntax.

## Enums

Enums describe a closed named set of values. Number-backed enums read as numbers in arithmetic and relational operators, and a number-backed enum is assignable to `number`; string-backed enums keep the rejections. See [Enums](../../../04-values-and-objects/03-enums.md) for the declaration syntax, arithmetic behavior, and compatibility rules.

## Classes and interfaces

Classes describe runtime objects and methods; interfaces describe a checked shape or contract. They are different tools: a class can have construction and runtime identity, while an interface is a type-level contract. See [Classes and interfaces](../../../04-values-and-objects/02-classes-and-interfaces.md) for constructors, inheritance/implementation rules, methods, and limitations.
