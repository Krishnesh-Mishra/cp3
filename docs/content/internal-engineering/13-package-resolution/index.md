---
title: "Package resolution"
---

Two graphs participate in an application build. The **package graph** records which package instances each owner can import. The **module graph** records which source files the program reaches. A package may be installed even when a particular executable reads none of its modules.

## Trace an import

Suppose an application imports `reports`. A module in `reports` imports `csv`.

1. Find `reports` in `root.dependencies` of the application's `config/lock.json`. The value identifies one package record.
2. Follow the `csv` edge in that record's `dependencies`. The application can have its own `csv` edge with a different target.
3. Inspect the selected package's `cp3pak.json` for the entry and native declarations. The module loader reads the entry within the selected owner.
4. Follow relative imports from that file in the same scope. Another package import selects a new owner.

Use `cp3 tree` for the dependency structure and `cp3 tree --json` for exact identifiers. A source import failure and an installation failure can involve different edges.

## Contents

- [Instances and imports](./01-instances-and-imports.md) describes package identity, class types and editor navigation.
- [Installation and recovery](./02-install-transactions.md) follows the staged writes that change a resolution.
- [Native build preparation](./03-native-builds.md) explains which code runs before a native import can be checked.

[Using packages](/package-management/01-using-packages/) introduces the corresponding project commands.
