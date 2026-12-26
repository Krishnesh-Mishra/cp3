---
title: "The .cp3 directory"
---

The project root contains `package.json` and, for a resolved project, `lock.json`. Paths under `.cp3/` serve three distinct purposes. Some are build products, some are local development state and some are inputs that must accompany the source.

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
