---
title: Operators
---
## What this chapter covers

An **operator** is a symbol that works on values: `+` adds, `==` compares, `&&` combines questions, `=` assigns. This chapter is the complete operator reference for CP3, one page per family, with the precedence table that says how bare expressions group.

## The families

| Family | Operators | Page |
| --- | --- | --- |
| Arithmetic | `+ - * / % **` and unary `-` `+` | [Arithmetic Operators](/language/06-operators/01-arithmetic-operators) |
| Comparison | `< > <= >= == != === !==` | [Comparison Operators](/language/06-operators/02-comparison-operators) |
| Logical | `&& \|\| !` and nullish `??` | [Logical Operators](/language/06-operators/03-logical-operators) |
| Bitwise and shift | `& \| ^ ~ << >> >>>` | [Bitwise and Shift Operators](/language/06-operators/04-bitwise-and-shift-operators) |
| Assignment and update | `= += -= *= /= %= **= &= \|= ^= <<= >>= >>>= &&= \|\|= ??=` and `++ --` | [Assignment and Update Operators](/language/06-operators/05-assignment-and-update-operators) |
| Ternary and others | `?:`, `in`, `instanceof`, `typeof`, range `..`, optional chaining `?.` | [The Ternary Operator and Other Operators](/language/06-operators/06-ternary-and-other-operators) |

## Precedence: how expressions group

When operators meet with no parentheses, precedence decides the grouping. From loosest-binding to tightest-binding:

| Tighter → | Expression shape |
| --- | --- |
| loosest | assignment `=` and compound assignments (right-associative: `b = a = 5`) |
| | ternary `cond ? a : b` |
| | nullish `??` |
| | logical or `\|\|`, then logical and `&&` |
| | bitwise or `\|`, then xor `^`, then and `&` |
| | equality `== != === !==` |
| | relational `< > <= >=`, `in`, `instanceof` |
| | range `..` |
| | shift `<< >> >>>` |
| | additive `+ -`, then multiplicative `* / %`, then power `**` (right-associative: `2 ** 3 ** 2` is `2 ** (3 ** 2)`) |
| | unary `- + ! ~ typeof` and prefix `++ --` |
| tightest | postfix: member access `.`, calls `(...)`, indexing `[…]`, optional chaining `?.`, postfix `++ --`, non-null assertion `!` |

Pinned examples:

```ts
import console from "std/console";

console.log(2 + 3 * 4);       // 14  — * before +
console.log(2 + 3 * 4 ** 2);  // 50  — ** before * before +
console.log(10 % 3 * 2);      // 2   — % and * same level, left to right
console.log(!0 === true);     // true — ! before ===
```

Parentheses always win: `(2 + 3) * 4` is `20`, not `14`. When in doubt, parenthesise — the checker never minds.

## Two rules that surprise JavaScript readers

1. **Operators return deciding operands, not just `bool`.** `5 && 6` is `6`, `0 || "x"` is `"x"`, `0 ?? 42` is `0`. The logical page explains each family.
2. **Condition positions are stricter than operators.** A number may not be used directly as an `if`/`while`/`for`/ternary condition (`CP3809`) — write the comparison out. But `!`, `&&`, and `||` *operands* keep the older truthiness rules. See [Conditions](/language/07-control-flow/conditions) and [Booleans](/language/03-data-types/01-booleans).

## Recap

- Six operator families, one page each; assignment is an expression, and `**` groups right-to-left.
- Precedence runs from assignment (loosest) to member access and calls (tightest); parentheses override everything.
- `%`, `/`, and friends follow the operand kinds — integer kinds divide exactly and trap on overflow, `f64` follows IEEE rules. Details in [Numbers](/language/04-numbers).

Next lesson: [Arithmetic Operators](/language/06-operators/01-arithmetic-operators).
