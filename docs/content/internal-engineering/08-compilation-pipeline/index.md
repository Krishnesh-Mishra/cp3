---
title: How a build flows
---
Compilation proceeds through sequential stages. The `.cp3` source enters as readable text and leaves as a runnable program, passing through one stage at a time. Each stage performs one operation, reads the output of the previous stage, and produces its own output. When a failure occurs, the diagnostic identifies the stage at which processing stopped.

This chapter gives the stage-by-stage account of the path summarized in [Compiler design](../01-compiler-design.md). That chapter states the design — translation to C++23 with no intermediate representation, the three output shapes, and the profile table — whereas this chapter states the sequence in which the stages run, the input and output of each stage, and the implementation that performs it. The account is required when a build fails in an unrecognized manner, and when the point at which a command stops must be stated exactly.

## Pipeline stages

```text
.cp3 source
   │
   ▼  1. Reading: words, then structure        (lexing, parsing)
   ▼  2. Loading: every imported file          (module graph)
   ▼  3. Checking: types and rules             (semantic analysis)
   ▼  4. Translating: C++ for each module       (code generation)
   ▼  5. Compiling + joining: objects, executable (Clang, link)
   ▼  6. Running: the program starts           (only for run/dev/test)
```

In summary: **read → gather → check → translate → build → run**. Every command in the [CLI commands](/cli-and-compiler/01-cli-commands/) chapter executes a prefix of this sequence, and the table records where each prefix ends:

| Command | Stops after | Reason |
| --- | --- | --- |
| `cp3c check` | Step 3 (plus an internal pass at step 4, without output files) | Correctness feedback, no files written. |
| `cp3c fmt` | Before step 1 (it lexes, then normalizes whitespace only; it never rewrites tokens) | Formatting must never change meaning. |
| `cp3c run` | Step 6 | Default command for the editing loop. |
| `cp3c build` | Step 5 | Produces a finished executable; nothing is launched. |
| `cp3c warm` | Step 5, all artifacts cached | Performs the build cost in advance, once. |
| `cp3c dev` | The complete sequence, repeated | Restart after every save. |
| `cp3c test` | Step 6, per test file | Each file is executed as a program. |

## One mode per package

Every package, including the project and each library it imports, compiles in **its own recorded type mode**, taken from that package `package.json`: `"typescript"` (the default) or `"native"`. There is no per-expression override. A library retains its mode regardless of the consumer, and values crossing a package boundary are converted by a fixed table (see [Native interop](/package-management/03-native-libraries/)).

## Build output locations

All build outputs are stored under `.cp3/` in the project root (the nearest directory containing `package.json`, searching upward from the entry file):

| Entry | Contents |
| --- | --- |
| `.cp3/build/` | Generated C++ for the program and installed packages. |
| `.cp3/cache/` | Compiled objects, the build manifest, the link stamp. |
| `.cp3/out/` | The linked executable, or a `.cp3pak` for package projects. |
| `.cp3/packages/`, `.cp3/native/`, `.cp3/link/` | Installed packages, native bindings, extracted link caches. |
| `.cp3/lock.json` | What was installed, from where, with content hashes. |
| `.cp3/pgo/` | The auto-detected profiling data for release builds. |

`cp3c clean` removes the first three directories; `cp3c clean --all` also removes packages, bindings, and the lockfile. The full storage layout, the creating and removing command for each entry, and the distinction between text in `build/` and objects in `cache/` are given in [The `.cp3` folder](../11-build-cache/02-the-dot-cp3-folder.md); user-facing settings are documented in [Project settings and cache](/cli-and-compiler/09-project-settings-and-cache/).

## Failure location by diagnostic

| Output clue | Stopped at | Meaning |
| --- | --- | --- |
| `CP3xxxx` code with a `.cp3` file and line | Steps 1–3 | CP3 rejected the source. Fix the code; nothing was built. |
| A `.cpp` file name with a C++ diagnostic | Step 5 (compile) | Generated or runtime C++ failed to compile — usually a compiler bug or an incompatible C++ toolchain. Report it with the CP3 source. |
| `undefined symbol` / missing library | Step 5 (link) | A native dependency is missing or the toolchain/target mismatches. Check [Native toolchains](/cli-and-compiler/05-native-toolchains). |
| Stack trace or thrown value after launch | Step 6 | The program built and ran; the failure is in the program itself. |

Two conclusions are significant: a successful `check` result proves steps 1–3 only. A C++ error at step 5 always originates from a CP3 construct; attach that CP3 source to any defect report, not only the generated file.

## Stage lessons

1. [Reading the source](./01-reading-the-source.md) — tokenization, then structure.
2. [Loading modules](./02-loading-modules.md) — assembly of every imported file into one graph.
3. [Type-checking](./03-type-checking.md) — the rules that source code must satisfy.
4. [Generating C++](./04-generating-cpp.md) — the translation available for inspection.
5. [Compiling and linking](./05-compiling-and-linking.md) — native compilation and linking.
6. [Running the program](./06-running-the-program.md) — launch, exit codes, and the dev loop.

## Related pages

- [Compiler design](../01-compiler-design.md) — the design summary of the same path
- [Optimization pipeline](../06-optimization-inventory/index.md) — the proofs applied during translation and the boundary with Clang optimization
- [Generics and the build](../10-generics-and-the-build.md) — the check-once and template-emission consequences at steps 3 and 4
- [Build cache and reuse](../11-build-cache/index.md) — the storage and reuse mechanics behind step 5
- [CLI commands](/cli-and-compiler/01-cli-commands/)
- [Diagnostics and generated help](/cli-and-compiler/06-diagnostics)
- [Generated C++ inspection](/cli-and-compiler/10-generated-cpp-inspection)
