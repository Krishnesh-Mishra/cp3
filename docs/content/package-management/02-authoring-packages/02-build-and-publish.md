---
title: Build and publish a release
---

## Definition

Packing collects the files required to distribute a package. Publishing prepares a `.cp3pak` archive that other projects can install. Releasing the same archive on GitHub makes it available for repository-URL installation.

## Build the archive

Run either command in the [basickit package](./01-create-a-package.md) project.

```sh
cp3c build
cp3c publish
```

Both produce `.cp3/out/basickit.cp3pak`. The publish command also reports information such as the package name, version, archive size and SHA-256 hash.

| Option | Effect |
| --- | --- |
| `--out <path>` | Chooses the archive's destination for `publish`. |
| `--dry-run` | Previews the package without writing the release artifact. |
| `--json` | Emits machine-readable publish information. |
| `--force` | Allows replacing a local output file. |

The [published package format](./05-package-format.md) describes the resulting manifest and layout. For a native package, packing also needs the binding and its required verified target variants or bundled native source.

## Install the archive locally

From a second project, install the archive and use the same import a consumer will use.

```sh
cp3c install ../basickit/.cp3/out/basickit.cp3pak
```

```ts
import console from "std/console";
import { add } from "basickit";

console.log(add(2.0, 3.0)); // 5
```

A test that passes against the installed archive verifies that the packaged source, dependency information and entry point reach a fresh consumer.

## Check a native package before publishing

For the [native-demo example](./01-create-a-package.md#wrap-a-native-binding), run `cp3c publish` in the package project. From another project, install its archive.

```sh
cp3c install ../native-demo/.cp3/out/native-demo.cp3pak
```

```ts
import console from "std/console";
import { answer } from "native-demo";

console.log(answer()); // 42
```

Exercise a real native operation for every supported target in its corresponding operating system and toolchain environment. Test the correct target's native link and runtime libraries, including any required system dependencies.

The installed target variants and, when enabled, native source are part of the package archive. Verify that the native library's distribution permissions allow you to include the files you plan to publish. See [SDK targets and platform support](../03-native-libraries/01-install-and-call/07-sdk-targets.md).

## Publish on GitHub

1. Set `version` in `package.json`. Commit the source, root lockfile and required native and embedded snapshots you intend to release.
2. Produce the archive with `cp3c publish` from that source.
3. In GitHub's Releases page, create a release tag pointing at the source commit, for example `v1.0.0`.
4. Attach `basickit.cp3pak` as a release asset. Add release notes and publish the GitHub release when ready.

A consumer can install the package using the repository URL.

```sh
cp3c install https://github.com/owner/basickit
```

List any native target or toolchain requirements in the release notes alongside the features and API changes.

## Release integrity

Keep the released artifact bytes for that version stable. Consumer lockfiles and dependency pins record the expected hash. Publish changed content as a new version.

An author can use a local output replacement during development, but an already published version is an immutable release identity once pinned by consumers.

## Older package archives

CP3 has previously used package archives carrying an author manifest and a hidden flat lock. Consult the legacy compatibility and migration notes in [The lockfile and project restoration](../01-using-packages/06-lockfile-and-restore.md) when using an older checkout. A version 1 archive containing transpiled C++ is a historical format; rebuilding from source with the current compiler is the appropriate release workflow.

## Next step

[Sharing one resource between loops](./03-sharing-a-resource.md) covers one pattern for packages wrapping connections and clients.
