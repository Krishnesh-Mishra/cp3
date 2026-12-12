---
title: Compiler design
---
CP3 is always built the same way: **your `.cp3` source is translated to C++23, and that C++ is handed to Clang.** There is no intermediate representation, no bytecode, no interpreter, and no second backend. This page walks the whole path: from the project folder on disk, through the frontend, code generation, and the native build, to the executable that lands in `.cp3/out`.

This chapter is the summary map of that path. The stage-by-stage account, with the point at which each command stops and the form in which each failure appears, is given in [Compilation pipeline](./08-compilation-pipeline/index.md). The storage layout and reuse mechanics summarized under Stage 1 and Incremental builds are given in full in [Build cache and reuse](./11-build-cache/index.md).

## Overview

```text
main.cp3 ──► module graph ──► semantic analysis ──► C++23 text ──► clang++ ──► .cp3/out/main[.exe]
```

Every stage is mandatory. A failure in an earlier stage prevents later stages from running: a syntax or type error never reaches Clang, and Clang is never asked to compile invalid CP3 semantics. The generated C++ is an implementation artifact; it may be inspected, but it is not the language specification.

## Stage 1 — project discovery and the `.cp3` folder

Commands find the project root by walking up from the entry file to the nearest `package.json` (`src/cli/src/pkg/cache/cache.cpp` `findProjectRoot`). The first `cp3c build` (or `run`) creates a `.cp3` directory at that root. `cp3c init` itself only scaffolds `package.json` and `src/index.cp3` — `.cp3/` appears on the first build.

What lives in `.cp3/`:

| Entry | Holds |
| --- | --- |
| `.cp3/build/` | Generated C++ only (D61): one `.cpp`/`.hpp` pair per unit (`src/index.cpp`), plus `cp3_program.hpp` for multi-unit builds, and PCH artifacts (Incremental profile only). |
| `.cp3/cache/` | Native object files mirroring the source tree (`src/index.o`), stock runtime objects under `_runtime/`, `build-manifest.txt` (the v3 incremental manifest), `incremental-program-cache` (per-unit fragment cache), the `<exe>.link-stamp`, and the link-arguments response file (`link-objects.rsp`) when it would exceed the command-line limit. |
| `.cp3/out/` | The linked executable (`<entry-stem>` or `<entry-stem>.exe`), or a `.cp3pak` for package projects. |
| `.cp3/packages/<name>/` | Installed CP3 packages (unpacked from `.cp3pak` archives). |
| `.cp3/native/<id>/` | Native SDK bindings installed by `cp3c native-install` (`native.json` + a generated `.cp3` surface + the copied libraries). |
| `.cp3/link/<name>/` | Extracted `.cp3pak` link caches for artifact links (directory links are used in place). |
| `.cp3/lock.json` | Package lockfile with content hashes. |
| `.cp3/pgo/default.profdata` | The auto-detected PGO profile used by release builds when present. |

`cp3 clean` removes `.cp3/build`, `.cp3/cache`, and `.cp3/out`. `cp3 clean --all` additionally removes `.cp3/packages`, `.cp3/lock.json`, and `.cp3/native`. Link caches under `.cp3/link/` are removed only by `cp3c unlink`.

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

Three output shapes exist:

| Shape | When | Output |
| --- | --- | --- |
| Single-unit TU | No resolved local imports | One `.cpp`/`.hpp` for the whole program |
| Whole-program TU | Local-module graph, **Release**/**Debug** | One `.cpp`; a `cp3/compilation unit` becomes a `cp3_mod_<unit>` namespace; two-phase emission (all declarations, then all definitions) |
| Plural per-module TUs | Local-module graph, **Incremental** | One shared header `cp3_program.hpp` plus one TU per unit, compiled and cached independently; unchanged units are reused |

Programs with workers emit extra TUs for the worker entries. The generator's consumer is the toolchain driver: it writes `.cpp` files and invokes Clang. The package packer produces no C++ — a `.cp3pak` carries the package's `.cp3` sources (see [Packages and .cp3pak](/package-management/00-overview)).

## Stage 4 — native compilation: C++23 to machine code

Generated C++ and the runtime translation units selected for *this* program (via markers in the generated text, plus the runtime sources themselves) are compiled with a single, direct `clang++` invocation per translation unit (`build.cpp`, `compileArgs` in `toolchain.cpp`):

```text
clang++ --target=x86_64-w64-windows-gnu --sysroot=<mingw> \
    -std=c++23 -c .cp3/build/src/index.cpp -o .cp3/cache/src/index.o \
    -I<runtime/include> -I<common/include> -I<std-family/include>... [opt flags]
```

Key properties:

- **Clang is the only compiler.** cp3c validates every candidate by compiling, linking, and running a one-line C++23 program before accepting it. Minimum version is Clang 16. On Windows, CP3 targets **MinGW-w64 GNU** (never the MSVC triple); the target is rewritten automatically, and a sysroot is located by probing.
- **Resolution order** for the toolchain choice: `--toolchain` flag → `CP3_TOOLCHAIN` env → the project's `package.json` `"toolchain"` object → the global config (`%APPDATA%\cp3\toolchain.conf` on Windows, `$XDG_CONFIG_HOME/cp3/toolchain.conf` elsewhere) → newest usable installed Clang. A pinned version that is no longer present causes the build to fail under `--strict-toolchain`; without that option, resolution falls back with a warning.
- **Compile fan-out** within a build is bounded by `std::thread::hardware_concurrency()`, overridable with `CP3C_BUILD_PARALLEL=<n>`. The manifest is written by a single thread after the pool drains.
- **Shared build slots** cap simultaneous native compiles, precompiled-header builds and links across CP3 processes. The default is the smaller of eight and the available logical CPUs. Set `CP3C_BUILD_SLOTS=<n>` consistently across your shells to adjust the shared cap, or set it to `0` to disable coordination. Frontend checks and user programs run independently of slots. CP3 uses named mutexes in the Windows session and file locks per user on Unix.
- **Profiles** differ in flags and in cache behavior:

| Profile | `-O` flags | Cache | PCH | Codegen |
| --- | --- | --- | --- | --- |
| Incremental (default for `run`) | `-O0` | Used | Yes | Plural per-module TUs |
| Debug (`--debug`) | `-O0 -g` | Used | No | Whole-program TU |
| Release (default for `build`) | `-O3 -flto -march=native -funroll-loops -fno-math-errno` (+ PGO when `.cp3/pgo/default.profdata` exists) | **Ignored — `.cp3/build` and `.cp3/cache` are wiped first** | No | Whole-program TU |

- **Linking** goes through the same `clang++` driver, with `-Wl,--gc-sections` (except Debug), `ld.lld` when present, `-static -lwinpthread` on Windows, and the vendored static libraries appended last (`-luSockets -luv -lssl ...` — see [Runtime libraries](./05-runtime-libraries.md)). The output is written to `.cp3/out/<stem>.exe.link-tmp` and atomically renamed, so a running dev child keeps its executable. The link is skipped entirely when nothing compiled and the **link stamp** (a hash of profile, headers, compiler identity, and every linked object + library archive) still matches.

## Incremental builds

Two reuse layers stack on top of each other:

1. **Object cache** (`.cp3/cache/build-manifest.txt`, format `cp3c-manifest-v3`): one line per translation unit — profile key, source identity, content hash (fnv1a64), include-tree fingerprint, compiler key (`clang|<version>|<path>|<target flags>`). A TU is reused only on an exact match of all four; any change to the include tree retires every object, by design (CP3 does not track per-file header dependencies yet).
2. **Fragment cache** (`cp3-incremental-cache/3`, Incremental profile only): each unit's generated text is keyed by its own source hash, the interface hashes of its dependencies, and a whole-program shape hash. A hit splices the cached fragments byte-identically — the unit's re-emission is skipped entirely, even before the C++ compiler is involved.

The PCH (Incremental only) precompiles the always-on headers; it is rebuilt only when its own stamp changes, and a PCH failure never fails the build — translation units are compiled without it.

A rebuild with no changes invokes neither Clang nor the linker. An edit to one file recompiles that unit, plus any unit whose interface hash changed, and relinks the program. The exact keys, stamps, and invalidation triggers for each layer are given in [How reuse decides](./11-build-cache/03-how-reuse-decides.md).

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
| Bundled Clang | Full distributions supply a pinned compiler and native dependencies for supported targets. See [Build profiles](/cli-and-compiler/11-build-profiles-and-pgo) for the profile and toolchain choices. |
| Release link and profile optimizations | Release requests LTO, native ISA selection, and `-fno-plt` on Linux. Non-debug builds place functions and data in separate sections so the linker can discard unreachable sections. Instrumented PGO supports profile collection and use. Source-level module evaluation still follows import order. |
| Native checked arithmetic | Add, subtract, and multiply use the compiler's overflow intrinsics on Clang and GCC, including signed and unsigned 64-bit multiplication. Division and remainder retain their explicit traps or defined edge-case results. |
| Concrete generic instantiation | Codegen emits C++ function, class, and member templates for supported CP3 generics. The native backend instantiates them at the concrete call-site types without a generic value box. |
| Native array iteration | A `for...of` over an ordinary CP3 array lowers to a range-for over its contiguous element storage. The loop keeps an owning handle alive for temporary arrays. String iteration uses the separate code-point path. |
| Direct calls to non-overridden methods | Codegen's whole-program override scan marks methods that need C++ virtual dispatch. Ordinary non-overridden class methods are emitted without `virtual`. Interface representations and calls that can reach overrides retain their own dispatch paths. |
| Exact `number` fast paths | Eligible pure functions use a guarded `int64_t` body and replay the ordinary double body when the arguments or an intermediate cannot be represented exactly. The entry-body analysis also recognizes bounded integral counters and certain multiply-and-remainder recurrences. It preserves Number boundary behavior, including negative zero. |
| Literal string-switch dispatch | A string switch with at least eight literal cases, four byte lengths, and at most four cases per length dispatches by byte length before comparing the matching bucket. The compiler compares that bucket in source order and keeps the original case bodies, fallthrough, and default. Named discriminants are borrowed during dispatch. Small switches and switches with dynamic or embedded-NUL cases retain ordered dispatch. |

Open work includes more comprehensive module invalidation, ThinLTO comparisons, and broader interprocedural proofs. [Compiler and toolchain candidates](https://github.com/Krishnesh-Mishra/cp3/blob/master/ROADMAP.md#candidate-optimization-backlog)

## Related pages

- [Compilation pipeline](./08-compilation-pipeline/index.md) — the stage-by-stage account and failure triage
- [Build cache and reuse](./11-build-cache/index.md) — the `.cp3` layout and reuse keys behind the incremental summary above
- [Native toolchains](/cli-and-compiler/05-native-toolchains) — toolchain resolution, pins, and the wizard
- [Project settings and cache](/cli-and-compiler/09-project-settings-and-cache/) — manifest fields and user-facing settings
- [Generated C++ inspection](/cli-and-compiler/10-generated-cpp-inspection) — reading the output this page produces
- [Ownership and garbage collection](./06-optimization-inventory/03-ownership-and-garbage-collection.md) — what the generated C++ says about your objects
