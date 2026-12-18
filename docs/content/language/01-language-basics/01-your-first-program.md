---
title: Your First CP3 Program
---
## What this lesson covers

What a CP3 source file is and how it runs: top-level statements execute in order when the module loads, declarations are recipes that wait to be called, and `import` lines bring in the standard-library names your program prints with.

## The words in plain language

- A **module** is one source file. Its top-level statements run once, in order, when the module loads.
- An **import** loads another module and binds its exports to names in this file: `import console from "std/console";` makes `console.log` available.
- A **declaration** (`function greet(...) { ... }`, `const who = "world";`) creates a name. Function declarations are recipes — the steps inside run only when the function is called.
- The **entry module** is the file the toolchain starts from. Its top-level statements are your program's starting line; there is no required `main` function.

## A complete program, line by line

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

1. `import console from "std/console";` — loads the standard console module that provides `console.log`. `console` is **not** built into the language; every program that prints starts with a line like this. Bare `console.log(...)` without the import is an undefined-name error, and the compiler's message shows the exact import to add.
2. `function greet(name: string): string { ... }` — declares the `greet` function. Nothing inside the braces runs yet; the declaration only records the recipe. (Function declarations are hoisted within their block, so calling `greet` before this line would also work — see [Declaring and Calling Functions](/language/08-functions-and-closures/01-declaring-and-calling-functions).)
3. `const who = "world";` — a top-level statement that runs when the module loads, creating the name `who`.
4. `console.log(greet(who));` — calls `greet` with `"world"`, gets back `` `Hello, world!` `` (a **template literal**: text in backticks with `${...}` holes filled with values), and prints it.
5. `console.log("Done.");` — runs next, because top-level statements run in order.

## What runs, and when

- **Imports load first.** Imported modules initialise once, in dependency order, before the importing module's own statements run (see [Importing and Exporting Modules](/language/12-modules-and-imports/01-importing-and-exporting-modules)).
- **Declarations wait.** A function body runs only at a call. A `const` initializer runs at its own line, in order.
- **The module then stays available** for its exported functions to be called by importers; top-level statements do not re-run.

## Common pitfalls

- **Forgetting the console import.** `console.log(...)` without `import console from "std/console";` fails with an undefined-name error. The fix is always an import line at the top of the file.
- **Expecting a `main` function to be required.** It is not: top-level statements are the program. Functions named `main` are just functions until something calls them.
- **Assuming declaration order is call order.** A function declared at the bottom can be called from a statement at the top (hoisting) — but a `const` initializer still runs at its own line, so reading the name before that line is an error (see [Scope, Hoisting, and Initialization](/language/02-variables-and-constants/05-scope-hoisting-and-initialization)).

## Recap

- A `.cp3` file is a module; its top-level statements run in order when it loads.
- Imports bring in names (`console` needs one); declarations are recipes that run when called.
- There is no required `main`: the entry module's own statements start the program.

Next lesson: [Comments](/language/01-language-basics/02-comments).
