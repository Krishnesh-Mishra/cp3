---
title: "Step 2: Loading modules"
---
**Input:** the entry file's tree from step 1. **Output:** a **module graph** — every file the program needs, connected. **Inspected by:** [`cp3c check`](/cli-and-compiler/01-cli-commands/02-check) (missing imports fail here), and [`cp3c dev`](/cli-and-compiler/01-cli-commands/03-dev) watcher (it watches exactly these files). The graph is assembled by `loadModuleGraph` in `src/cli/src/toolchain/runtime/pipeline.cpp`.

## Purpose

A program is rarely confined to one file. The entry file imports helper modules; helpers import libraries; libraries import further modules. Before type-checking, the compiler must assemble all modules into one graph and resolve name connections.

The module graph may be represented as nodes and edges: each file is a node, and each `import` is an edge. CP3 builds the graph by starting at the entry file and following imports until no new module appears.

## Modules gathered

- **Project files**, reached by relative imports, each compiled as a module unit.
- **Installed packages**, located under `.cp3/packages/<name>/` (or at linked locations recorded in `.cp3/lock.json`). Each package `package.json` `main` and `typeSystem` apply to that package; one type mode applies per package, as described in the [overview](./index.md).
- **Standard modules** (`std/...`), resolved by the compiler itself.
- **Native bindings** named by `import native "id" as alias`, loaded from `.cp3/native/<id>/` (see [Native interop](/package-management/03-native-libraries/)).
- **Prelude files** injected automatically by the compiler, which declare the built-in names available to every program.
- **Worker units**, files or inline blocks spawned as separate workers, loaded in their own module graphs.

The **project root** is the nearest directory containing `package.json`, searching upward from the entry file; `findProjectRoot` in `src/cli/src/pkg/cache/cache.cpp` implements the search, and falls back to the entry directory when no `package.json` exists. (Bare commands with no file argument are the exception: they look only in the current directory — see [Run, build, and warm](/cli-and-compiler/01-cli-commands/01-run-build-and-warm).)

## Failure modes

- An import names a file or package that does not exist.
- A package manifest is invalid, or its `typeSystem` value is one of the removed spellings (`"cpp"`, `"rust"`, or a retained `strictNumericCasts` field): project load fails with a hard error before checking begins.
- Circular imports are **not** an automatic error. CP3 handles many cycles automatically. Only cycles that cannot be made safe are reported (expose them with `cp3c check --report`; see [Check](/cli-and-compiler/01-cli-commands/02-check)).

## Inspection

- The `.cp3/packages/` folder shows installed packages; `.cp3/lock.json` records the origin of each package (user-facing settings in [Project settings and cache](/cli-and-compiler/09-project-settings-and-cache/); storage layout in [The `.cp3` folder](../11-build-cache/02-the-dot-cp3-folder.md)).
- `cp3c dev` watches precisely the files in the graph. If a save does *not* trigger a rebuild, the file is probably not in the graph.
- Missing-import diagnostics name the importing file and span.

## Effect of the graph on later stages

Two distinct reuse layers key on the graph in incremental builds. At step 4, the fragment cache keys each unit by its source hash, by the joined **interface hashes** of its resolved local and package dependencies — a fingerprint of everything other modules can observe about a unit — by a whole-program shape hash, and by a compiler, profile, and semantics-epoch configuration hash. At step 5, the object manifest keys a per-module user translation unit by its generated content and by the shared program header content joined with the include-tree fingerprint. A body-only edit therefore regenerates and recompiles only that unit: the shared header is unchanged, so dependent fragments and objects are reused. An interface edit changes the dependency interface hashes and the shared header, and invalidates its dependents at both layers. Consequently, a one-line edit can cause extensive rebuilding when a signature, rather than a body, changes. The full keys are given in [How reuse decides](../11-build-cache/03-how-reuse-decides.md).
