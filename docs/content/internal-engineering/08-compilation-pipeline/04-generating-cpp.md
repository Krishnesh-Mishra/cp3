---
title: "Step 4: Generating C++"
---
**Input:** the checked module graph. **Output:** C++ source files under `.cp3/build/`. **Inspected by:** the user; this is the first output that may be opened and read ([Generated C++ inspection](/cli-and-compiler/10-generated-cpp-inspection)). The translation is performed by `src/codegen` (`cp3_codegen`); per unit, `Generator::runUnit` in `src/codegen/src/code_generator.cpp` runs the pre-passes, the emission walk, and assembly.

## Translation

CP3 does not execute the program inside the compiler. It **translates** the program: every module becomes C++ source code (C++23, the standard dialect supplied to the native compiler), plus a small shared header in incremental builds (`cp3_program.hpp`) that contains the definitions common to all modules. Program logic, runtime helpers, and standard-library components are expressed in C++.

Steps 1–3 validate the source. This step translates the validated source into C++. Step 5 has not yet processed the result, which is why a translation defect appears as a C++ error even though the CP3 source passed validation.

## File layout

- **Incremental builds** (the `run`/`dev` default) generate one C++ translation unit (**TU** — one source file plus everything it includes) per module, sharing a precompiled header for speed. Editing one module regenerates mainly that module's TU; the cache then decides what Clang must redo (see [Compiling and linking](./05-compiling-and-linking.md)).
- **Release builds** compile the whole program as one unit-oriented build with link-time optimisation (see [Build profiles and PGO](/cli-and-compiler/11-build-profiles-and-pgo)).

Worker modules spawned by the program become additional generated translation units, compiled alongside the entry module.

## Package projects

For a `"type": "package"` project, `cp3c build` does not generate shippable C++ at all. It validates the mandatory `export default`, collects the entry's reachable `.cp3` sources, and packs them with `package.json` into `.cp3/out/<name>.cp3pak`. Consumers compile those sources themselves. Details: [Packages and .cp3pak](/package-management/00-overview).

## Failure modes

- A **code-generation diagnostic** (still a `CP3xxxx` code, with the CP3 span): `check` surfaces these too, via its internal rehearsal, so most appear before any file is written.
- A construct with no valid C++ spelling constitutes a compiler defect. The files under `.cp3/build/` are the evidence; preserve them with the CP3 source when reporting.

## Inspection

- `.cp3/build/` holds the generated `.cpp`/`.hpp` files for the project modules (and, in incremental builds, installed package modules).
- `--show-runtime` (alias `--show`) additionally mirrors the runtime sources used by this build into `.cp3/build/_runtime/`, as a read-only copy created once and never compiled from; the objects compiled from those sources live under `.cp3/cache/_runtime/`. See [Generated C++ inspection](/cli-and-compiler/10-generated-cpp-inspection) for interpretation guidance and [The `.cp3` folder](../11-build-cache/02-the-dot-cp3-folder.md) for the storage distinction.

Editing files in `.cp3/build/` has no effect. The next build regenerates them. Correct the `.cp3` source, or report the compiler defect with both sources attached.

## Generics as C++ templates

A generic function or class is checked once, generically, at step 3. At this step the declaration is emitted as a C++ template — a function template, a class template, or a member template, as the declaration requires. Explicit type arguments become the template argument list at the call site; inferred type arguments rely on C++ deduction. Clang instantiates the template at each concrete use during step 5. That is why "generics are free" is false in both directions: the type arguments in the source cost nothing, but the instantiations Clang produces are real code. Inspect the emitted template in `.cp3/build/` when a generic path behaves unexpectedly. The build-time view is given in [Generics and the build](../10-generics-and-the-build.md); the language rules are defined in [Generics](/language/05-generics/01-generics).
