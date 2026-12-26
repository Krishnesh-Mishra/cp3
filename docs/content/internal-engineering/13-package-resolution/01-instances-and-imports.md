---
title: "Instances and imports"
---

A **package instance** is a particular source and version with its own dependency edges. The local import name is the key in an owner's edge table. A change to the local name can leave the target instance unchanged.

## Resolve a name in its owner

Consider these edges. The identifiers on the right abbreviate package keys.

```text
application
  csv       -> csv 2.1.0
  reports   -> reports 1.0.0
                 csv -> csv 1.4.0
```

An import of `"csv"` in the application resolves to version 2.1.0. The same text inside `reports` resolves to 1.4.0. Installing the application's copy gives the application access to it. It does not replace the declaration used by `reports`.

`src/cli/src/pkg/remote/package_graph.cpp` constructs and validates keys relative to `.cp3/packages/`.

| Mode | Key structure |
| --- | --- |
| Referenced release | `reference/G-<repository-id>/<name>/<version>` |
| Embedded at the root | `embedded/<alias>/<version>` |
| Embedded by a package | `<owner-key>/.cp3/packages/embedded/<alias>/<version>` |

A reference uses the repository's stable identifier. Two aliases for the same reference can point to one instance. An embedded dependency is stored with its owner. Its source travels inside the owner's distribution.

## Preserve type identity

Suppose each version exports a class named `Reader` and a factory returning a `Reader`. A call to the factory from `reports` must retain the class declaration selected inside that package. Looking up only the text `Reader` in the application could select a different class, method list or return type.

The compiler carries package scope through imported declarations and factory return types. The editor also resolves definitions relative to the importing file. To investigate a method that appears to be missing, follow the factory's definition to the package instance, then inspect its dependency map. Compare its key with the one used by the application.

## Native imports

An SDK name is local to its owning package. `src/modules/src/support/native_import.cpp` resolves the binding for that owner. A project and a dependency can each use a binding called `sdk`. Native linking also checks target compatibility and library conflicts. Two distinct binding names do not by themselves make conflicting binary dependencies compatible.

[Installation and recovery](./02-install-transactions.md) explains how these instances reach disk.
