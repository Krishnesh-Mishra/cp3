---
title: Run an installed package tool
---

A package may expose command-line tools through its manifest. After installing or linking that package, run its tool by the name under `bin`.

```sh
cp3c exec my-tool -- --verbose-input file.txt
```

The separator passes the remaining arguments to the tool. CP3 builds the tool's entry as a runnable program and returns its exit code. The first use may build it. Later uses can reuse the cached result while the tool's source, package version and project lock match its build record. When the name is unknown, check the `bin` entries of directly installed or linked packages.

Authors can declare a tool alongside the library's default export.

```json
{
  "bin": { "my-tool": "src/tool.cp3" }
}
```

Write the tool entry like an application. The packer includes the declared `bin` entry automatically. Include any of its otherwise unreachable source dependencies and runtime data files in [the package's file list](../02-authoring-packages/01-create-a-package.md).
