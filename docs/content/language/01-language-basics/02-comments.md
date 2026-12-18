---
title: Comments
---
## What this lesson covers

Comments are text written for humans that the compiler skips over. CP3 has two forms — a line comment and a block comment — and two edge cases worth knowing: an unterminated block comment is a compile error, and a newline after `return` strands the value that follows it.

## The words in plain language

- A **line comment** starts with `//` and runs to the end of the line. Everything after `//` on that line is ignored.
- A **block comment** starts with `/*` and ends at the first `*/`. It may span lines and sit between tokens: `let /* the count */ count = 1;`.
- Comments are **trivia**: the compiler discards them before parsing, so they never affect what the program does — except for the newline facts below.

## The two forms

```ts
import console from "std/console";

// A line comment: everything after // on this line is ignored.
const topic = "comments"; // trailing comments work too

/* A block comment may span
   several lines, like this. */
const after = /* even mid-expression */ "block";

console.log(`${topic} after a ${after}`);
```

Expected output:

```text
comments after a block
```

- `//` comments out the rest of the line, including a trailing comment after real code.
- `/* … */` comments out everything up to the first `*/`, wherever it appears — mid-statement included.

## The two edge cases

1. **Block comments do not nest, and must be closed.** `/* outer /* inner */` ends the comment at the *first* `*/` — text after it is code again. A block comment with no closing `*/` at all is a compile error (`CP3104`, "unterminated block comment"), not silently ignored text.
2. **A newline after `return` ends the statement.** Writing

   ```ts
   function f(): f64 {
     return
     42;
   }
   ```

   returns `undefined` (an error against the `: f64` annotation), because the parser reads `return;` on its own line and the `42;` becomes a separate, unreachable statement. Keep the returned value on the same line as `return`. The semicolon rules behind this are in the next lesson.

## Common pitfalls

- **Commenting out half a block.** `/* … */` ends at the *first* `*/`; nested-looking comment markers do not extend it.
- **Leaving a block comment unterminated** while commenting out a large region (for example, a commented block that itself contains `*/` in a string): the compiler reports `CP3104` at the `/*`.
- **Splitting `return` from its value** with a newline (above): the value never reaches the caller.

## Recap

- `//` comments to end of line; `/* … */` comments to the first `*/`, anywhere between tokens.
- Block comments do not nest, and an unterminated one is an error (`CP3104`).
- A newline right after `return` ends the return statement — keep the value on the same line.

Next lesson: [Statements, Expressions, and Blocks](/language/01-language-basics/03-statements-expressions-and-blocks).
