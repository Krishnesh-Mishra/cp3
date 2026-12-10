---
title: "Conditions and loops"
---
## What this lesson covers

Programs that only run top-to-bottom can do very little. **Control flow** is how a program *chooses*: run this block or that one, repeat something until it is done, stop early, or leave a function with an answer. This chapter teaches every choosing-tool CP3 has, in the order you will reach for them.

## The words in plain language

- A **condition** is a question with a yes/no (`boolean`) answer: "is the count greater than zero?"
- A **branch** is one of the paths a condition selects. `if` picks between branches.
- **Narrowing** means: after a check, the compiler knows *more* about a value's kind than it did before. After `if (box === undefined) { return … }`, the compiler knows `box` is *not* `undefined` on the following lines — so `box.a` becomes legal. Narrowing is proof-carrying: the compiler only narrows where a supported guard actually proves something.
- A **loop** repeats a block of statements. **Iteration** is one single pass through the block.
- A **label** is a name you can put on a loop or block so `break`/`continue` can target it from deep inside nested code.

## The map of this chapter

### Conditions

- [`if`/`else` and narrowing](./01-conditions/01-if-else-and-narrowing.md) — choosing between paths, and how guards teach the compiler what a value must be
- [`switch`](./01-conditions/02-switch.md) — choosing among many labelled cases
- [Boolean operators and short-circuiting](./01-conditions/03-boolean-operators.md) — `&&`, `||`, `!`, `??`, and why the right side sometimes never runs

### Loops

- [Counted `for`](./02-loops/01-for.md) — repeat a counted number of times
- [`while` and `do...while`](./02-loops/02-while-and-do-while.md) — repeat while a condition holds
- [`for...of` and `for await`](./02-loops/03-for-of-and-for-await.md) — visit every item of a collection
- [`for...in` over collections](./02-loops/04-for-in.md) — visit keys and indexes
- [Break, `continue`, and labels](./02-loops/05-break-continue-and-labels.md) — leaving and skipping, precisely

### Leaving functions

- [Return and unreachable paths](./03-return-and-unreachable-paths.md) — handing back a value, and the compiler's "every path must answer" rule

## The one rule every condition obeys

A condition must be a `boolean`. A number used directly as a condition — `if (3)`, `if (count)` where `count` is a number — is a **compile error** (`CP3809`, "banned JavaScript syntax") in *both* package modes. Write the comparison out: `if (count > 0)`. The full reason, and the narrow exceptions (nullable guards like `if (box)`), are taught in [Boolean operators](./01-conditions/03-boolean-operators.md) and [Narrowing](./01-conditions/01-if-else-and-narrowing.md).

## Related pages

- [Bindings and declarations](/language/01-variables-and-bindings/01-bindings)
- [Functions and closures](/language/02-functions/01-functions-and-closures)
- [Global builtins](/language/99-global-builtins)
