---
title: "The .cp3 directory"
---

The project root contains `package.json` and, for a resolved project, `lock.json`. Paths under `.cp3/` serve three distinct purposes. Some are build products, some are local development state and some are inputs that must accompany the source.

## Directory tree

The compiler starts at the entry file's directory and looks upward for the nearest `package.json`. If it finds none, it uses the entry file's directory. For example, building `src/index.cp3` in a project with a library and a worker can produce the following layout. The tree combines optional paths from different commands and profiles.

```text
application/
├── package.json
├── lock.json                         resolved project dependencies
├── src/
│   ├── index.cp3
│   ├── lib/state.cp3
│   └── workers/index.cp3
├── native/                           editable native projects
└── .cp3/
    ├── build/
    │   ├── cp3_program.hpp           declarations shared by generated units
    │   ├── src/
    │   │   ├── index.cpp
    │   │   ├── index.hpp
    │   │   ├── lib/state.cpp
    │   │   └── workers/index.cpp
    │   ├── _packages/                generated C++ for imported packages
    │   ├── _runtime/                 inspection copy with --show-runtime
    │   ├── _cp3_pch_prefix.hpp
    │   ├── _cp3_pch.pch
    │   └── _cp3_pch.stamp
    ├── cache/
    │   ├── src/
    │   │   ├── index.o
    │   │   ├── lib/state.o
    │   │   └── workers/index.o
    │   ├── _packages/                object files for imported packages
    │   ├── _runtime/                 compiled runtime objects
    │   ├── packages/                 downloaded release archives
    │   ├── native/                   native build cache
    │   ├── incremental-program-cache
    │   ├── build-manifest.txt
    │   └── index.exe.link-stamp
    ├── out/
    │   └── index.exe                 index on Linux and macOS
    ├── packages/
    │   ├── reference/                restored release snapshots
    │   └── embedded/                 embedded dependency snapshots
    ├── native/                       installed native SDK snapshots
    ├── link/                         local development workspaces
    ├── lock.json                     local link records
    ├── tmp/                          installation transactions
    └── pgo/                          profiling data
```

### Why two builds can look different

The generated units and their objects follow the application's source paths. Package modules have a separate output directory. For example, an installed `.cp3/packages/reference/G-123/kit/1.0.0/src/client.cp3` produces the following files.

```text
.cp3/build/_packages/reference/G-123/kit/1.0.0/src/client.cpp
.cp3/cache/_packages/reference/G-123/kit/1.0.0/src/client.o
```

The output keeps each package's identity, version and source tree. A dependency embedded by another package has its own `_packages/` under the owning package's output. Linked archives appear under `_packages/link/`. If application modules already use a top-level `_packages/`, the compiler adds a leading underscore to the generated package directory until the name is free. Installed packages and their native SDKs keep their original locations.

An install can create package directories before any build has run. Incremental builds can add the three `_cp3_pch` files and, for eligible module graphs, the fragment cache. A release build recreates `build/` and `cache/`, including the removal of cached downloads. Run `cp3c build src/index.cp3 --show-runtime` to include the runtime source mirror. Runtime objects live under `cache/_runtime/` even when the mirror is absent. The mirror includes runtime and standard library sources and their vendored headers. Imported native SDKs stay with their owners. After a compiler upgrade, run `cp3c clean` from the project root to clear older generated layouts before rebuilding.

Use the **root** `lock.json` to inspect dependencies. Under `root.dependencies`, the import name maps to a path relative to `.cp3/packages/`. An older checkout can still have a version-1 `.cp3/lock.json` and old package folders. The current installer uses the root graph when present and still reads local links. See [Lockfile and restoration](/package-management/01-using-packages/06-lockfile-and-restore/) before removing any project inputs.

## Build products

`makeBuildLayout` in `src/cli/src/pkg/cache/cache.cpp` derives the build paths from the entry file and project root.

| Directory | Contents |
| --- | --- |
| `.cp3/build/` | Generated C++ units, shared program headers, precompiled headers and the optional runtime inspection copy. |
| `.cp3/cache/` | Object files, runtime objects, fragment and build manifests, link stamps, response files and downloaded package archives. |
| `.cp3/out/` | Linked application and copied runtime libraries, or a package archive. |
| `.cp3/pgo/` | Instrumentation data and the optional merged `default.profdata` profile. |

The [reuse decision](./03-how-reuse-decides.md) compares the current inputs with earlier build records. Copy a release artifact out of `.cp3/out/` before cleaning the project.

## Package and binding state

| Location | Role |
| --- | --- |
| `.cp3/packages/embedded/` | The actual files of local and embedded dependencies. Another checkout can need these files to restore the project. |
| `.cp3/packages/reference/` | Instances restored from identified release artifacts. |
| `.cp3/native/<id>/` | Generated interface and validated SDK targets for this owner. Editable source projects live in `native/<id>/` at the project root. |
| `.cp3/lock.json` and `.cp3/link/` | Local link records and extracted archive workspaces. Remove individual links with `cp3 unlink`. |
| `.cp3/tmp/` | Staged updates and recovery state. Package changes can require this state after an interruption. |

The root lock and the [tracked snapshots](/package-management/01-using-packages/06-lockfile-and-restore/#git-tracking) together identify the project inputs. Deleting the entire directory can destroy those inputs.

## Cleaning levels

`cmdClean` in `src/cli/src/commands/build/clean.cpp` uses the current directory. It does not walk up to the nearest manifest.

1. `cp3 clean` removes `build/`, `cache/` and `out/` under `.cp3/`.
2. With `--all` and a root `lock.json`, it also removes `.cp3/packages/reference/`. Run `cp3 install` to restore those references. The embedded store and native snapshots remain available.
3. With `--all` and no root lock, the command also removes `.cp3/packages/`, `.cp3/native/` and `.cp3/lock.json`. Check for local files before using that form.

Neither level removes the editable `native/` projects or the root manifest. The `pgo/` directory survives a clean, so an existing profile can still affect the next release build.
