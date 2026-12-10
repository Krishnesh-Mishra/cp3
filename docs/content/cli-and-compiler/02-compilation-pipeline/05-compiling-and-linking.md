---
title: "Step 5: Compiling and linking"
---
**Input:** generated C++ files. **Output:** machine-code objects joined into one executable in `.cp3/out/`. **Inspected by:** `--verbose` (it prints the exact commands), and the object cache under `.cp3/cache/`.

## Compilation and linking

**Compiling** translates one C++ file into an **object file**, machine code for that file alone, with external references unresolved. One object file is produced per translation unit.

**Linking** joins all objects, plus libraries, into one executable and resolves external references by matching names to definitions. An unresolved reference produces the link error `undefined symbol`.

CP3 never uses CMake for the generated program. It invokes the C++ compiler (Clang) directly, one compile command per translation unit followed by one link command. `--verbose` therefore prints every command verbatim.

## Cache-controlled recompilation

In incremental builds, each compile step is keyed by the generated content, the build profile and its flags, the selected compiler identity (program, version, target flags, language standard), and interface fingerprints. Unchanged inputs reuse the cached object in `.cp3/cache/`; changed inputs recompile. A link stamp omits relinking when no linked input has changed. Full rules are given in [How the cache decides](../09-project-settings-and-cache/03-how-reuse-decides.md) and [Build profiles and PGO](../11-build-profiles-and-pgo.md).

In release builds the cache is cleared first and all inputs recompile with optimization flags.

Step 5 is also where native libraries are incorporated: include paths, `-L` search directories, and `-l` archives from native bindings are appended to compile and link commands, with libraries last so that archive resolution order is correct.

## Failure modes

| Clue | Job | First move |
| --- | --- | --- |
| C++ diagnostic naming a generated `.cpp` | Compile | Preserve the command (`--verbose`), the file, the first error; suspect a codegen bug or incompatible toolchain; report with CP3 source. |
| `undefined symbol`, missing library | Link | Check the toolchain choice, library paths and order, target architecture. |
| "PGO profile not found" | Compile setup | `--pgo` named a missing `.profdata`; fix the path (it is resolved to an absolute path and existence-checked before compiling). |

A successful `cp3c check` result provides no information about this stage. That separation is expected.

## Inspection

- `--verbose` prints the toolchain choice and each step; on failure, retain the full command lines.
- `.cp3/cache/` holds objects mirroring the source tree, stock runtime objects under `_runtime/`, the build manifest, and the link stamp.
- Generated sources remain in `.cp3/build/` for reading (see [Generated C++ inspection](../10-generated-cpp-inspection.md)).

## Precompiled headers and response files

Incremental builds precompile the always-included headers into one **PCH** (precompiled header), keyed by compiler identity, profile, a fingerprint of the entire runtime include tree, and native-backend flags; any change invalidates it. Very large programs can exceed the operating system command-line length limit (32,767 characters on Windows), so the linker command then passes its object list through a response file (`@link-objects.rsp`, with forward-slash paths) stored in the cache. Neither mechanism is visible in normal use; both are described so that their artifacts in `.cp3/` are understood.
