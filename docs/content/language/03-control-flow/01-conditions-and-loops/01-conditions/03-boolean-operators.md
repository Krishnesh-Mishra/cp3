---
title: "Boolean operators and short-circuiting"
---
`&&` and `||` combine expressions with short-circuit evaluation. The right side may not execute when the left side determines the result. `!` negates a truthy/falsy expression. `??` selects a fallback for nullish (`null` or `undefined`) values and has different behavior from `||`; chains such as `a ?? b ?? 42` are accepted.

Loose equality has a CP3-specific rule: `==` against a `null`/`undefined` literal matches only the same flavor (`null == undefined` is `false`, unlike JS), and the compiler flags the pattern with a warning (`CP3520`). Use `===` for a literal check.
