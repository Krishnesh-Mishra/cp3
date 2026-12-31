---
title: Compiler design
---
For an application, CP3 translates checked source into C++23, compiles the generated units and links a native executable. For a package, CP3 collects verified source and assets in a portable archive.

This chapter is the summary map of that path. The stage-by-stage account, with the point at which each command stops and the form in which each failure appears, is given in [Compilation pipeline](./08-compilation-pipeline/index.md). The storage layout and reuse mechanics summarized under Stage 1 and Incremental builds are given in full in [Build cache and reuse](./11-build-cache/index.md).

## Overview

```text
main.cp3 ──► module graph ──► semantic analysis ──► C++23 text ──► clang++ ──► .cp3/out/main[.exe]
```

A source diagnostic prevents generation of the affected application. Native source projects can run their own preparation step before CP3 checks the entry module.

## Stage 1 — project discovery and the `.cp3` folder

Commands find the project root by walking up from the entry file to the nearest `package.json` (`src/cli/src/pkg/cache/cache.cpp` `findProjectRoot`). `cp3c init` writes the manifest, the source entry and Git ignore rules. Dependency installation and native project preparation can populate `.cp3/` before the first application build.

What lives in `.cp3/`:

| Entry | Holds |
| --- | --- |
| `.cp3/build/` | Generated C++ only (D61): one `.cpp`/`.hpp` pair per unit (`src/index.cpp`), plus `cp3_program.hpp` for multi-unit builds, and PCH artifacts (Incremental profile only). |
| `.cp3/cache/` | Native object files mirroring the source tree (`src/index.o`), stock runtime objects under `_runtime/`, `build-manifest.txt` (the v3 incremental manifest), `incremental-program-cache` (per-unit fragment cache), the `<exe>.link-stamp`, and the link-arguments response file (`link-objects.rsp`) when it would exceed the command-line limit. |
| `.cp3/out/` | The linked executable (`<entry-stem>` or `<entry-stem>.exe`), or a `.cp3pak` for package projects. |
| `.cp3/packages/` | Embedded snapshots and restored references, indexed by package keys in the root `lock.json`. |
| `.cp3/native/<id>/` | Native SDK bindings installed by `cp3c native-install` (`native.json` + a generated `.cp3` surface + the copied libraries). |
| `.cp3/link/<name>/` | Extracted `.cp3pak` link caches for artifact links (directory links are used in place). |
| `.cp3/lock.json` | Local development link records. The project dependency graph is in `lock.json` at the project root. |
| `.cp3/pgo/default.profdata` | The auto-detected PGO profile used by release builds when present. |

`cp3 clean` removes build, cache and output directories. See [Cleaning levels](./11-build-cache/02-the-dot-cp3-folder.md#cleaning-levels) before clearing package state.

The generated translation units are never compiled from anywhere but `.cp3/build`. When you pass `--show-runtime`, the CLI copies the runtime headers and the runtime translation units selected for this program into `.cp3/build/_runtime/` — a **show-only mirror** for inspection (it is never fed back to the compiler, is created only once, and is wiped by `clean`).

## Stage 2 — module loading and semantic analysis

The CLI loads the entry point and walks the import graph (`loadModuleGraph`, `src/cli/src/toolchain/runtime/pipeline.cpp`). Standard modules resolve from the compiler's registry; local files and installed packages enter the same graph. A missing import is a front-end error — it never reaches the linker.

Then semantic analysis runs (`analyzeProgramGraph`): names are resolved, types are checked, and diagnostics carry stable codes and spans. Before any code is emitted, per-unit and entry semantic results are assembled into the inputs the generator consumes (`FrontendResult`: module graph, entry `SemaResult`, per-unit side tables).

`cp3 check` stops here: no C++ is written and the toolchain is never invoked.

## Stage 3 — code generation: CP3 becomes C++23

The code generator (`src/codegen`, the `cp3_codegen` static library) takes the checked AST and `SemaResult` and emits **C++23 source text**. There is deliberately no IR between the AST and the emitters (DECISION D1); analyses are whole-program passes over the checked tree, and emission walks it once.

The generator's pipeline per unit (`CodeGenerator::runUnit`, `src/codegen/src/code_generator.cpp`):

1. **Pre-passes** — captures analysis (closure cells), enum/collection/JSON-shape collection, array reference analysis, worker-site collection, model registry, then the **escape analysis** (`analyzeEscapeAllocations`) and the DataView-loop scan. All of these run *before* any C++ spelling is produced.
2. **Emission walk** — top-level statements emit into three sections: declarations, definitions, and `main`'s body. Two separate declaration sections exist for classes (forward declarations first), so emit order never depends on source order.
3. **Assembly** — `decls`, `defs`, and the main body are assembled into a `.cpp`/`.hpp` pair, with `#include` lines selected by a usage scan (`applyUsageIncludes`) — a program that never references math functions does not require `cp3/std/math.hpp`.

The CLI chooses the output layout from the application graph.

| Shape | When | Output |
| --- | --- | --- |
| Single-unit TU | Entry only, without imported program units or worker files | One `.cpp`/`.hpp` pair |
| Per-module TUs | Multi-module application, including worker graphs, in all three profiles | One shared header `cp3_program.hpp` and one `.cpp` per checked module, including the entry |

The driver mirrors the source tree. For example, `src/controllers/users.cp3` produces `.cp3/build/src/controllers/users.cpp` and `.cp3/cache/src/controllers/users.o`. Clang links the objects into one executable. The entry and workers share one checked graph. Each worker module binding has an `extern thread_local` declaration in the shared header and a definition in its owning module. Importers on the same thread see the same binding, while separate threads have independent state. The package packer still ships `.cp3` sources (see [Packages and .cp3pak](/package-management/00-overview)).

## Stage 4 — native compilation: C++23 to machine code

Generated C++ and the runtime translation units selected for *this* program (via markers in the generated text, plus the runtime sources themselves) are compiled with a single, direct `clang++` invocation per translation unit (`build.cpp`, `compileArgs` in `toolchain.cpp`):

```text
clang++ --target=x86_64-w64-windows-gnu --sysroot=<mingw> \
    -std=c++23 -c .cp3/build/src/index.cpp -o .cp3/cache/src/index.o \
    -I<runtime/include> -I<common/include> -I<std-family/include>... [opt flags]
```

Key properties:

- **Compiler identity.** The distribution supplies the native compiler, target flags and system libraries. The cache key incorporates the compiler version, path, language standard, target flags and bundled system library version.
- **Compile fan-out** within a build is bounded by `std::thread::hardware_concurrency()`, overridable with `CP3C_BUILD_PARALLEL=<n>`. The manifest is written by a single thread after the pool drains.
- **Shared build slots** cap simultaneous native compiles, precompiled-header builds and links across CP3 processes. The default is the smaller of eight and the available logical CPUs. Set `CP3C_BUILD_SLOTS=<n>` consistently across your shells to adjust the shared cap, or set it to `0` to disable coordination. Frontend checks and user programs run independently of slots. CP3 uses named mutexes in the Windows session and file locks per user on Unix.
- **Profiles** differ in flags and in cache behavior:

| Profile | `-O` flags | Cache | PCH | Codegen |
| --- | --- | --- | --- | --- |
| Incremental (default for `run`) | `-O0` | Used | Yes | Plural per-module TUs |
| Debug (`--debug`) | `-O0 -g` | Used | No | Per-module TUs with `#line` mappings |
| Release (default for `build`) | `-O3 -flto -march=native -funroll-loops -fno-math-errno` (+ PGO when `.cp3/pgo/default.profdata` exists) | **Ignored — `.cp3/build` and `.cp3/cache` are wiped first** | No | Per-module TUs |

- **Linking** goes through the same `clang++` driver, with `-Wl,--gc-sections` (except Debug), `ld.lld` when present, `-static -lwinpthread` on Windows, and the vendored static libraries appended last (`-luSockets -luv -lssl ...` — see [Runtime libraries](./05-runtime-libraries/index.md)). The output is written to `.cp3/out/<stem>.exe.link-tmp` and atomically renamed, so a running dev child keeps its executable. The link is skipped entirely when nothing compiled and the **link stamp** (a hash of profile, headers, compiler identity, and every linked object + library archive) still matches.

## Incremental builds

Two reuse layers stack on top of each other:

1. **Object cache** (`.cp3/cache/build-manifest.txt`, format `cp3c-manifest-v3`): one line per translation unit — profile key, source identity, content hash (fnv1a64), include-tree fingerprint, compiler key (`clang|<version>|<path>|<target flags>`). A TU is reused only on an exact match of all four; any change to the include tree retires every object, by design (CP3 does not track per-file header dependencies yet).
2. **Fragment cache** (`cp3-incremental-cache/3`, Incremental profile only): each unit's generated text is keyed by its own source hash, the interface hashes of its dependencies, and a whole-program shape hash. A hit splices the cached fragments byte-identically — the unit's re-emission is skipped entirely, even before the C++ compiler is involved.

The PCH (Incremental only) precompiles the always-on headers; it is rebuilt only when its own stamp changes, and a PCH failure never fails the build — translation units are compiled without it.

Worker graphs bypass the fragment cache and still reuse native objects. In an incremental build, an unchanged program can skip compilation and linking. A body edit that changes just one generated source recompiles its object and relinks. A change to `cp3_program.hpp` invalidates all application objects that include it. See [How reuse decides](./11-build-cache/03-how-reuse-decides.md).

Related commands:

- `cp3c run` — incremental build + execute.
- `cp3c warm` — the same full build, but never executes; fills the cache.
- `cp3c build` — release build, no cache reuse.
- `cp3c clean` — delete `.cp3/build`, `.cp3/cache`, `.cp3/out`.
- `--show-runtime` — mirror the generated C++ and the selected runtime TUs for inspection.

## Design exclusions

- **No CMake for user programs.** cp3c invokes the Clang driver directly; the repository CMake build is used only to build the compiler itself.
- **No IR or alternative backend.** An intermediate representation or alternative backend would have compromised the correctness properties established by the type checker.
- **No whole-program opaque recompilation in development builds.** The plural pipeline keeps the edit-rebuild-restart cycle local to the affected units; `--release` is the explicit opt-in to global optimization.

## Compiler performance work

| Implemented | What it saves and when it applies |
| --- | --- |
| Content-keyed object reuse | Incremental builds reuse unchanged module and runtime objects. A shared-header or toolchain fingerprint change invalidates the dependent objects. |
| Precompiled generated prologue | The incremental profile can reuse a precompiled header for standard and runtime headers. The portable path compiles the same prologue normally. |
| Parallel translation-unit compilation | Independent C++ compile jobs run concurrently within a build. Linking waits for the required objects. |
| Release link and profile optimizations | Release requests LTO, native ISA selection, and `-fno-plt` on Linux. Non-debug builds place functions and data in separate sections so the linker can discard unreachable sections. Instrumented PGO supports profile collection and use. Source-level module evaluation still follows import order. |
| Native checked arithmetic | Add, subtract, and multiply use the compiler's overflow intrinsics on Clang and GCC, including signed and unsigned 64-bit multiplication. Division and remainder retain their explicit traps or defined edge-case results. |
| Concrete generic instantiation | Codegen emits C++ function, class, and member templates for supported CP3 generics. The native backend instantiates them at the concrete call-site types without a generic value box. |
| Native array iteration | A `for...of` over an ordinary CP3 array lowers to a range-for over its contiguous element storage. The loop keeps an owning handle alive for temporary arrays. String iteration uses the separate code-point path. |
| Direct calls to non-overridden methods | Codegen's whole-program override scan marks methods that need C++ virtual dispatch. Ordinary non-overridden class methods are emitted without `virtual`. Interface representations and calls that can reach overrides retain their own dispatch paths. |
| Exact `f64` fast paths | Eligible pure functions use a guarded `int64_t` body and replay the ordinary double body when the arguments or an intermediate cannot be represented exactly. The entry-body analysis also recognizes bounded integral counters and certain multiply-and-remainder recurrences. It preserves Number boundary behavior, including negative zero. |
| Literal string-switch dispatch | A string switch with at least eight literal cases, four byte lengths, and at most four cases per length dispatches by byte length before comparing the matching bucket. The compiler compares that bucket in source order and keeps the original case bodies, fallthrough, and default. Named discriminants are borrowed during dispatch. Small switches and switches with dynamic or embedded-NUL cases retain ordered dispatch. |

Open work includes more comprehensive module invalidation, ThinLTO comparisons, and broader interprocedural proofs. [Compiler and toolchain candidates](https://github.com/Krishnesh-Mishra/cp3/blob/master/ROADMAP.md#candidate-optimization-backlog)

## Related pages

- [Compilation pipeline](./08-compilation-pipeline/index.md) — the stage-by-stage account and failure triage
- [Build cache and reuse](./11-build-cache/index.md) — the `.cp3` layout and reuse keys behind the incremental summary above
- [Package resolution](./13-package-resolution/index.md) covers instance keys, graph validation and SDK ownership.
- [Project settings and cache](/cli-and-compiler/09-project-settings-and-cache/) — manifest fields and user-facing settings
- [Generated C++ inspection](/cli-and-compiler/10-generated-cpp-inspection) — reading the output this page produces
- [Ownership and garbage collection](./06-optimization-inventory/03-ownership-and-garbage-collection.md) — what the generated C++ says about your objects
