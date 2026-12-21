---
title: Development watching and rebuilds
---

## Definition

An incremental native build reuses the previously validated SDK while its build inputs and target match. A changed source file, header, compile configuration or selected native toolchain can require a new compiled SDK.

The source project records its build settings in `native-project.json`. The project's lockfile records verified native variants and their build fingerprints.

## Normal builds

Consider changing the implementation of a function in `native/sdk/src/sdk.cpp`.

```cpp
int sdk_add(int left, int right) {
    return left + right;
}
```

When you run the CP3 project after that edit, CP3 prepares a new native build if its inputs changed. A subsequent unchanged invocation can reuse the verified result.

For an externally built project, the same rule decides when the configured build command runs. Generated output is excluded from the source fingerprint so an ordinary build does not keep invalidating itself.

## Choose whether dev watches this source

| `watchUnderDev` | Behavior |
| --- | --- |
| `false` (default) | Native source edits do not start a rebuild of the running development program. Run a deliberate build or restart to use the changed native source. |
| `true` | Relevant native source edits can start a new native build and restart the program after validation succeeds. |

The property belongs to the native source project's configuration.

```json
{
  "watchUnderDev": true
}
```

This is a manifest fragment. Merge the field into the existing native project manifest.

CP3-managed native projects use the selected compiler. External projects run their configured build commands. Native compilation may increase development restart times. Keep the watcher disabled when native source changes are infrequent.

## The verified build record

After a successful native build, the root lock records the native source origin, build mode, validated targets and per-target integrity or input fingerprint.

A changed public header can affect the CP3-visible API across all target variants. Rebuild and validate the affected variants before advertising them as available in a published binary-only package.

## Common pitfalls

- **Editing the installed header.** Change the editable native source project instead and let CP3 rebuild its SDK.
- **Expecting a source edit to update a running dev process when watching is disabled.** Use the deliberate build or restart workflow.
- **Treating the last successful build as current after changing its inputs.** Check the target's validation state before producing a release.

## Next step

[Bundling source and binaries](./05-bundling-source-and-binaries.md).
