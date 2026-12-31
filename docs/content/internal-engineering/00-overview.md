---
title: Internal Engineering
---
This section describes the implementation of CP3: how the compiler builds a program, how values are retained and released, and the composition of the runtime. It is intended for compiler contributors, performance investigators, and readers who require the exact form of the generated code.

The user guides describe the behavior of CP3. This section describes the reasons for that behavior and its implementation, with the implementation map (files in `src/`, decisions, and invariants) attached to every claim. When this text and the source disagree, the source prevails and a correction should be filed.

## Chapters

| # | Chapter | The question it answers |
| --- | --- | --- |
| 1 | [Compiler design](./01-compiler-design.md) | What happens between your `.cp3` file and a native executable? |
| 2 | [Runtime libraries](./05-runtime-libraries/index.md) | Which native libraries CP3 stands on, and why each one is there |
| 3 | [Optimization inventory](./06-optimization-inventory/index.md) | Which optimizations are implemented, under what proofs, and where are their limits and measurements recorded — escape analysis, async and promises, ownership, numeric fast paths, collections and text |
| 4 | [Compilation pipeline](./08-compilation-pipeline/index.md) | In what order do reading, module loading, type-checking, C++ generation, native compilation, and execution run, and where does a failure stop the sequence? |
| 5 | [Generics and the build](./10-generics-and-the-build.md) | How is a generic declaration checked once and emitted as a C++ template, and where is the resulting instantiation inspected? |
| 6 | [Build cache and reuse](./11-build-cache/index.md) | How is build output laid out under `.cp3`, and by what keys does reuse decide whether a fragment, an object, or a link can be repeated? |
| 7 | [Native bindings](./12-native-bindings/index.md) | How does CP3 discover SDKs, describe native declarations, and turn imports into linked calls? |
| 8 | [Package resolution](./13-package-resolution/index.md) | How are dependency versions, native projects and installed files associated with the importing package? |

## Chapter conventions

Every chapter follows three rules:

1. **Claims are anchored to the implementation.** File paths like `src/codegen/src/support/core/escape_analysis.cpp` name real sources. Behavior is verified against generated C++ (`--show-runtime`) and the test suite — not against intuition.
2. **Optimizations are never promises.** If the compiler cannot prove a fact, the ordinary, checked path is kept. "The compiler may do X" means "the compiler does X for the proven cases, and nothing else changes."
3. **Costs are named.** Allocation, atomic reference-count traffic, bounds checks, and container growth are separate costs. Fixing one does not fix another.

For exact command behavior, see the [CLI and compiler](/cli-and-compiler/00-overview) section; for language semantics, see the [language](/language/00-overview) section; for the standard library, see the [standard library](/standard-library/00-overview) section.
