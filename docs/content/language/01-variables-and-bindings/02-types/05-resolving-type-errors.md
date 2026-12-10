---
title: "Resolving type errors"
---
## Type errors are compile-time errors

The analyzer checks assignments, call arity, argument types, member access, conditions, and return values. A diagnostic reports the source location and a stable code. Fix the first type error in a chain first: one bad inference can cause several later messages.

## How to resolve common type errors

| Diagnostic situation | Typical cause | What to inspect |
| --- | --- | --- |
| Assignment has incompatible types (`CP3401`) | A binding's declared or inferred type differs from the assigned value | Compare the source type, destination type, and whether the assignment is intended |
| Unknown name in a type annotation (`CP3302`) | Typo, or a native type name used in a typescript-mode package | Check spelling, `package.json`, and the mode |
| Optional value used as present | The value may be `undefined` or `null` | Add a supported check or a nullish fallback |
| Empty array cannot be inferred | No element type is available from `[]` | Add `ElementType[]` annotation |
| Implicit numeric conversion rejected (`CP3411`) | Native mode has no implicit numeric conversions | Convert explicitly with `parseTo<T>(x)` |
| Unsupported `any` or dynamic shape (`CP3806`) | CP3 does not implement that open-ended TypeScript feature | Use a concrete type, `object`, or a supported `Map`/`Set` collection |
| Arithmetic result does not fit destination | Native arithmetic is checked at the operation's width | Declare the result's actual type or normalize at a boundary |

Fix the earliest error in a chain first. Later messages can be consequences of one incorrect inferred or declared type.
