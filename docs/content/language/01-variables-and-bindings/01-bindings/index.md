---
title: "Creating names with let and const"
---
## What this lesson covers

Every program is, at heart, a collection of values with names. This chapter covers the creation of those names — **bindings** — safely: how to declare a name, whether its value may later be replaced, and what the compiler records about its kind (**type**).

The chapter covers the following:

1. Declare names with `let` and `const`, and know when to pick each.
2. Change a `let` name’s value — and know exactly which changes CP3 forbids.
3. Read the older `var` keyword when it appears in existing code, and why new code should avoid it.

## The words in plain language

- A **binding** is a name tied to a value, like a label stuck on a box. `let count = 5` puts the label `count` on the box holding `5`.
- A **declaration** is the line that creates the binding. CP3 has three declaration keywords — three kinds of label:
  - `const` — a label glued down. Once stuck, it never moves to a different box. (The word is short for *constant*.)
  - `let` — a label that may be moved to a new box later. Use it when the value will change.
  - `var` — the older, looser label from JavaScript. It behaves differently (see the third lesson in this chapter) and new CP3 code should prefer `let`/`const`.
- **Reassigning** a binding means putting a *different value* behind the same label: `count = count + 1`. Reassigning is not the same as changing what is *inside* a box — that distinction is the whole subject of the [Mutability](../03-mutability.md) lesson.
- An **initializer** is the starting value written on the declaration line itself: in `let count = 5`, the initializer is `5`.

## A first program, step by step

```ts
import console from "std/console";

const greeting = "Hello";
let count = 0;
count = count + 1;

console.log(greeting);
console.log(`${count}`);
```

Expected output:

```text
Hello
1
```

The statements, in order:

1. `import console from "std/console";` — loads the standard console module so `console.log` exists. `console` is not built into the language; every program that prints starts with a line like this. (See [Global builtins](../../99-global-builtins/index.md) for which names need imports and which do not.)
2. `const greeting = "Hello";` — creates the binding `greeting`, tied to the text `"Hello"`. Because it is `const`, the label is glued: `greeting` will always refer to that value.
3. `let count = 0;` — creates the binding `count`, starting at `0`. `let` allows the label to be moved later.
4. `count = count + 1;` — **reassignment**: read the current value of `count` (0), add 1, and tie the label `count` to the new value (1).
5. The two `console.log` lines print the results. The second uses a **template literal** — text in backticks with `${...}` holes that are filled with values. It is the clearest way to print a mix of words and values, and every lesson in this course uses it. (What a template literal is made of, exactly, is taught in the [Types chapter](../02-types/01-primitive-types/02-string.md).)

## The map of this chapter

- [Declaring names with `let` and `const`](./01-declaring-names.md) — the two everyday keywords, type annotations (`let count: f64 = 0`), and declaring several names at once.
- [Assigning and updating](./02-assigning-and-updating.md) — changing values with `=`, `+=`, and `++`; what the compiler rejects (reassigning a `const`, using a name twice in one room, changing the kind of value).
- [`var`: the legacy way](./03-var-and-hoisting.md) — the older keyword, its one distinctive behaviour (a name that exists *before* its line, holding `undefined`), and the reasons it persists in the language.

## Choosing between `let` and `const` — the working rule

Ask one question: *will this label ever need to point at a different value?*

| Situation | Use | Why |
| --- | --- | --- |
| The value is set once and stays | `const` | The compiler then *guarantees* that no reassignment occurs — including an accidental one months later. |
| The value is replaced as the program runs (counters, accumulators, "current selection") | `let` | Reassignment is the job of `let`. |
| A list or object whose *contents* change, but the label stays | usually `const` | Example: `const scores: f64[] = [7, 8]; scores.push(9);` — the label never moves; the list grows. The [Mutability](../03-mutability.md) lesson explains this in full. |
| A value that may start absent and be filled in later | `let` with an explicit type, such as `let chosen: string \| undefined = undefined;` | The type must admit both states; the [Types chapter](../02-types/index.md) teaches how. |

Start with `const`. If reassignment is refused, the compiler is reporting that the program shape requires `let` for that name — change that one declaration to `let`.

## Common pitfalls

- **Reassigning a `const`.** `const retries = 0; retries = 1;` is a compile error (the exact message is shown in the next lesson). It is not a warning — the program will not run.
- **Expecting `let` to change kind.** `let title = "Draft"; title = 42;` is also a compile error. `let` permits replacing the *value*, never the *kind*. The compiler remembers the kind from the first value (this is **inference**, taught in the [Types chapter](../02-types/02-inference-and-unions/01-inference-and-annotation.md)).
- **Forgetting the import.** Typing `console.log(...)` without the `import console from "std/console";` line produces an undefined-name error. The fix is always at the top of the file.

## Recap

- A binding is a labelled box: `const` glues the label down, `let` permits moving it, `var` is the legacy loose label.
- Reassignment (`name = newValue`) moves the label; it never changes a binding’s kind.
- Print with `console.log` after importing `console` from `"std/console"`.

Next lesson: [Declaring names with `let` and `const`](./01-declaring-names.md).
