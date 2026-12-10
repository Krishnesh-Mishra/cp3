---
title: Generics and the build
---
This page addresses the intersection of two subjects. **Generics**, reusable code that operates for many types through a placeholder such as `T`, are a *language* topic. Their consequences for *checking, building, and inspection* are compiler topics. This page covers only the second subject and links to the language lesson for the first, so that the two descriptions remain consistent.

## Single generic check, concrete emission

Generic declarations are checked **once, generically**, when the program is type-checked (step 3 of [How a build flows](./02-compilation-pipeline/index.md)). When the compiler later translates the program to C++ (step 4), each *use* with concrete type arguments, whether written explicitly or inferred, is emitted as concrete C++ for those types.

```ts
function identity<T>(value: T): T { return value; }

const name = identity<string>("Ada"); // explicit type argument
const count = identity(3);            // inferred type argument
```

The type arguments in the source incur no runtime cost; the emitted instantiations are real code with real costs, including calls, allocations, and reference operations in the body. Successful compilation is not evidence that a generic path is efficient.

## Consequences for commands

- `cp3c check` provides the type-level result: arguments, constraints, and inference problems are reported here, with `CP3xxxx` codes referencing the relevant spans.
- `cp3c build` / `cp3c run` produce the concrete instantiations. If a generic path behaves unexpectedly, the evidence is in the generated C++ under `.cp3/build/`; compile or run with `--show-runtime` and inspect the emitted form for the instantiation in question.
- Generics do not alter the pipeline, the profiles, or the cache rules in this section. A generic instantiation is additional, or reduced, output of step 4.

## Location of the language rules

Syntax, inference, constraints, defaults, utility types, and which type-level forms exist or are rejected are **language** questions, answered in the language guide. That guide is the single source for those rules; repeating details here would risk divergence:

- [Generics](/language/05-generics/01-generics) — the full language lesson.
- [Collection generics (Map/Set)](/standard-library/12-collections) — the standard library's everyday generic types.

If a statement about generic *language* behaviour appears to conflict with this page, the language guide prevails; this page makes claims only about stages and inspection, above.

## Checklist

1. Type error concerning a generic call: run `cp3c check` and read the earliest diagnostic (see [Diagnostics and generated help](./06-diagnostics.md)).
2. Unexpected performance in a generic hot path: inspect the emitted instantiation in `.cp3/build/` (see [Generated C++ inspection](./10-generated-cpp-inspection.md)); compare it with a concrete non-generic implementation before attributing the result to type arguments.
3. Missing or ambiguous type arguments: this is a language-rule question; consult the language lesson above rather than inferring rules from build behaviour.

## Related pages

- [Generics, in the language guide](/language/05-generics/01-generics)
- [Compiler design](../internal-engineering/01-compiler-design.md)
- [CLI commands](./01-cli-commands/index.md)
- [Compiler optimization and guarantees](./03-optimization-pipeline.md)
