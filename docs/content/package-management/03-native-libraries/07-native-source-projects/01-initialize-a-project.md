---
title: Initialize a native source project
---

## Definition

The native initializer creates an editable source project and registers its binding name with the owning CP3 project. Each source project owns its configuration and source files.

From your CP3 application's or package's root, run:

```sh
cp3c init-native
```

Choose the following when prompted.

| Input | Meaning |
| --- | --- |
| Name | The native binding name used in `import native`. |
| Description | Optional description of the native source library. |
| Language | C or C++. This chooses the starter implementation. |
| Target | The initial build target, normally the current compiler target. |
| Build mode | CP3-managed compiler invocation or an external build command. |
| Bundle native source | Include the editable native source when publishing the package. |
| Watch under dev | Observe native source changes while `cp3c dev` runs. The recommended default is disabled. |

For an external build, also supply the command that builds the SDK.

## A named example

To initialize a CP3-managed C++ binding named `sdk`, use the interactive choices or supply the options explicitly.

```sh
cp3c init-native --name sdk --language cpp --build-mode cp3 --bundle-source --no-watch --yes
```

The starter uses the binding name for its filenames.

```text
application/
├── config/
│   ├── package.json
│   ├── build.json
│   ├── scripts.json
│   └── lock.json
├── src/
└── native/
    └── sdk/
        ├── native-project.json
        ├── include/
        │   └── sdk.h
        └── src/
            └── sdk.cpp
```

For a C project the implementation file has the `.c` extension. An external project also has an output directory where its build artifacts are collected.

## A first build

The initializer registers `sdk` and its source origin in `config/lock.json`. Its generated SDK begins with no validated compiled targets. After a successful native build, CP3 stores the binding under the owner's `.cp3/native/sdk/` directory and records the result.

The editable source project stays under `native/sdk/`. Use this project to modify implementations and headers. The installed native metadata describes the verified result of that build.

## Common pitfalls

- **Using an existing binding's name.** Choose a new name or use the existing binding's source project.
- **Editing generated bindings when changing the underlying C or C++ API.** Make the change in the public source header, then build and regenerate the binding.
- **Enabling a costly native watcher by habit.** Leave it disabled if native changes are rare.

## Next step

[CP3-managed native builds](./02-cp3-managed-builds.md).
