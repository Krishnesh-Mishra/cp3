---
title: "Rejected Type Names: any, void, and unknown"
---
## What this lesson covers

Every TypeScript programmer reaches for three spellings first — `any`, `void`, and `unknown`. In CP3 all three are **rejected as annotations**, deliberately and permanently. This short lesson gives each one's exact diagnostic, why the ban exists, and the honest replacement to write instead, so the refusal is never left to interpretation.

## The words in plain language

- **Banned** here means the checker reports an error and the program does not run. It is not a warning that can be ignored, and there is no compiler flag that restores these spellings.
- A **concrete type** is a kind that says exactly what may be stored: `f64`, `string`, a named shape, a union written out in full. Concrete is the opposite of "anything".
- **`object`** is CP3's spelling for an untyped stored value: the box keeps whatever initializer it was given (a record, a literal, a class instance), and in exchange offers *no* fields. It is the legal home for values held opaquely by design.

Why ban three familiar words? Because each one *pretends* to be checked while meaning "we do not know". CP3's design rule is that an annotation is a promise the compiler enforces; a spelling that promises nothing is refused outright, with a message pointing at the correct alternative.

## The three refusals, exactly

| Spelling | Diagnostic | Message (essence) | Write instead |
| --- | --- | --- | --- |
| `any` | `CP3806` | there is no `any` type | A concrete type, or `object` for an untyped stored value |
| `void` | `CP3420` | the `void` type is removed; annotate the return as `undefined` instead | Return kind `undefined`; `Promise<undefined>` for an empty promise |
| `unknown` | `CP3421` | the `unknown` type is removed; use a concrete type, or `object` for an untyped value | A concrete type, `object`, or a generic parse such as `JSON.parse<Config>(text)` |

The ban applies in **every annotation position**: variable declarations, parameters, return kinds, type aliases, and type arguments (`Promise<void>`, `void[]`, `unknown[]`, `x: unknown = 5` — all refused, because nested spellings are checked recursively). Internally the compiler still uses its own error/unknown sentinels for recovery, but none of that is spellable in source code.

## Replacements, worked

"Produces nothing":

```ts
function announce(message: string): undefined {
  console.log(message);
}
```

(Full runnable form with the console import: [Functions](/language/08-functions-and-closures/01-declaring-and-calling-functions). A bare `return;` is accepted in such a function.)

"Hold a value I will not inspect here":

```ts
type Point = { x: f64; y: f64 };
const p: Point = { x: 1, y: 2 };
const held: object = p;
```

`held` stores the point opaquely. Reading a field back (`held.x`) is rejected (`CP3401`, the object kind has no C++ representation for field access) — that rejection is the point: an `object` value has promised no fields, so the checker cannot invent any. Where the fields are needed, keep the concrete type (`Point`) in the first place, or narrow/cast at a controlled boundary; a cast from `object` to a compound shape with no runtime conversion is itself diagnosed rather than silently producing an invalid value.

"Parse outside data into a known shape": supply the shape as a type argument and let the parser check the text against it — `JSON.parse<Config>(text)` — instead of accepting `unknown` and hoping. (JSON parsing is taught in [JSON](/standard-library/09-json); `JSON.parse` without a type argument is itself an error, `CP3208`.)

## Common pitfalls

- **Porting `any` as a placeholder "to fix later".** CP3 refuses at the first check; choose `object` (opaque storage) or the real union now.
- **Annotating effect-only functions `: void`.** Write `: undefined`; for async effect-only work, `Promise<undefined>`.
- **Treating `object` as a readable record.** It has no fields by definition. Name the required shape.
- **Hiding a banned spelling inside a generic argument** (`Promise<void>`, `unknown[]`). Nesting does not smuggle it past the checker.

## Recap

- `any` → `CP3806`; `void` → `CP3420`; `unknown` → `CP3421`. All positions, no flag.
- Replacements: concrete types, `undefined` for no-result returns, `object` for opaque storage, typed parses for outside data.

Next lesson: [Fixing Type Errors](/language/03-data-types/05-fixing-type-errors) — reading every diagnostic in this family and fixing the first one.
