---
title: The published package format
---

## Definition

A `.cp3pak` is a portable package archive. CP3 generates `cp3pak.json` from the author's project configuration and its locked dependencies. The installed archive contains the generated manifest, package source, required assets, native SDK bindings and any embedded dependencies.

## The manifests serve different readers

| File | Consumer |
| --- | --- |
| `config/package.json` in the author project | Author and CP3 project commands. |
| `config/lock.json` in the author project | Dependency resolution, restoration and packing. |
| `cp3pak.json` in the published archive | Package installer and compiler. |
| `native.json` within a native binding | Native import and target selection. |

The authored package configuration and lockfile remain in the project repository. The distributed package and its embedded package instances each carry a single generated `cp3pak.json` manifest with the portable information required to install and use them. This also preserves declared command-line tool entries and descriptive metadata such as the author, license and compiler requirements when provided.

## An example published manifest

An SDK package has embedded Logger 1.2.3 and references Kafka 2.1.0. The packer's generated manifest could look like this. The repository ID, version and hash are illustrative.

```json
{
  "formatVersion": 4,
  "name": "sdk",
  "version": "1.0.0",
  "type": "package",
  "main": "src/index.cp3",
  "native": ["sdk"],
  "dependencies": {
    "kafka": {
      "name": "kafka",
      "requirement": "^2.1.0",
      "source": {
        "kind": "github-release",
        "repositoryId": "67890",
        "repository": "https://github.com/example/kafka"
      },
      "tested": {
        "version": "2.1.0",
        "tag": "v2.1.0",
        "asset": "kafka.cp3pak",
        "integrity": "sha256:1111111111111111111111111111111111111111111111111111111111111111"
      }
    }
  }
}
```

Only dependencies that the consumer must obtain externally are listed here. Logger is discoverable in the embedded directory. Kafka includes both the author's requested range and the tested release's exact integrity.

## Read the archive's structure

```text
sdk.cp3pak
├── cp3pak.json
├── src/
│   └── index.cp3
└── .cp3/
    ├── native/
    │   └── sdk/
    │       ├── native.json
    │       ├── index.cp3
    │       ├── include/
    │       └── targets/
    └── packages/
        └── embedded/
            └── logger/1.2.3/
                ├── cp3pak.json
                └── src/
```

In the consuming application, the installed SDK's directory contains its own native binding and embedded logger. The application resolves Kafka separately, from the graph edge supplied by SDK's generated manifest.

Standard README, license and notice files are included when present. Tool entries declared under `bin` and additional files declared under `files` in `config/build.json` are included as well. Generated files such as editor caches, temporary output and the author's installed reference store are excluded. A native source project also travels when the author enables source bundling.

## The consumer's lockfile

When the archive is installed, the consumer's lockfile records a node for the SDK and the SDK's resolved dependencies. It records the hash of the downloaded archive as well. This lets the consuming project verify its original resolution when restoring a reference.

Each source file belongs to its containing package. The package's locked dependencies determine the imports it can use. A native binding is also resolved relative to its owning package.

## Next step

[Build and publish a release](./02-build-and-publish.md).
