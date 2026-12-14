---
title: "Rules that change"
---
Five differences affect most JS ports. Each is covered on a separate page below.

## In this section

- [Bindings, equality, and null](./01-bindings-equality-and-null.md) - `var`, `const` contents, `==` vs `===`, coercion, numeric conditions
- [Types: any, void, unknown](./02-types-any-void-unknown.md) - banned annotations, dynamic keys, `delete`, `arguments`, `for...in`
- [Arrays, strings, and sort](./03-arrays-strings-and-sort.md) - boolean comparators, in-place mutation, byte length vs code points
- [Functions, classes, and this](./04-functions-classes-and-this.md) - closures, detached methods, no prototypes
- [Numeric types](./05-numeric-modes.md) - native scalar types, literal inference, and checked conversions

## Summary

| JS/TS pattern | CP3 |
| --- | --- |
| `if (count)` | `if (count > 0)` - a numeric condition is banned (CP3809) |
| `a.sort((x, y) => x - y)` | `a.sort((x, y) => x < y)` - comparators return `bool` |
| `JSON.parse(text)` | `JSON.parse<Type>(text)` - the type argument is required |
| `text.length` counts characters | `text.length` counts UTF-8 bytes; use `for...of` / `charAt` for characters |
| `function f(): void` | `function f(): undefined` - `void` is banned as an annotation |

Next: [Bindings, equality, and null](./01-bindings-equality-and-null.md).
