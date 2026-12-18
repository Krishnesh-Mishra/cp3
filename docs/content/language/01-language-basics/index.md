---
title: Language Basics
---
## What this chapter covers

Every CP3 program is built from the same small pieces: **files** that run top to bottom, **statements** that do things, **expressions** that compute values, and **blocks** that group statements. This short chapter teaches those pieces once, so every later chapter can use the words without re-explaining them.

## The words in plain language

- A **source file** (`.cp3`) is a module: a sequence of statements, declarations, and functions. Top-level statements run in order, from the first line to the last, when the module loads.
- A **statement** is an instruction the program carries out: `console.log("hi");`, `let count = 1;`, `return 7;`.
- An **expression** computes a value: `1 + 2`, `name`, `greet("Ada")`, `` `count=${count}` ``. Expressions appear *inside* statements.
- A **block** groups statements between `{` and `}`. Blocks create **scope**: names declared inside a block are visible inside it (see [Scope, Hoisting, and Initialization](/language/02-variables-and-constants/05-scope-hoisting-and-initialization)).
- A **semicolon** `;` ends most statements. CP3 inserts one automatically in three safe spots (before `}`, at end of file, across a newline) — full rules in [Statements, Expressions, and Blocks](/language/01-language-basics/03-statements-expressions-and-blocks).
- A **comment** is text the compiler ignores: `//` to end of line, or `/* … */` spanning lines (see [Comments](/language/01-language-basics/02-comments)).

## A first program, complete

```ts
import console from "std/console";

function greet(name: string): string {
  return `Hello, ${name}!`;
}

const who = "world";
console.log(greet(who));
console.log("Done.");
```

Expected output:

```text
Hello, world!
Done.
```

Read it top to bottom: load the console module, declare a function, create a name, then run the two printing statements. Nothing runs until the statements at the bottom are reached — declarations themselves are recipes, not actions. (Printing needs the import: `console` is a standard-library module, not a language builtin. The [Global Built-ins](/language/15-global-built-ins) chapter lists which names need imports and which do not.)

## The map of this chapter

- [Your First CP3 Program](/language/01-language-basics/01-your-first-program) — what a source file is, how top-level code runs, and what `import` lines do.
- [Comments](/language/01-language-basics/02-comments) — line comments, block comments, and the two ways comments bite (unterminated blocks, values stranded after `return`).
- [Statements, Expressions, and Blocks](/language/01-language-basics/03-statements-expressions-and-blocks) — semicolons and automatic insertion, `return` on one line, and blocks as scope.

## Recap

- A `.cp3` file is a module whose top-level statements run in order.
- Statements do things; expressions compute values inside them; blocks group statements and create scope.
- Semicolons end statements (with automatic insertion in safe spots); comments are ignored text.

Next lesson: [Your First CP3 Program](/language/01-language-basics/01-your-first-program).
