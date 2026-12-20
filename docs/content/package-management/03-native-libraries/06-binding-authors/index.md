---
title: "Writing a binding"
---

## The package author's role

A binding describes how to call a library. A package defines what those calls mean for its users. Suppose the SDK returns a borrowed string that is valid only until the next query. The package can return a CP3 string that remains available after the connection closes. The user then needs to know the result type, the errors and whether the operation can block.

1. Identify one operation in the library manual. Record who owns each input and result and whether the SDK uses either after returning.
2. Install the relevant header. Compare the declaration with `.cp3/native/<name>/index.cp3`. If an ownership or status rule is missing, describe it in an adapter header.
3. Exercise both a successful call and a documented failure. Include cleanup on each path.
4. [Wrap the binding](../../02-authoring-packages/01-create-a-package.md#wrap-a-native-binding) and [check the installed package](../../02-authoring-packages/02-build-and-publish.md#check-a-native-package-before-publishing) from a separate project.

## Contents of this section

1. [Adapter headers](./01-adapters.md) — Give a library operation a callable declaration and specify its contract.
2. [Header annotations](./02-annotations.md) — Find the rule for an output, a borrowed buffer or a callback.
3. [Diagnosing a native call](./03-diagnostics.md) — Distinguish an installation error from a missing library or a runtime failure.
4. [Performance and data copies](./04-performance.md) — Reuse storage and measure the operation the package exposes.
