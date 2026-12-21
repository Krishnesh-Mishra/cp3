---
title: Bundling source and binaries
---

## Definition

A native-backed CP3 package can distribute compiled SDK variants, native source, or both. The author's `bundleSource` choice in each native source project's manifest determines whether the native source and build configuration are included.

## Choose source distribution

| Choice | What travels | What a consumer does |
| --- | --- | --- |
| `bundleSource: true` with no requested binary cache | Native source, build configuration, public headers, binding information | Compile the required SDK variant when it needs that target. |
| `bundleSource: true` with selected binary caches | Source and selected verified precompiled SDK variants | Reuse a compatible compiled variant or build from source. |
| `bundleSource: false` | Validated compiled SDK variants and interface metadata | Use a matching target's compiled library. |

An authored binary-only package must supply a verified native SDK for every advertised target. Source availability gives consumers a way to produce additional targets when its native build configuration and dependencies support them.

## Include selected binary caches

For source-bundled projects, the author can choose optional precompiled variants using the owning package's `build.cacheBinary` field.

```json
{
  "build": {
    "cacheBinary": ["windows-x64", "linux-x64"]
  }
}
```

This fragment belongs to `package.json`.

- `true` selects the current platform.
- An array selects particular operating-system and architecture platforms.
- `false` or omission leaves the native source compilation to the consumer when no compiled variant is included.

CP3 selects a compatible full target identity from the already validated native SDK variants. A requested cached platform must have a matching validated variant before packing. Prepare and validate each requested target with the appropriate toolchain. Binary-only native variants are necessary payloads, independent of this optional cache choice.

## The consumer's native build

After installing the package, the consuming project's build selects the SDK for its target. When a compatible included binary exists, CP3 uses that verified variant. When compilation from bundled native source is required and available, the native build produces a derived SDK under the consumer's `.cp3/cache/native/` directory. The installed source snapshot retains its original contents.

An external source project may additionally require the author's declared build tools or target environment. The package's native manifest can distinguish the targets validated by the author from the compiled variants physically included in the archive.

## Inspect and test a release

Use a fresh consumer installation to try the package's actual native-backed API on each intended runtime environment. Test the compiled library's linkage, runtime dependencies and resources. For source distributions, also test a configuration requiring the source build.

## Common pitfalls

- **Promising that source supports every platform.** Verify the source and native toolchain for intended targets.
- **Including native build output from the wrong source revision.** Validate the current sources and matching native binaries before packing.
- **Bundling native source or SDK files without permission to distribute them.** Review the license of included components.

## Related pages

- [The published package format](../../02-authoring-packages/05-package-format.md)
- [Build and publish a release](../../02-authoring-packages/02-build-and-publish.md)
- [SDK targets and platform support](../01-install-and-call/07-sdk-targets.md)
