---
title: Everyday kinds of values
---
## What this lesson covers

Before describing lists or objects, you need the plain, everyday kinds a single value can be: numbers, text, yes/no, and the two different "nothing" values. This short chapter introduces each kind on its own.

## The words in plain language

- A **primitive kind** is a single everyday value, not a bundle: `42`, `"ready"`, `true`.
- A **number** may be an exact integer (`i32` is inferred for `42`) or a fraction such as an `f64` (`2.5`).
- A **string** is text, written in quotes or as a template literal with `${...}` holes.
- A **bool** is exactly `true` or `false`.
- `undefined` means *no value yet*; `null` means *deliberately empty*. They are different kinds and never substitute for each other.

```ts
import console from "std/console";

const count = 42;
const ratio: f64 = 10 / 4;
const label = "ready";
let ready = true;
let absent: f64 | undefined = undefined;

console.log(`${count} ${ratio} ${label} ${ready} ${absent}`);
```

Expected output:

```text
42 2.5 ready true undefined
```

## The map of this chapter

- [Numeric types](./01-number.md) -- exact integers and fractions, checked arithmetic, and no silent conversion between number kinds.
- [`string`](./02-string.md) -- text as a kind: quoted text, template literals, and why `.length` counts UTF-8 bytes.
- [`bool`](./03-boolean.md) -- `true`/`false`, `!`, `&&`, `||`, and why a bare number cannot be used as a condition.
- [`undefined` and `null`](./04-undefined-and-null.md) -- the two nothings, optionality, strict equality, and the `??` fallback.

## Recap

- Numbers, text, and bools are the everyday values; `undefined` and `null` are two separate "nothing" kinds.
- A number used directly as a yes/no condition is refused -- write the comparison out.
- String text is stored as UTF-8, so byte counts and character counts can differ.

Next lesson: [Numeric types](./01-number.md).
