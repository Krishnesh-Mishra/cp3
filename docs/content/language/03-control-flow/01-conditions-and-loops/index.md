---
title: "Conditions and loops"
---
CP3 provides familiar structured control flow. Conditions are checked by the analyzer; loop declarations follow the language's binding and scope rules.

## In this section

### Conditions

- [`if`/`else` and narrowing](./01-conditions/01-if-else-and-narrowing.md) - boolean conditions, branch narrowing, and merging arms
- [`switch`](./01-conditions/02-switch.md)
- [Boolean operators and short-circuiting](./01-conditions/03-boolean-operators.md)

### Loops

- [Counted `for`](./02-loops/01-for.md)
- [`while` and `do...while`](./02-loops/02-while-and-do-while.md)
- [`for...of` and `for await`](./02-loops/03-for-of-and-for-await.md)
- [`for...in` over collections](./02-loops/04-for-in.md)
- [Break, `continue`, and labels](./02-loops/05-break-continue-and-labels.md)

- [Return and unreachable paths](./03-return-and-unreachable-paths.md)

## The boolean condition rule

A condition must be a `boolean` (or `bool` in a native package). Numeric conditions are banned JavaScript syntax in **both** type modes: `if (3)` is a compile error (`CP3809`) - write `if (x > 0)` instead. See [`if`/`else` and narrowing](./01-conditions/01-if-else-and-narrowing.md).

## Related pages

- [Bindings and declarations](../../01-variables-and-bindings/01-bindings.md)
- [Functions and closures](../../02-functions/01-functions-and-closures.md)
- [Global builtins](../../99-global-builtins.md)
