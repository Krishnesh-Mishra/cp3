---
title: "Run an installed package tool"
---

A package can expose a library through `main` and a set of commands through `bin`. Each command has its own entry file. Installing a package makes these commands available to `cp3 exec` in that project.

## Declare a command

Start with [the basickit package](../02-authoring-packages/01-create-a-package.md). Add a `bin` field to its `config/package.json`, alongside the existing entry point.

```json
{
  "name": "basickit",
  "version": "1.0.0",
  "type": "package",
  "main": "src/index.cp3",
  "bin": {
    "summarize": "src/report.cp3"
  }
}
```

Create `src/report.cp3` in the package. The example prints the input name so you can check which argument reached the program.

```ts
import console from "std/console";
import process from "std/process";

if (process.argv.length > 1) {
  console.log(process.argv[1]);
}
```

The first item in `process.argv` names the program. The next item is the first argument supplied by its caller.

## Run it from an application

From an application beside `basickit/`, link the library and run the tool.

```sh
cp3 link ../basickit
cp3 exec summarize -- readings.txt
```

The command prints `readings.txt`. CP3 looks up `summarize` in the `bin` mappings of the application's direct dependencies and links. It resolves `src/report.cp3` relative to the package declaring that command. The application can import `basickit` without executing the tool.

Use `--` before the tool's arguments, especially when an argument begins with a dash. For example, `cp3 exec summarize -- --format csv readings.txt` passes three arguments to the entry program. The example above would print `--format`. The tool defines how to interpret the remaining arguments.

## Build and reuse

On first use, CP3 builds the entry and copies the executable and required runtime libraries into the package's `.bin/` directory. Later calls compare the entry file's contents, package version and application lockfile with the saved build record. Changing the arguments alone reuses the executable.

An edit confined to a helper module does not change the entry file's contents. When testing a linked tool after such an edit, remove its `.bin/summarize.stamp` in the linked package to request a fresh build. CP3 returns the tool's exit code to the calling shell.

## Test the archive

The packer includes declared `bin` entry files. Include their additional source dependencies and data in the [package file list](../02-authoring-packages/01-create-a-package.md). Build the archive, unlink the development copy, install the archive and run the command again.

If CP3 reports an unknown command, compare the command name with the keys of `bin`. If CP3 finds the command but cannot find its entry, check the path and the archive contents. Each path must stay within the package.
