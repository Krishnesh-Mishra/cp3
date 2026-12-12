---
title: Generics and the build
---
This page addresses the intersection of two subjects. **Generics**, reusable code that operates for many types through a placeholder such as `T`, are a *language* topic. Their consequences for *checking, building, and inspection* are compiler topics. This page covers only the second subject and links to the language lesson for the first, so that the two descriptions remain consistent.

## Single generic check, template emission

Generic declarations are checked **once, generically**, when the program is type-checked (step 3 of [How a build flows](./08-compilation-pipeline/index.md)): semantic analysis registers the type parameters (`registerTypeParams` in `src/sema/src/support/scopes.cpp`) and checks the declaration body against them, and each call site infers its arguments and checks them against those parameters and any constraint (`src/sema/src/checks/call/generic_check.cpp`). When the compiler later translates the program to C++ (step 4), the declaration is emitted as a C++ template — `template <typename T, …>` for a function, and the corresponding template head for a generic class or member (`src/codegen/src/support/core/generic.cpp`, `src/codegen/src/emit/class/class_decl.cpp`). Explicit type arguments become the template argument list at the call site; inferred type arguments rely on C++ deduction. Clang instantiates the template at each concrete use during native compilation. There is no generic value box and no erased representation.

```ts
function identity<T>(value: T): T { return value; }

const name = identity<string>("Ada"); // explicit type argument
const count = identity(3);            // inferred type argument
```

The type arguments in the source incur no runtime cost; the instantiations Clang produces from the emitted template are real code with real costs, including calls, allocations, and reference operations in the body. Successful compilation is not evidence that a generic path is efficient.

## Consequences for commands

- `cp3c check` provides the type-level result: arguments, constraints, and inference problems are reported here, with `CP3xxxx` codes referencing the relevant spans.
- `cp3c build` / `cp3c run` produce the generated template text under `.cp3/build/`, from which Clang instantiates the concrete uses. If a generic path behaves unexpectedly, the evidence is in that generated C++: compile or run with `--show-runtime` and inspect the emitted template for the declaration in question.
- Generics do not alter the pipeline, the profiles, or the cache rules. A generic declaration is additional template output of step 4; its instantiations are produced by Clang at step 5, and the generated text participates in the ordinary content-keyed reuse of [Build cache and reuse](./11-build-cache/index.md).

## Location of the language rules

Syntax, inference, constraints, defaults, utility types, and which type-level forms exist or are rejected are **language** questions, answered in the language guide. That guide is the single source for those rules; repeating details here would risk divergence:

- [Generics](/language/05-generics/01-generics) — the full language lesson.
- [Collection generics (Map/Set)](/standard-library/12-collections) — the standard library's everyday generic types.

If a statement about generic *language* behaviour appears to conflict with this page, the language guide prevails; this page makes claims only about stages and inspection, above.

## Checklist

1. Type error concerning a generic call: run `cp3c check` and read the earliest diagnostic (see [Diagnostics and generated help](/cli-and-compiler/06-diagnostics)).
2. Unexpected performance in a generic hot path: inspect the emitted template in `.cp3/build/` (see [Generated C++ inspection](/cli-and-compiler/10-generated-cpp-inspection)); compare it with a concrete non-generic implementation before attributing the result to type arguments.
3. Missing or ambiguous type arguments: this is a language-rule question; consult the language lesson above rather than inferring rules from build behaviour.

## Related pages

- [Generics, in the language guide](/language/05-generics/01-generics)
- [Compiler design](./01-compiler-design.md)
- [Generating C++](./08-compilation-pipeline/04-generating-cpp.md) — the translation step at which templates are emitted
- [Optimization pipeline](./06-optimization-inventory/index.md) — the proofs applied during translation
- [CLI commands](/cli-and-compiler/01-cli-commands/)
