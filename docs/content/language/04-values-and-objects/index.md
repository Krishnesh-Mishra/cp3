---
title: Lists, text, objects and classes
---
## What this lesson covers

You have met values and their kinds; now you use the bundled ones for real: numbered rows, text, labelled bundles with behaviour attached, and named sets of choices. Everyday lists and text come first in this chapter; classes and `interface`s build on the objects you will already have used.

## The words in plain language

- An **array** is a row of boxes with position numbers (`0`, `1`, `2`, ...) called **indexes**; its **length** is how many boxes are in use.
- An **object** is a bundle of named values called **fields** or properties, written on the spot as an object literal such as `{ name: "Asha" }`.
- A **reference** is a handle pointing at a row or bundle. Copying the handle copies the pointer, not the contents -- two names can **alias** the same thing.
- A **class** is a recipe for making such bundles again and again, with methods attached; each made bundle is an **instance**, and `this` means the instance at hand.
- A **string** is text that never changes in place: operations build a new string and leave the original alone.
- An **enum** is a named, closed list of choices, backed by numbers or by text -- never both in one enum.

```ts
import console from "std/console";

const scores: f64[] = [8, 10, 9];
const user = { name: "Asha", active: true };

console.log(`${scores.length} ${user.name} ${user.active}`);
```

Expected output:

```text
3 Asha true
```

## The map of this chapter

- [Arrays and object literals](./01-arrays-and-objects.md) -- labelled bundles written on the spot, sharing one object through two names, and choosing the right container.
- [Lists (arrays)](./04-arrays/index.md) -- the full row toolbox: creating and reading boxes, adding and removing, searching, transforming, sorting, and copying.
- [Text (strings)](./05-strings/index.md) -- working with text by searching, slicing, changing case, splitting, and joining, with byte and character counts kept apart.
- [Classes: objects with behaviour](./02-classes-and-interfaces/index.md) -- recipes for making bundles with behaviour: fields, constructors, methods, inheritance, and interface promises.
- [Enums](./03-enums.md) -- naming a fixed set of choices once, so stray numbers and strings cannot sneak in where only those choices belong.

## Recap

- Arrays are numbered rows with one element kind; objects are labelled bundles; classes are reusable recipes for objects.
- Strings are fixed once made -- each edit builds a new one.
- Enums close a set of choices down to exactly the members you declared.

Next lesson: [Arrays and object literals](./01-arrays-and-objects.md).
