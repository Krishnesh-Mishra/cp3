---
title: "Step 4: Generating C++"
---
**Input:** the checked module graph. **Output:** C++ source files under `.cp3/build/`. **Inspected by:** the user; this is the first output that may be opened and read ([Generated C++ inspection](../10-generated-cpp-inspection.md)).

## Translation

CP3 does not execute the program inside the compiler. It **translates** the program: every module becomes C++ source code (C++23, the standard dialect supplied to the native compiler), plus a small shared header in incremental builds (`cp3_program.hpp`) that contains the definitions common to all modules. Program logic, runtime helpers, and standard-library components are expressed in C++.

Steps 1–3 validate the source. This step translates the validated source into C++. Step 5 has not yet processed the result, which is why a translation defect appears as a C++ error even though the CP3 source passed validation.

## File layout

- **Incremental builds** (the `run`/`dev` default) generate one C++ translation unit (**TU** — one source file plus everything it includes) per module, sharing a precompiled header for speed. Editing one module regenerates mainly that module's TU; the cache then decides what Clang must redo (see [Compiling and linking](./05-compiling-and-linking.md)).
- **Release builds** compile the whole program as one unit-oriented build with link-time optimisation (see [Build profiles and PGO](../11-build-profiles-and-pgo.md)).

Worker modules spawned by the program become additional generated translation units, compiled alongside the entry module.

## Package projects

For a `"type": "package"` project, `cp3c build` does not generate shippable C++ at all. It validates the mandatory `export default`, collects the entry's reachable `.cp3` sources, and packs them with `package.json` into `.cp3/out/<name>.cp3pak`. Consumers compile those sources themselves. Details: [Packages and .cp3pak](../12-packages.md).

## Failure modes

- A **code-generation diagnostic** (still a `CP3xxxx` code, with the CP3 span): `check` surfaces these too, via its internal rehearsal, so most appear before any file is written.
- A construct with no valid C++ spelling constitutes a compiler defect. The files under `.cp3/build/` are the evidence; preserve them with the CP3 source when reporting.

## Inspection

- `.cp3/build/` holds the generated `.cpp`/`.hpp` files for the project modules (and, in incremental builds, installed package modules).
- `--show-runtime` (alias `--show`) additionally mirrors the runtime sources used by this build into `.cp3/build/_runtime/`, as a read-only copy created once and never compiled from. See [Generated C++ inspection](../10-generated-cpp-inspection.md) for interpretation guidance.

Editing files in `.cp3/build/` has no effect. The next build regenerates them. Correct the `.cp3` source, or report the compiler defect with both sources attached.

## Generics as concrete C++

A generic function or class is checked once, generically, at step 3. At this step each *use* with concrete type arguments (inferred or written) is emitted as concrete C++ forms for those arguments. That is why "generics are free" is false in both directions: the type arguments in the source cost nothing, but the emitted instantiations are real code. Inspect them in `.cp3/build/` when a generic path behaves unexpectedly. The build-time view is given in [Generics and the build](../04-generics.md); the language rules are defined in the language guide.
