---
title: Giving values names
---
## What this lesson covers

Every program starts by giving values a name it can use again. This chapter covers how names are created, what *kind* of value each name may hold (its **type**), how far a name can be seen, and how to unpack several values into several names at once.

## The words in plain language

- A **binding** is a name tied to a value, like a label stuck on a box. `const greeting = "Hello"` sticks the label `greeting` on the text `"Hello"`.
- A **type** is the kind of value in the box -- text, a number, yes/no, or "nothing yet". The compiler remembers the kind and refuses the wrong kind later.
- **Scope** is the room where a name can be used. A name made inside `{ ... }` stops meaning anything when that room ends.
- `const` glues the label down so it cannot move to a different value. `let` allows the label to move. `var` is an older, looser label kept mainly for readers coming from JavaScript -- new code should use `let`/`const`.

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

## The map of this chapter

- [Creating names with let and const](./01-bindings/index.md) -- creating names with `let`/`const`; the `var` lesson here is mainly for readers coming from JavaScript and recognising older code.
- [Kinds of values (types)](./02-types/index.md) -- the everyday kinds of values, "or" kinds, and how the compiler works out or checks a kind. The list- and object-shape spellings are taught here as *kinds*; you will use those values for real in [Lists, text, objects and classes](../04-values-and-objects/index.md).
- [Mutability and immutability](./03-mutability.md) -- moving a label is not the same as changing what is inside the box.
- [Scope, hoisting, and initialization](./04-scope-and-initialization.md) -- where a name can be seen, and why reading it before its line is an error.
- [Destructuring declarations](./05-destructuring.md) -- unpacking positions or fields from one value into several names at once.

## Recap

- A binding is a labelled box: `const` keeps the label still, `let` lets it move.
- A type records what kind may sit in the box, and `var` is the legacy JavaScript spelling.
- Scope says where a name means something; destructuring unpacks one value into many names.

Next lesson: [Creating names with let and const](./01-bindings/index.md).
