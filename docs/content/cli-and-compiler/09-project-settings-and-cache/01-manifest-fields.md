---
title: Manifest fields
---
Choose the program that runs when you type `cp3c run` by setting `main` in `config/package.json`.

```json
{
  "name": "readings",
  "version": "1.0.0",
  "description": "Read a sensor",
  "type": "application",
  "main": "src/index.cp3",
  "author": "",
  "license": "",
  "private": true,
  "engines": { "cp3": ">=0.4.1" }
}
```

Paths start at the directory containing `config/`. Use `application` for an executable and `package` for an archive. A package may expose commands through `bin`. Optional metadata includes `repository`, `homepage` and `keywords`. The `private` flag records intent for a future registry. It does not change repository permissions or prevent local publication.

## Require a compiler version

Initialization uses the installed compiler as the minimum. Choose a semantic version range such as `>=0.4.1 <0.6.0` after testing compatibility. An incompatible compiler stops before running project hooks. Upgrade the compiler or use `cp3c run --ignore-version` to continue with a warning. An invalid range remains an error. An installed dependency's incompatible range produces a warning.

Use [build profiles](../11-build-profiles-and-pgo.md) for compiler settings and [scripts and hooks](../01-cli-commands/07-scripts-and-hooks.md) for automation. CP3 records direct requirements in the [lockfile](/package-management/01-using-packages/06-lockfile-and-restore/).

## Acknowledging a representation across a package

Add this to `config/build.json`.

```json
{
  "compiler": {
    "allowPerfCost": ["heterogeneous-union", "heterogeneous-array"]
  }
}
```

A variable such as `let result: i32 | string = 7;` can store more than one kind of value. CP3 records the active kind with the payload. The first category acknowledges the storage and checks associated with that representation. The second applies to arrays with heterogeneous elements.

A package setting affects declarations in that package. For one declaration, place a directive on the immediately preceding line.

```ts
// @allowPerfCost("heterogeneous-union")
let result: i32 | string = 7;
```

See [CP3422](/api-reference/error-codes/40-types/cp3422/), [CP3423](/api-reference/error-codes/40-types/cp3423/) and [CP3424](/api-reference/error-codes/40-types/cp3424/) for the checks on each category.
