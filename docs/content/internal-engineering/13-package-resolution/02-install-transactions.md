---
title: "Installation and recovery"
---

An installation can change several directories and two project files. An **installation transaction** groups those changes so CP3 can recover after an interrupted update. The implementation is in `src/cli/src/pkg/remote/scoped_install.cpp`.

## Resolve the candidate graph

`Installer::add` identifies the requested source and validates its version against the requirement. A local path supplies an embedded package. A GitHub release can supply a reference or an embedded snapshot. The import name must be available in the receiving scope.

The resolver records direct edges and follows the dependencies declared by each package. A release's archive hash covers its downloaded bytes. The snapshot hash covers files extracted for use by the compiler. These checks answer separate questions. A valid cached download does not establish that an installed directory is unchanged.

## Stage and commit

1. The installer prepares new package files in a temporary workspace. It can reuse a verified instance already on disk.
2. It validates the proposed graph and native target constraints. Embedded instances within a staged parent move with that parent.
3. A dry run stops before promotion. Resolution can still read the network and populate a download cache.
4. The installer stages `package.json` and `lock.json` and records the changes in `.cp3/tmp/package-transaction.json`. The transaction tracks which destinations already existed.
5. After successful promotion, the installer removes previously recorded top-level snapshots that have become unreachable. A reference still used through another edge remains available.

## Diagnose an interruption

Leave the journal and staging files in place. The installer checks for pending recovery when loading a project. Inspect any reported path or permission error, correct it, and retry `cp3 install`. Compare `cp3 tree --json` with the expected direct and nested edges after recovery.

A hash mismatch requires a different investigation. Compare the locked origin and exact version with the intended artifact. Restore the recorded bytes, or publish a new version for a deliberate change. Editing a digest alone cannot establish the source of the new content.

[Native build preparation](./03-native-builds.md) covers dependencies that supply C or C++ source.
