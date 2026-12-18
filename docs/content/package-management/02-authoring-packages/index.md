---
title: Authoring packages
---

Start with the functions a consumer should be able to call. Put those functions in the package's default export, build the archive, then install it in a separate project. A release on GitHub distributes the same archive that you used locally.

1. [Create a package](./01-create-a-package.md)
2. [Build and publish a release](./02-build-and-publish.md)
3. [Sharing one resource between loops](./03-sharing-a-resource.md) — offering `shared: true` on a pool/client package via `SharedResource`: keys, adapters, and the counting-TCP test harness.
