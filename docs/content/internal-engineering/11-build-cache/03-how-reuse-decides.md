---
title: How reuse decides
---
Incremental builds reuse an artifact only on an exact match of every key component recorded for it. This page describes the three reuse layers, the precompiled-header stamp, and the invalidation triggers for each, so that an unexpected rebuild, or an unexpected absence of rebuilding, is explicable. Two of the key components are whole-tree fingerprints by design: a change to the runtime include tree retires every object, and a change to any class, interface, alias, or enum shape in the program retires every fragment. Those two triggers are the stated exceptions to per-unit reuse.

## The three reuse layers

| Layer | Artifact | File | Decision point |
| --- | --- | --- | --- |
| Fragment cache | Generated C++ fragments for one compilation unit | `.cp3/cache/incremental-program-cache` (`cp3-incremental-cache/3`) | Code generation (step 4), incremental profile with a local-module graph only |
| Object manifest | One compiled object per translation unit | `.cp3/cache/build-manifest.txt` (`cp3c-manifest-v3`) | Native compilation (step 5) |
| Link stamp | The linked executable | `.cp3/cache/<exe>.link-stamp` | Linking (step 5) |

A change can therefore stop at any layer: the fragment is reused and the unit emits no new text, the object is reused and Clang is not invoked for that unit, or the executable is reused and the linker is not invoked.

## Fragment cache key

The fragment cache is maintained by `prepareIncrementalReuse` in `src/cli/src/toolchain/runtime/incremental.cpp`, with the key structure declared in `src/cli/src/detail/toolchain/incremental.hpp`. Each record is keyed per unit by:

1. **Source hash** — the FNV-1a 64-bit hash of the unit's source bytes.
2. **Dependency interface fingerprint** — the joined interface hashes of the unit's resolved local and package dependencies, in declaration order. An interface hash is a fingerprint of everything other modules can observe about a dependency: its exported signatures and class shapes.
3. **Program shape hash** — the hash of every class, interface, alias, and enum canonical shape in the whole program. Any member addition, removal, rename, retype, or reorder in any unit retires every fragment, because vtable slot layout depends on the whole-program shapes.
4. **Configuration hash** — the compiler key joined with the profile name and the semantics epoch (see below).

A record that matches on all four components reproduces the unit byte-identically without re-emission: the stored globals, declarations, definitions, and module initializer are spliced into the generated text directly. A corrupt, partial, or torn cache file is a miss for every unit, never a stale hit; the file is rewritten atomically (temporary file plus rename) and pruned to the records that still match. A record written without a key is trusted only when it was stamped immediately after successful code generation in the same build.

### Semantics epoch

The configuration hash includes a semantics epoch, currently `13` (`kIncrementalSemanticsEpoch` in `src/cli/src/toolchain/runtime/incremental.cpp`). The epoch is incremented whenever a revision changes what semantic analysis accepts or how code generation spells a construct. Fragments cached under an older epoch are never reused, so the first build after a semantics-changing upgrade recompiles from source rather than risking stale fragments that the new checker would reject. The epoch guards the fragment layer only; the object manifest is protected by the generated-content hash, which changes whenever the emitted spelling changes.

## Object manifest key

The object decision is made by `inspectTU` in `src/cli/src/commands/build/build.cpp` against the entry recorded in `build-manifest.txt`. One line is stored per translation unit: profile key, source identity, content hash, header fingerprint, compiler key, generated `.cpp` path, and object path. A cached object is reused only when all of the following components match, the object file exists, and its leading bytes match the object family the toolchain produces (COFF, ELF, Mach-O, or wasm):

1. **Generated content hash** — the FNV-1a 64-bit hash of the generated `.cpp` text for that unit. Identical generated text with a matching fingerprint is reused; any text change recompiles that unit.
2. **Profile key** — the profile name plus every switch that can change the object code (`buildProfileKey` in the same file): optimization level, LTO on or off, native ISA on or off, loop unrolling, math-error handling, thin LTO, hidden visibility, symbolic functions, identical-code folding, target ISA, function multiversioning, sanitize mode, sample-profile path, PGO profile identity, and PGO-generation template. Changing a switch, such as `--no-lto`, retires the affected objects instead of reusing binaries built under different settings. The PGO profile identity is the profile path joined with its size and last-write timestamp, so retraining a profile in place retires the objects built under the previous contents.
3. **Compiler key** — `clang|<version>|<program path>|std:c++23|<target flags>`, with the bundled sysroot version hash appended when a bundled toolchain supplies one (`toolchainCacheKey` in `src/cli/src/toolchain/toolchain/toolchain.cpp`). A toolchain change, including a version change under a floating selection, retires every object.
4. **Header fingerprint** — for a per-module user unit, the shared program header content hash joined with the whole include-tree fingerprint; for every other unit, the whole include-tree fingerprint alone. The include-tree fingerprint is the FNV-1a hash of every regular file under the include roots, in sorted order (`headerFingerprintOf` in `src/cli/src/pkg/cache/cache.cpp`). Because the manifest does not track which headers a translation unit includes, any include-tree change retires every entry on its next build, by design. A body-only edit leaves the shared header unchanged, so dependent user units stay cached; an interface edit changes the shared header and retires its dependents.

Native-backend include roots and compile flags enter reuse through the include-tree fingerprint and the precompiled-header stamp below, so a binding change retires the objects and precompiled headers built for a different configuration.

## Link stamp

The link decision is made by `linkProgram` in `src/cli/src/commands/build/build.cpp`. The stamp material joins the profile key, the header fingerprint, the compiler key, each linked object's path and manifest content hash, the native link flags, the vendored archive stamps, and the full link command line. Linking is omitted only when nothing compiled in this build, the executable exists, and the stamp matches. The stamp is what prevents an executable from surviving a runtime-object rebuild performed for an earlier program that shared the build directory. When a link does run, it writes `.cp3/out/<exe>.link-tmp` and renames it into place, so a program still running under `cp3c dev` keeps its executable image.

## Precompiled-header stamp

The incremental profile precompiles the always-included headers into `.cp3/build/_cp3_pch.pch`. Its stamp joins the compiler key, the profile, a fingerprint of the base include roots (the always-available standard families plus the runtime, common, and language trees — not the full per-program include tree), the prefix content hash, and a fingerprint of the native compile flags. Any change rebuilds the precompiled header. A precompiled-header failure never fails the build: the translation units compile without it.

## No-change builds and `warm`

With no source edits, an incremental `run` performs **no native compilation and no link**: every fragment matches, every manifest entry matches, and the link stamp matches, so the existing executable launches. `cp3c warm` performs the same incremental build without executing the program, so the fragments, objects, precompiled header, and executable are produced and cached in advance; on an already warm cache it likewise reuses them and reports that the artifacts were built and cached.

## Release builds

A release build is always a clean rebuild. `buildWithToolchain` removes `.cp3/build/` and `.cp3/cache/` in full, sets a forced rebuild for the whole program, and compiles the whole-program translation unit with optimization flags; no reuse occurs and no stale object is retained. The `out/` directory, installed packages, native bindings, link caches, the lockfile, and PGO training data are not removed. That trade-off defines shipping builds (see [Build profiles and PGO](/cli-and-compiler/11-build-profiles-and-pgo)).

## Invalidation triggers

- **Source body edit** — the edited unit's source hash and generated content change; that unit re-emits and recompiles. Dependents are unaffected.
- **Interface edit** (signature or shape observable by another module) — the dependency interface hashes and the shared program header change; dependent fragments and objects re-emit and recompile.
- **Program shape edit** (any class, interface, alias, or enum member change anywhere) — every fragment is retired; objects whose generated text changes recompile.
- **Include-tree edit** — every object manifest entry is retired, and the precompiled header is rebuilt when a base-root header changes.
- **Toolchain or profile change** — the compiler key or profile key changes; every object is retired, and the link stamp no longer matches.
- **Semantics-changing compiler upgrade** — the epoch changes; every fragment is retired and the program re-emits from source.
- **Release profile** — `build/` and `cache/` are wiped unconditionally, regardless of keys.

## Troubleshooting reuse anomalies

This procedure is rarely required, and it is brief:

1. Run `cp3c clean` and rebuild. This is the normal reset procedure.
2. Run `cp3c clean --all` if *installed packages or bindings* are also suspect.
3. Record `cp3c toolchain current` and the profile with any defect report; a cache anomaly without those values cannot be diagnosed reliably.

Common pitfalls:

- **Comparing timings across profiles.** Incremental and release measurements concern different programs (different `-O` levels, LTO, and caching). Fix the profile first.
- **Editing files under `.cp3/` to correct staleness.** All contents there are regenerated or key-checked. Run `clean`; do not edit.
- **Expecting a release build to be incremental.** It clears by design. Release builds are slower on every invocation by contract; use `run` for the editing loop and `build` for the artifact.
- **Expecting per-header invalidation.** The include tree is fingerprinted as one unit. A single runtime header edit rebuilds every object; that breadth is the stated cost of not tracking per-file header dependencies.

## Related pages

- [The `.cp3/` folder](./02-the-dot-cp3-folder.md)
- [Build profiles and PGO](/cli-and-compiler/11-build-profiles-and-pgo)
- [Compiling and linking](../08-compilation-pipeline/05-compiling-and-linking.md)
- [Generated C++ inspection](/cli-and-compiler/10-generated-cpp-inspection)
- [Project settings and cache](/cli-and-compiler/09-project-settings-and-cache/)
