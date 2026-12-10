---
title: "Resolving type errors"
---
## What this lesson covers

Type errors are readable once the diagnostic format is understood. Every CP3 diagnostic carries a stable code (`CP3401`, `CP3411`, …), a source location, and a sentence that names the actual mismatch. This lesson states a fixed procedure for fixing them — fix the *first* error, read what it compares, change one thing — plus a field guide to the most common codes, each with its cause and fix.

## The words in plain language

- A **diagnostic** is one compiler message: a code, a place in the file, and an explanation. Errors stop the program from being built; warnings (for example `CP3520`, `CP3521`) let it run while indicating that a pattern is dangerous.
- The **first error wins**: later messages are often consequences of the first bad inference or annotation. Fixing errors in file order, one at a time, is faster than reading the whole list.
- **Assignability** is the checker's yes/no question: "may a value of this kind be stored in a slot expecting that kind?" Most type errors are a "no" to that question, at a specific line.

## The procedure (use it every time)

1. **Jump to the first error's location.** Read the two kinds it names (source kind, destination kind). If the message does not name kinds, read the whole sentence — CP3's messages are written to be acted on.
2. **Decide which side is wrong.** Usually the *declaration* side: a missing annotation, a too-narrow inferred kind, or a wrong-mode spelling. Sometimes the *value* side: the wrong kind of value was produced for that slot.
3. **Change one thing, re-check.** Run `cp3 check` (or use the editor diagnostics). One fix at a time keeps cause and effect visible; three speculative edits do not.
4. **If the kinds look identical, suspect freshness or mode.** Fresh-literal excess-property checks and the `"typescript"`/`"native"` vocabulary produce "impossible-looking" mismatches — both have dedicated sections below.

## Field guide: the common diagnostic codes

| Code | Severity | What it means | The fix it is asking for |
| --- | --- | --- | --- |
| `CP3301` | error | Undefined name (a value name that does not exist) | Check the spelling; remember `console`/`Math`/`JSON` need an import from `"std/..."` |
| `CP3302` | error | Cannot find a type name | Typo — or a native-mode name (`i32`) used in a `"typescript"` package (see `CP3414` row) |
| `CP3303` | error | Duplicate declaration in one scope | Rename one binding, or move it to a nested block (shadowing) |
| `CP3305` | error | Unknown member on a known shape | Check the field name against the shape; a missing destructured property reports here too |
| `CP3401` | error | Type mismatch (the general workhorse) | Compare the two named kinds; fix the declaration or convert explicitly |
| `CP3403` | error | Arity mismatch — wrong number of arguments | Match the parameter list; optional (`?`) and rest (`...`) parameters change what counts |
| `CP3404` | error | Calling something that is not callable | The callee's kind is not a function type; check what the name refers to |
| `CP3408` | error | Cannot reassign a `const` binding | Change the declaration to `let`, or stop reassigning (contents may still change — see [Mutability](../03-mutability.md)) |
| `CP3409` | error | Excess property on a fresh literal | Remove/rename the extra field, or extend the shape deliberately |
| `CP3410` | error | Missing required property | Supply the field the shape demands |
| `CP3411` | error | Mixed numeric kinds; no implicit conversions (native mode) | Convert one side explicitly with `parseTo<T>(x)` (or a checked `x as T` for numerics) |
| `CP3412` | error | Generic constraint not satisfied | Supply a type argument that meets the `extends` bound (see [Generics](/language/05-generics/01-generics)) |
| `CP3414` | error | Type name unavailable in this mode / unknown native spelling | `"typescript"` package: native names (`i32`, `f32`) need `"typeSystem": "native"`. `"native"` package: `number`/`boolean` spellings suggest `f64`/`bool`; `bigint` is not a CP3 type at all |
| `CP3415` | error | Invalid condition (a `void` condition) | Give the condition a boolean (or nullish-guard) kind |
| `CP3416` | error | No matching overload | Some overload exists, none accepts these arguments — adjust the call or add the overload (see [Functions](../../02-functions/01-functions-and-closures/02-parameters.md)) |
| `CP3420` / `CP3421` | error | Retired spellings `void` / `unknown` | `undefined`; concrete type or `object` — see [Retired type names](./04-retired-type-names.md) |
| `CP3504` | error | Function can fall off the end without returning | Return on every path, or annotate the result `undefined` (see [Functions](../../02-functions/01-functions-and-closures/01-declaring-and-calling.md)) |
| `CP3506` | error | `await` outside an async function or the top level | Mark the function `async`, or move the `await` to the top level |
| `CP3507` | error | Destructuring declaration without an initializer (function-local) | Give the pattern a source value — see [Destructuring](../05-destructuring.md) |
| `CP3520` | warning | Loose `==` against a nullish literal | Use `===` per flavour (`undefined` and `null` are different kinds) |
| `CP3521` | warning | `parseTo` on a non-literal string outside `try` | Wrap in `try`/`catch`, or parse a checked literal |
| `CP3806` | error | Banned `any` annotation | Concrete type or `object` — see [Retired type names](./04-retired-type-names.md) |
| `CP3809` | error | Numeric condition (`if (count)`) | Write the comparison: `if (count > 0)` — see [Boolean](./01-primitive-types/03-boolean.md) |

Exact message wording can evolve between releases; the code and the named kinds are the stable contract. When a message and this table disagree, believe the message.

## Worked example: one chain, one fix

```ts
let title = "Draft";
// title = 42;              // CP3401: type mismatch — string binding, number value

let chosen: string | undefined = undefined;
// chosen = 12;             // CP3401 again — intended fix is the annotation, not the value

let wide: i64 = 1;
// in a native package: let narrow: u32 = wide;  // CP3411 — convert explicitly:
// let narrow: u32 = parseTo<u32>(wide);
```

Each commented line fails for the reason its neighbouring comment states. Notice the pedagogical order CP3 is teaching: when the value is *intended*, the annotation is wrong — widen the annotation to a union (`string | undefined` still refuses `12`; `string | number` would accept it) rather than fighting the assignment.

## The two "impossible-looking" mismatches

1. **Freshness.** `{ id: 1, value: [1], extra: true }` assigned directly to a `SomeType` annotation fails with an excess-property error naming `extra`, while the same object stored in a variable first assigns cleanly. The literal is fresh and checked exactly; the variable is checked structurally (required fields must match, extras tolerated). See [Object shapes](./03-composite-types/02-object-shapes-and-interfaces.md).
2. **Mode.** `let x: i32 = 1;` inside a default package fails with `CP3414` ("not available in typescript mode; use the native mode"). The kinds did not mismatch — the *vocabulary* did. Check the nearest `package.json`'s `typeSystem` field before anything else. See [Selecting the project type mode](../../07-native-types/01-project-type-system.md).

## Common pitfalls

- **Fixing the last error first.** Chains collapse once the first error is fixed; later messages are usually echoes.
- **Silencing a mismatch by widening the annotation to a banned spelling.** `any`/`unknown`/`void` are refused outright; widen to an honest union or `object` instead.
- **Reading a warning as an error (or vice versa).** `CP3520`/`CP3521` warn and the program still runs; everything else in the table stops the build.
- **Guessing instead of reading the named kinds.** The message already compares source and destination kinds — the fix is almost always visible in that one sentence.

## Recap

- Fix the first diagnostic, change one thing, re-check. Repeat.
- The general mismatch is `CP3401`; arity is `CP3403`; const reassignment is `CP3408`; numeric mixing is `CP3411`; wrong-mode vocabulary is `CP3414`.
- Fresh-literal strictness and package mode explain the two mismatches that look impossible.

Next chapter: [Mutability](../03-mutability.md) — replacing a binding's value versus changing the contents it points at.
