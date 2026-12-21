---
title: Authoring packages
---

## Definition

A **package author** declares a library's public API, version and dependencies. CP3's packer produces a portable `.cp3pak` archive from that project's source, assets, native bindings and resolved dependency information.

An application can then install the archive and import the package by name.

## How the package is prepared

1. [Create a package](./01-create-a-package.md) defines its entry point, public exports and extra files.
2. [Distribution modes](./04-distribution-modes.md) explains where its dependencies come from and how that choice affects the published content.
3. [The published package format](./05-package-format.md) describes the generated package information and archive layout.
4. [Build and publish a release](./02-build-and-publish.md) constructs the archive, tests a fresh installation and distributes it.
5. [Sharing one resource between loops](./03-sharing-a-resource.md) explains how a reusable connection pool or client can expose a shared resource using `SharedResource` from `std/concurrency`.

A package wrapping C or C++ code also has a native binding. See [Native libraries](../03-native-libraries/index.md) for the SDK layouts, supported targets, native source builds and calling conventions.

## Next step

[Create a package](./01-create-a-package.md).
