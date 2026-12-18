---
title: Variables and Constants
---
## What this chapter covers

Every program starts by giving values names it can reuse. This chapter covers **variable declarations** with `let` and `const`: creating a name, changing its value, the legacy `var`, the difference between reassigning a name and mutating what it points at (**mutability** and **immutability**), where a name can be seen (**scope** and **hoisting**), and unpacking several values into several names at once (**destructuring**).

## The words in plain language

- A **binding** is a name tied to a value, like a label stuck on a box. `let count = 5` puts the label `count` on the box holding `5`.
- A **declaration** creates the binding. CP3 has three declaration keywords:
  - `const` — the label is glued down: once stuck, it never moves to a different value. (Short for *constant*.)
  - `let` — the label may move to a new value later. Use it when the value will be replaced.
  - `var` — the older, looser label from JavaScript. It behaves differently (hoisted, `undefined` first) and new CP3 code should prefer `let`/`const`.
- **Reassigning** a binding puts a *different value* behind the same label: `count = count + 1`. That is not the same as *mutating* the contents of an array or object the label points at — the mutability lesson is built on exactly this distinction.
- An **initializer** is the starting value written on the declaration line: in `let count = 5`, the initializer is `5`.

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

## Choosing between `let` and `const` — the working rule

Ask one question: *will this label ever need to point at a different value?*

| Situation | Use | Why |
| --- | --- | --- |
| The value is set once and stays | `const` | The compiler then *guarantees* that no reassignment occurs — including an accidental one months later. |
| The value is replaced as the program runs (counters, accumulators, "current selection") | `let` | Reassignment is the job of `let`. |
| A list or object whose *contents* change, but the label stays | usually `const` | Example: `const scores: f64[] = [7, 8]; scores.push(9);` — the label never moves; the list grows. The [Mutability and Immutability](/language/02-variables-and-constants/04-mutability-and-immutability) lesson explains this in full. |
| A value that may start absent and be filled in later | `let` with an explicit type, such as `let chosen: string \| undefined = undefined;` | The type must admit both states; the [Data Types](/language/03-data-types) chapter teaches how. |

Start with `const`. If reassignment is refused, the compiler is reporting that the program shape requires `let` for that name — change that one declaration to `let`.

## The map of this chapter

- [Declaring Variables with let and const](/language/02-variables-and-constants/01-declaring-variables-with-let-and-const) — the two everyday keywords, type annotations, several names at once, and starting a name with no value.
- [Reassigning Variables](/language/02-variables-and-constants/02-reassigning-variables) — changing values with `=`, `+=`, and `++`; what the compiler rejects (reassigning a `const`, changing the kind of value).
- [The var Keyword and Hoisting](/language/02-variables-and-constants/03-the-var-keyword-and-hoisting) — the legacy keyword, its one distinctive behaviour (a name that exists *before* its line, holding `undefined`), and why new code avoids it.
- [Mutability and Immutability](/language/02-variables-and-constants/04-mutability-and-immutability) — moving a label is not the same as changing what is inside the box: `const` arrays and objects, aliasing, and `freeze`.
- [Scope, Hoisting, and Initialization](/language/02-variables-and-constants/05-scope-hoisting-and-initialization) — where a name can be seen, why reading it before its line is an error, and what value a name starts with.
- [Destructuring](/language/02-variables-and-constants/06-destructuring) — unpacking positions or fields from one value into several names at once.

## Common pitfalls

- **Reassigning a `const`.** `const retries = 0; retries = 1;` is a compile error (in every form: `=`, `+=`, `++`, through a closure). It is not a warning — the program will not run.
- **Expecting `let` to change kind.** `let title = "Draft"; title = 42;` is also a compile error. `let` permits replacing the *value*, never the *kind*. The compiler remembers the kind from the first value (**inference**, taught in [Type Inference and Annotations](/language/03-data-types/03-type-inference-and-annotations)).
- **Forgetting the import.** Typing `console.log(...)` without the `import console from "std/console";` line produces an undefined-name error. The fix is always at the top of the file.

## Recap

- A binding is a labelled box: `const` glues the label down, `let` permits moving it, `var` is the legacy loose label.
- Reassignment (`name = newValue`) moves the label; it never changes a binding's kind.
- Scope says where a name means something; destructuring unpacks one value into many names.

Next lesson: [Declaring Variables with let and const](/language/02-variables-and-constants/01-declaring-variables-with-let-and-const).
