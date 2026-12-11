---
title: "Step 5: Compiling and linking"
---
**Input:** generated C++ files. **Output:** machine-code objects joined into one executable in `.cp3/out/`. **Inspected by:** `--verbose` (it prints the exact commands), and the object cache under `.cp3/cache/`.

## Compilation and linking

**Compiling** translates one C++ file into an **object file**, machine code for that file alone, with external references unresolved. One object file is produced per translation unit.

**Linking** joins all objects, plus libraries, into one executable and resolves external references by matching names to definitions. An unresolved reference produces the link error `undefined symbol`.

CP3 never uses CMake for the generated program. It invokes the C++ compiler (Clang) directly, one compile command per translation unit followed by one link command. `--verbose` therefore prints every command verbatim.

## Cache-controlled recompilation

In incremental builds, each compile step is decided by an exact match of the manifest entry in `.cp3/cache/build-manifest.txt`: the generated content hash, the profile key (profile name plus every optimization switch), the compiler key (Clang program, parsed version, target flags, and language standard `c++23`), and the header fingerprint for that translation unit — the whole include-tree fingerprint, or, for a per-module user unit, the shared program header content hash joined with that fingerprint. The object file must also exist and match the object family the toolchain produces. Unchanged inputs reuse the cached object in `.cp3/cache/`; changed inputs recompile that unit alone, except that an include-tree change retires every entry because per-header dependencies are not tracked. A link stamp omits relinking only when nothing compiled, the executable exists, and the stamp still matches. Full rules are given in [How reuse decides](../11-build-cache/03-how-reuse-decides.md) and [Build profiles and PGO](/cli-and-compiler/11-build-profiles-and-pgo).

In release builds `.cp3/build/` and `.cp3/cache/` are removed first and all inputs recompile with optimization flags; the driver sets a forced rebuild for the whole program.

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
- `.cp3/cache/` holds objects mirroring the source tree, stock runtime objects under `_runtime/`, the build manifest, the fragment cache, and the link stamp.
- Generated sources remain in `.cp3/build/` for reading (see [Generated C++ inspection](/cli-and-compiler/10-generated-cpp-inspection)).

## Precompiled headers and response files

Incremental builds precompile the always-included headers into one **PCH** (precompiled header), keyed by compiler identity, profile, a fingerprint of the base include roots (the always-available standard families plus the runtime, common, and language trees), the prefix content, and the native compile flags; any change invalidates it, and a PCH failure never fails the build. Very large programs can exceed the operating system command-line length limit (32,767 characters on Windows), so when the computed link command length exceeds 30,000 characters the linker command passes its object list through a response file (`@link-objects.rsp`, with forward-slash paths) stored in `.cp3/cache/`. Neither mechanism is visible in normal use; both are described so that their artifacts in `.cp3/` are understood. The command construction resides in `compileArgs` and `linkArgs` in `src/cli/src/toolchain/toolchain/toolchain.cpp`, and the reuse decision in `inspectTU` and `linkProgram` in `src/cli/src/commands/build/build.cpp`.
