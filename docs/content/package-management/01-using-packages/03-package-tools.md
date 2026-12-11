---
title: Run an installed package tool
---

A package may expose command-line tools through its manifest. After installing or linking that package, run its tool by the name under `bin`.

```sh
cp3c exec my-tool -- --verbose-input file.txt
```

The separator passes the remaining arguments to the tool. CP3 builds the tool's entry as a runnable program and returns its exit code. The first use may build it. Later uses can reuse the built result until its inputs change. When the name is unknown, check the installed package's `bin` entries.

Authors can declare a tool alongside the library's default export.

```json
{
  "bin": { "my-tool": "src/tool.cp3" }
}
```

Write the tool entry like an application. If the package entry does not import the tool source, include that source and its otherwise unreachable dependencies in [the package's file list](../02-authoring-packages/01-create-a-package.md). Also include any data files the tool needs at runtime.
