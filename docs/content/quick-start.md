---
title: Quick start
chapter: Welcome
icon: Rocket
---
This guide creates a standard application project, checks its source, runs the program, and builds a release executable. CP3 can also scaffold a package; a package project defines a library with exports rather than a program entry point.

Check your installation with `cp3 --version`. If you are coming from Node.js, the [JavaScript and TypeScript guide](./for-js-developers/index.md) walks through imports, sorting, checked JSON, and HTTP middleware.

## 1. Creating an application

```sh
cp3 init hello-app --yes
cd hello-app
```

`--yes` accepts scaffold defaults so the command works in scripts and non-interactive shells. Without it, an interactive terminal asks for the project type, name, a description, and an author. The command creates four files under `config/` and `src/index.cp3`. It leaves files already present in the destination untouched unless `--force` is passed.

The generated application source is intentionally limited in scope:

```ts
import console from "std/console";

console.log("Hello from hello-app!");
```

The manifest sets `main` to `src/index.cp3`. The `type` field selects an application or a library package.

## 2. Project files

```text
hello-app/
├── .gitignore
├── config/
│   ├── package.json
│   ├── build.json
│   ├── scripts.json
│   └── lock.json
└── src/
    └── index.cp3
```

`config/package.json` is CP3 project metadata. The CLI reads it to select the source entry. Build settings live in `config/build.json`. `src/index.cp3` is the entry file created by `cp3 init`. You can add more `.cp3` modules and import them using CP3 module rules.

Generated application build state is stored under `.cp3/build`; output executables are placed under `.cp3/out` by the project build workflow. These paths are not source files. Do not edit generated C++ as a substitute for fixing CP3 source or compiler code.

## 3. Choose numeric types

Standalone files and projects use the same numeric rules. Use an annotation when the width matters.

```ts
const count = 1;           // i32
const price = 1.0;         // f64
const flags: u8 = 1;
const ids: u64[] = [9007199254740993];
const size = ids.length;   // usize
```

For numeric inference and conversions, see [Numeric types](/language/04-numbers).

## 4. Source checking

```sh
cp3 check src/index.cp3
```

`check` loads modules, parses the source, resolves names, and runs semantic and type analysis. It provides a short feedback step and does not execute the program. It also does not prove that native C++ compilation and linking will succeed; those occur during a build or run.

When a check fails, read the first diagnostic and its source location. CP3 error codes are stable identifiers that are useful for searching tests and documentation. The [diagnostics guide](./cli-and-compiler/06-diagnostics.md) explains the local help page and what a code does and does not guarantee.

## 5. Running the entry point

```sh
cp3 run src/index.cp3
```

`run` compiles as needed, links the executable, and starts it. You may omit the path when the CLI can find the project manifest and its `main` value. Run the command from the intended project directory so the nearest `config/package.json` is the one used.

The first run may take longer because the native compiler must build generated sources and runtime support. Later runs can reuse compatible cached build products. A changed source dependency, compiler, target, or build option can invalidate some of that cache. See [Project settings and build cache](./cli-and-compiler/09-project-settings-and-cache/index.md).

## 6. Building an executable

```sh
cp3 build src/index.cp3 --release
```

The build command compiles and links without launching the program. The release profile uses optimized native compilation options available in the installed CP3 version. Record the profile and CP3 version when comparing performance.

Use `--debug` when you want unoptimized code and debug information. Use `--incremental` for a development build that prioritizes reuse and short rebuilds. The exact supported options are available from:

```sh
cp3 help
```

See [Build profiles and PGO](./cli-and-compiler/11-build-profiles-and-pgo.md) for what profile names mean in this compiler.

## 7. Inspect the configuration

```sh
cp3c config check
cp3c config show --profile release
cp3c script
```

The first command validates the configuration. The second shows the release settings for this computer, including `output.bundleNativeLibraries`. The last command lists custom scripts and hooks. The list starts empty. Add a [script or lifecycle hook](./cli-and-compiler/01-cli-commands/07-scripts-and-hooks.md) when your project needs one.

Commit all four configuration files. Use `cp3c install --frozen` to restore dependencies from the committed lock. To make a library, see [Create a package](/package-management/02-authoring-packages/01-create-a-package/).

## 8. Add C code to the application

To add a native library to the same project, run `cp3 init-native --name sensor --language c --yes`. This creates an editable C project under `native/sensor/`. The next build prepares its binding. [Build C code in a CP3 project](/package-management/03-native-libraries/07-native-source-projects/00-c-in-a-cp3-project/) shows the generated header, the import and the effect of an edit.

## 9. Common pitfalls

| Symptom | What to check |
| --- | --- |
| `cp3` is not recognized | Confirm the launcher is installed and on `PATH`; in a repository checkout, use the built `cp3c` executable. |
| Entry file not found | Check the current directory, explicit source path, and `main` field in the nearest manifest. |
| Import not found | Check exact module spelling and whether it is a local module or an exported `std/*` module. |
| Type mismatch | Check the declared type, inferred width, and any explicit conversions. |
| Native compile or link error | Preserve generated source and the full command; `cp3 check` does not run these later stages. |
| Program exits with an error | Distinguish a CP3 exception from a process exit status and inspect the source path shown by the runtime. |

## 10. Typed function exercise

Add a typed function, call it from the entry, and check the project again:

```ts
function total(left: f64, right: f64): f64 {
  return left + right;
}

console.log("total:", total(20, 22));
```

The parameter and return annotations are checked by CP3. Change one argument to a string and run `cp3 check` to see the type diagnostic before native code generation.

## Related pages

- [JS/TS Migration Guide](./for-js-developers/index.md)
- [Bindings and declarations](/language/02-variables-and-constants)
- [Native numeric types](/language/04-numbers/02-native-fixed-width-types)
- [CLI commands](./cli-and-compiler/01-cli-commands/index.md)
- [Compilation pipeline](./internal-engineering/08-compilation-pipeline/index.md)
