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
├── native/
│   └── sensor/                       editable C project
│       ├── .gitignore
│       ├── native-project.json
│       ├── include/sensor.h
│       └── src/sensor.c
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
    │   ├── reference/
    │   │   └── G-1441407398/postgres/0.4.0/
    │   │       ├── cp3pak.json
    │   │       ├── src/
    │   │       └── .cp3/native/postgres/
    │   └── embedded/
    │       └── helper/1.0.0/
    │           ├── cp3pak.json
    │           └── src/index.cp3
    ├── native/
    │   └── sensor/                   installed SDK for this application
    │       ├── native.json
    │       ├── index.cp3
    │       ├── interface.json
    │       ├── include/
    │       └── targets/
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

## Native project from initialization to first run

Start in the directory where you want to create the application. For an existing application, go to the directory containing its `package.json` and run only the last command.

```sh
cp3c init sensor-app --yes
cd sensor-app
cp3c init-native --name sensor --language c --build-mode cp3 --bundle-source --no-watch --yes
```

### Files you edit

`init-native` adds `sensor` to the manifest's `native` list and records `native/sensor` in `lock.json` under `root.native.sensor.origin.path`. At this point the list of validated targets is empty.

```text
sensor-app/
├── .gitignore
├── package.json
├── lock.json
├── src/index.cp3
└── native/
    └── sensor/
        ├── .gitignore              ignores this binding's out/ directory
        ├── native-project.json     headers, build mode and target settings
        ├── include/sensor.h        public C declarations
        └── src/sensor.c            implementation
```

Each binding gets a sibling directory under `native/`. For example, choosing `--name sdk --language cpp` creates `native/sdk/include/sdk.h` and `native/sdk/src/sdk.cpp`. See [Initialize a native source project](/package-management/03-native-libraries/07-native-source-projects/01-initialize-a-project/) for the interactive choices.

### Files the first build adds

Replace `src/index.cp3` with this call to the generated starter function.

```ts
import console from "std/console";
import native "sensor" as sensor;

console.log(sensor.cp3_sensor_add(2, 3));
```

Run `cp3c run` from `sensor-app/`. The program prints `5`. The following excerpt shows the installed binding and executable for the Windows x64 GNU target. The target name, library filenames and numbered directories depend on the SDK and platform.

```text
sensor-app/.cp3/
├── native/sensor/
│   ├── native.json                 binding identity and validated targets
│   ├── index.cp3                   generated CP3 declarations
│   ├── interface.json              interface metadata
│   ├── include/0/sensor.h          snapshot of the public header
│   └── targets/x86_64-w64-windows-gnu/
│       ├── bindings.json           compiler and linker inputs for this target
│       ├── include/0/sensor.h
│       ├── lib/0/libsensor.dll.a   import library
│       └── lib/1/sensor.dll        runtime library
└── out/
    ├── index.exe
    └── .cp3-native/sensor-<hash>/sensor.dll
```

The root lock now records the target and integrity hashes. Edit the original header and implementation in `native/sensor/` when the API changes. A subsequent build refreshes the generated binding. An ordinary `cp3c clean` removes the executable and its bundled DLL while preserving both the source project and installed SDK.

## Following an import through the package store

Look up the import in `lock.json` under `root.dependencies`. Append the recorded value to `.cp3/packages/` to find the instance. The compiler reads the package's `cp3pak.json` there. Its `main` field identifies the entry file.

### Embedded package

Suppose `helper.cp3pak` contains version `1.0.0` of a package named `helper`. Run `cp3c install ./helper.cp3pak` from the application root. The lock maps `helper` to `embedded/helper/1.0.0`. After the application imports the package and builds, the same module appears in three places.

```text
.cp3/
├── packages/embedded/helper/1.0.0/
│   ├── cp3pak.json                 installed package manifest
│   └── src/index.cp3               source used by the consumer
├── build/_packages/embedded/helper/1.0.0/src/index.cpp
└── cache/_packages/embedded/helper/1.0.0/src/index.o
```

Commit the embedded snapshot with `package.json` and `lock.json`. The consumer can restore it without the author's local archive. The generated C++ and objects can be rebuilt.

### Referenced package with a native SDK

The TechEmpower PostgreSQL application records `postgres` as `reference/G-1441407398/postgres/0.4.0`. The `G-` directory identifies the GitHub repository. Running `cp3c install` restores this release into the application. Selected files are shown below.

```text
.cp3/packages/reference/G-1441407398/postgres/0.4.0/
├── cp3pak.json
├── src/
│   ├── index.cp3
│   ├── client.cp3
│   └── pool.cp3
└── .cp3/native/postgres/
    ├── native.json
    ├── index.cp3
    ├── include/
    ├── lib/
    └── runtime/
```

Here the inner `.cp3/native/` belongs to the installed PostgreSQL package. A package can also own `.cp3/packages/embedded/` for its own dependencies. These paths keep each owner's inputs together. Generated C++ and objects use `_packages/` under the application's `build/` and `cache/` directories.

## Cleaning levels

`cmdClean` in `src/cli/src/commands/build/clean.cpp` uses the current directory. It does not walk up to the nearest manifest.

1. `cp3 clean` removes `build/`, `cache/` and `out/` under `.cp3/`.
2. With `--all` and a root `lock.json`, it also removes `.cp3/packages/reference/`. Run `cp3 install` to restore those references. The embedded store and native snapshots remain available.
3. With `--all` and no root lock, the command also removes `.cp3/packages/`, `.cp3/native/` and `.cp3/lock.json`. Check for local files before using that form.

Neither level removes the editable `native/` projects or the root manifest. The `pgo/` directory survives a clean, so an existing profile can still affect the next release build.
