---
title: "Reading JSON text into values"
---
## What this lesson covers

This chapter is the way in for `std/json`: turning JSON text that arrived from outside your program into a CP3 value you can safely use. It is part of the [JSON chapter](../index.md), and every example binds the import as `import JSON from "std/json";` -- that spelling is the module.

This chapter covers only text already in hand. Files and chunk-by-chunk input have their own later chapters, and they reuse the same checking you meet here.

In plain words:

- **JSON text** is a string claiming to hold data: objects, arrays, strings, numbers, booleans, and `null`, and nothing else.
- **A shape, written `T`**, is the structure you demand for that data -- for example an interface saying which fields must exist and what kind each field must be.
- **Validation** is the runtime check that the decoded text really has that shape. It is not a cast: malformed text, missing or mistyped required fields, and duplicate keys are refused.
- **Verify** is the same check folded into a yes/no answer. `JSON.verify<T>(text)` tells you whether the text has shape `T` without giving you the value, and it never throws.
- **Application rules** are the checks validation cannot do for you: numeric ranges, formats, and rules between fields. Those remain your code, immediately after the boundary.

The type argument is mandatory on both entry points: a bare `JSON.parse(text)` or `JSON.verify(text)` is a compile error (`CP3208`). Extra keys beyond `T` are ignored and keys match case-sensitively, but shape alone does not prove sense.

Pick `parse<T>` when you need the value, and `verify<T>` only when the verdict alone is the product -- probing a shape, or gating text you will not parse yet. Verifying and then parsing the same text checks it twice.

## The map of this chapter

1. [Parsing typed JSON](./01-parse-typed-json.md) -- `JSON.parse<T>(text)`: decode and runtime-validate against `T`, throwing a catchable error on malformed text or shape mismatch.
2. [Verifying and validating](./02-verify-and-validate.md) -- `JSON.verify<T>(text)`: the same checker as a never-throwing `bool`, plus why application rules are still yours after a `true`.

## Recap

1. `parse<T>` keeps the value and refuses bad shape; `verify<T>` keeps only the verdict and never throws.
2. The `<T>` is required everywhere (`CP3208` without it); required members must be present and correctly typed, extras are ignored, and duplicate keys fail.
3. Treat a successful parse as structural trust only -- enforce ranges, formats, and cross-field rules yourself, at the same boundary.

Next: [Parsing typed JSON](./01-parse-typed-json.md).
