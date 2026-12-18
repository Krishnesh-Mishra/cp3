---
title: Statements, Expressions, and Blocks
---
## What this lesson covers

The grammar's working parts: a **statement** ends with a semicolon (with automatic insertion in three safe spots), an **expression** computes a value inside a statement, and a **block** groups statements and creates a scope. This is the lesson the semicolon question gets answered in — once, completely.

## The words in plain language

- A **statement** is one instruction: a declaration (`let count = 1;`), a call (`console.log(count);`), a jump (`return;`, `break;`), or a control statement (`if (...) { ... }`).
- An **expression statement** is just an expression run for its effect: `count = count + 1;` assigns, `items.push(x);` calls, `i++;` updates.
- An **expression** computes a value and can appear anywhere a value is expected: `1 + 2 * 3`, `greet("Ada")`, `score > 0 ? "pass" : "fail"`.
- A **block** is `{` statements `}`. Blocks appear after `if`, loops, and functions, and anywhere you want a smaller **scope** for names declared inside.

## Semicolons: required, with automatic insertion

Most statements end with `;`. When you leave it out, CP3 inserts one automatically in exactly three safe spots:

1. **Before a closing brace** — `}` ends the statement for you.
2. **At end of file.**
3. **Across a newline** — if the next token starts a new line, the statement is taken to end there.

```ts
import console from "std/console";

let total = 0            // no semicolon: inserted at the newline
total = total + 2;
{
  total = total + 3      // no semicolon: inserted before }
}
console.log(`${total}`)  // no semicolon: inserted at end of file
```

Expected output:

```text
5
```

The exception that proves the rule: a statement split across lines *before it is complete* is one statement, because automatic insertion only fires where a statement could end. And in a `for` header — `for (let i = 0; i < 3; i++)` — the two semicolons are **separators** between the setup, test, and update parts, not statement endings; they are always required there (see [The for Loop](/language/07-control-flow/loops/01-the-for-loop)).

Two consequences worth memorising:

- **`return` and its value belong on one line.** A newline after `return` ends the statement (rule 3), so the value on the next line is never returned — see [Comments](/language/01-language-basics/02-comments).
- **Automatic insertion needs the newline.** `let a = 1 let b = 2;` on one line with no semicolon is an error (`expected ';'`), because none of the three safe spots applies mid-line.

## Blocks create scope

```ts
import console from "std/console";

let message = "outer";
{
  let message = "inner";
  console.log(message); // inner
}
console.log(message);   // outer
```

Expected output:

```text
inner
outer
```

The inner `message` is a *different binding* that shadows the outer one inside the block; the outer `message` is untouched. Scope rules in full — including loop headers and function bodies — are in [Scope, Hoisting, and Initialization](/language/02-variables-and-constants/05-scope-hoisting-and-initialization).

## Common pitfalls

- **Relying on insertion mid-line.** Without a `;` *and* without a newline (or `}`/EOF), the parser reports `expected ';'`. Write the semicolon; treat insertion as a safety net, not a style.
- **Splitting `return` from its value** across a newline (see above).
- **Expecting `for` header semicolons to be optional.** Inside `for (…; …; …)` they are syntax, not terminators.

## Recap

- Statements end with `;`; CP3 inserts one automatically before `}`, at end of file, and across a newline — nowhere else.
- Expressions compute values inside statements; assignment and calls are expressions used as statements.
- Blocks group statements and create scope; the `for` header's semicolons are required separators.

Next chapter: [Variables and Constants](/language/02-variables-and-constants) — creating names with `let` and `const`.
