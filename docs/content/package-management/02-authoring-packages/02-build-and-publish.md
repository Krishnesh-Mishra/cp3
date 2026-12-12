---
title: Build and publish a release
---

## Build the archive

Run either command in the package project.

```sh
cp3c build
cp3c publish
```

Both produce `.cp3/out/basickit.cp3pak` for the example. `publish` also reports the package name, version, archive size, and SHA-256 hash. Use `cp3c publish --out ./basickit.cp3pak` to copy the artifact to a specific filename, or pass an existing directory to keep the default filename there. `--dry-run` previews, `--json` produces machine-readable output, and `--force` allows replacing an existing output file. `cp3c publish <dir>` selects a different package project.

A `.cp3pak` contains a container manifest, the package manifest, the entry and its reachable CP3 source files, and any requested extra files. It can also contain native binding metadata and SDK assets referenced by `import native`. The consumer compiles the CP3 source. A bundled native library must still match the consumer's platform and toolchain.

## Install the archive locally

From a second project, install the archive and use the same import a consumer will use.

```sh
cp3c install ../basickit/.cp3/out/basickit.cp3pak
```

```ts
import console from "std/console";
import kit from "basickit";

console.log(kit.add(2, 3)); // 5
```

This checks the packaged files and the public import without relying on the source tree that a development link uses.

## Check a native package before publishing

For the [native-demo example](./01-create-a-package.md#wrap-a-native-binding), run `cp3c publish` in the package project. From a second project, install its archive and run an application that calls the package.

```sh
cp3c install ../native-demo/.cp3/out/native-demo.cp3pak
```

```ts
import console from "std/console";
import { answer } from "native-demo";

console.log(answer()); // 42
```

Exercise a real operation after installing. A successful install alone leaves linking and runtime dependencies untested. Check each platform you intend to list on the release. Document the operations you tested, the SDK version, the OS and architecture, and any drivers or shared libraries consumers need to provide.

The archive can include headers, link libraries, and runtime libraries recorded in a binding. Publishing includes the contents of recorded include and library directories. Point them at the files you intend to distribute and follow the SDK's redistribution terms. Where the system or a vendor installer provides a dependency, document the required installation and verify the package on a system set up that way.

## Publish on GitHub

1. Set `version` in `package.json` and commit the source you intend to release. Push the commit to your GitHub repository.
2. Produce the archive with `cp3c publish` from that source.
3. Open the repository's **Releases** page, draft a release, and choose or create the tag that points to the release commit, for example `v1.0.0`.
4. Attach `basickit.cp3pak` as a release asset. Publish the release when the asset and notes are ready. Use a public repository and a regular release for repository-URL installation. [GitHub release instructions](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository)

A consumer can then install using the repository URL.

```sh
cp3c install https://github.com/owner/basickit
```

GitHub also provides source archives for tags. The asset CP3 looks for is the `.cp3pak` you attached. For native packages, describe the target platforms and any SDK or runtime libraries users need. If you publish several assets, give each a clear platform and architecture name.

## Older package archives

Rebuild a version 1 archive from its source with a current compiler before distributing it for current installs. `cp3c recompile <pak>` is the legacy command for archives that already contain transpiled C++. Current source packages are compiled by the consumer and do not need that command.
