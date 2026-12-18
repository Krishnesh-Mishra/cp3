---
title: Values and Objects
---
## What this chapter covers

The everyday kinds of values that hold other values: **text** you read and search, **rows** you index by position, and **labelled bundles** you build — and then reshape into reusable recipes with behaviour attached. This parent chapter is the map; the three lessons below it teach each family in full.

## The words in plain language

- A **string** is text held in one value: `"Hello"` is a string of five letters. A string never changes in place — operations build a new string.
- An **array** is a line of boxes in a row. Each box holds one value at a numbered position called an **index** (the first box is `0`), and every box holds the same element type. An array name is a **reference** to the row: copying the name copies the handle, not the boxes.
- An **object** is a bundle of named values. Each name is a **property** (also called a **field** in classes) with its own value. A **shape** or **interface** is the checklist of names and kinds such a bundle is checked against; a **class** is a reusable recipe for making bundles with methods attached, and each made bundle is an **instance**.

```ts
import console from "std/console";

const greeting = "Hello";
const scores: f64[] = [8, 10, 9];
const user = { name: "Asha", active: true };

console.log(`${greeting} ${scores.length} ${user.name}`);
```

## The map of this chapter

| Subchapter | What it teaches |
| --- | --- |
| [Strings](/language/05-values-and-objects/strings) | Writing text and template literals, length and indexing, searching, slicing, case and whitespace, splitting and replacing, and building strings by concatenation and conversion |
| [Arrays](/language/05-values-and-objects/arrays) | Arrays and tuples: creating and indexing rows, adding and removing elements, searching, transforming, sorting, slicing and joining, plus typed arrays for binary layouts |
| [Objects and Classes](/language/05-values-and-objects/objects) | Object literals and shapes, classes with fields, constructors, methods, accessors, inheritance and interfaces, enums, deep copying, and the `Object` built-in |

## Choosing a container

Choose by the shape of the question: "where is it?" → an array, indexed by position; "what is it called?" → an object, reached by field name; "what does this text say?" → a string.

Key → value lookups and membership sets are not language built-ins any more: **Maps, Sets, and the other collections are standard-library types** — import them from `std/collections` (for example, `import { Map } from "std/collections";`) and see the standard library's [Collections chapter](/standard-library/12-collections).

## Recap

- Strings are immutable text; arrays are numbered, single-typed rows; objects are labelled bundles checked against shapes.
- Copying a name copies the handle, not the contents — for arrays and objects alike, `const` protects the name, not the insides.
- Maps, Sets, and the other collections live in the standard library (`std/collections`), not in the language chapters.

Next lesson: [Writing Strings and Template Literals](/language/05-values-and-objects/strings/01-writing-strings-and-template-literals).
