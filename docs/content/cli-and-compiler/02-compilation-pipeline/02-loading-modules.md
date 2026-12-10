---
title: "Step 2: Loading modules"
---
**Input:** the entry file's tree from step 1. **Output:** a **module graph** — every file the program needs, connected. **Inspected by:** `cp3c check` (missing imports fail here), and `cp3c dev`'s watcher (it watches exactly these files).

## Purpose

A program is rarely confined to one file. The entry file imports helper modules; helpers import libraries; libraries import further modules. Before type-checking, the compiler must assemble all modules into one graph and resolve name connections.

The module graph may be represented as nodes and edges: each file is a node, and each `import` is an edge. CP3 builds the graph by starting at the entry file and following imports until no new module appears.

## Modules gathered

- **Project files**, reached by relative imports, each compiled as a module unit.
- **Installed packages**, located under `.cp3/packages/<name>/` (or at linked locations recorded in `.cp3/lock.json`). Each package `package.json` `main` and `typeSystem` apply to that package; one type mode applies per package, as described in the [overview](./index.md).
- **Standard modules** (`std/...`), resolved by the compiler itself.
- **Native bindings** named by `import native "id" as alias`, loaded from `.cp3/native/<id>/` (see [Native interop](../07-native-interop.md)).
- **Prelude files** injected automatically by the compiler, which declare the built-in names available to every program.
- **Worker units**, files or inline blocks spawned as separate workers, loaded in their own module graphs.

The **project root** is the nearest directory containing `package.json`, searching upward from the entry file. (Bare commands with no file argument are the exception: they look only in the current directory — see [Run, build, and warm](../01-cli-commands/01-run-build-and-warm.md).)

## Failure modes

- An import names a file or package that does not exist.
- A package manifest is invalid, or its `typeSystem` value is one of the removed spellings (`"cpp"`, `"rust"`, or a retained `strictNumericCasts` field): project load fails with a hard error before checking begins.
- Circular imports are **not** an automatic error. CP3 handles many cycles automatically. Only cycles that cannot be made safe are reported (expose them with `cp3c check --report`; see [Check](../01-cli-commands/02-check.md)).

## Inspection

- The `.cp3/packages/` folder shows installed packages; `.cp3/lock.json` records the origin of each package (full details in [Project settings and build cache](../09-project-settings-and-cache/index.md)).
- `cp3c dev` watches precisely the files in the graph. If a save does *not* trigger a rebuild, the file is probably not in the graph.
- Missing-import diagnostics name the importing file and span.

## Effect of the graph on later stages

Steps 4 and 5 compile each module separately in incremental builds, keyed by an **interface hash**, a fingerprint of everything other modules can observe about a unit. A body-only edit (same interface) recompiles only that unit; an interface edit invalidates its dependents. Consequently, a one-line edit can cause extensive rebuilding when a signature, rather than a body, changes.
