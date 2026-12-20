---
title: Package Management
description: Install, maintain, and publish CP3 packages, and call native libraries from CP3.
---

A CP3 package is a library that another project imports by name. You can install a package from a `.cp3pak` archive, a local project, or a public GitHub release. You can also link a local project while developing it. A native library has a separate entry point. `cp3c native-install` creates a binding to an SDK you already have, and a CP3 package can wrap the binding for its users.

| Chapter | What it covers |
| --- | --- |
| [Using packages](./01-using-packages/index.md) | Install and import a dependency, reproduce a project's dependencies, update it, and remove it. |
| [Authoring packages](./02-authoring-packages/index.md) | Define a public API, build an archive, publish it on GitHub, and try it from a second project. |
| [Native libraries](./03-native-libraries/index.md) | Install a binding, pass values and resources, use callbacks and asynchronous I/O, work with C++ objects and write a package adapter. |

The commands use `cp3c`. Installations that provide the `cp3` launcher accept the same commands. For the compiler's native binding pipeline, see [Native bindings in Internal Engineering](/internal-engineering/12-native-bindings/).
