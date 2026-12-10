---
title: CLI and compiler
---
This section presents the command-line interface and the compiler in sequence. It defines basic terminology, presents commands, and describes compilation, optimization, testing, and packaging.

Read the lessons in order for a sequential presentation. Individual lessons may be consulted as reference for a specific operation.

## Three definitions

**A compiler** translates source code written in a `.cp3` file into machine language, which consists of numbered instructions for the processor. The translation proceeds in distinct stages.

**The CLI** (command-line interface) is the text-based interface to the compiler. A command is a short instruction, such as `cp3c run`, entered at a terminal. The interface consists of text input and text output.

**A flag** is an additional word after the command that modifies one setting. In `cp3c run app.cp3`, `run` is the command and `app.cp3` is the file. In `cp3c run --release app.cp3`, `--release` is a flag that requests an optimized build. Every flag in this section is defined at its first use, with its default value taken from the compiler argument parser.

```sh
cp3c run app.cp3
```

The executable name may be `cp3c` (the name printed in compiler help) or `cp3` (the name used by some installations). Both names refer to the same tool with the same commands. This section uses `cp3c`. Substitute `cp3` where that is the installed executable name.

## Two distinct builds

The two builds must be distinguished:

1. **Building the CP3 compiler itself** uses CMake, the standard C++ build tool. It produces the `cp3c` executable.
2. **Building a `.cp3` program** uses the `cp3c` commands described in this section. It produces the program executable.

These builds have separate caches (storage for reusable results). Cleaning one cache has no effect on the other. Commands in this section concern the second build, building `.cp3` programs, unless a lesson states otherwise.

```text
CP3 compiler source  --CMake-->   cp3c executable
.cp3 program         --cp3c-->   program executable
```

## Initial commands

```sh
cp3c init hello-app --yes
cd hello-app
cp3c check src/index.cp3
cp3c run src/index.cp3
cp3c build
```

These commands, in order, create a project, check the source, run the program, and build a finished executable. Each command is treated in a separate lesson below, including its flags.

## Section contents

| Lesson | Contents |
| --- | --- |
| [CLI commands](./01-cli-commands/index.md) | Every command, one lesson at a time: run, build, check, dev, fmt, clean, init, test, scripts, editor tools, and the shared flags. |
| [How a build flows](./02-compilation-pipeline/index.md) | The compilation pipeline: reading the source, loading modules, type-checking, generating C++, compiling with Clang, linking, and running. |
| [Compiler optimization and guarantees](./03-optimization-pipeline.md) | The optimizations CP3 may apply, the proof required for each, and the transformations that are never performed. |
| [Generics and the build](./04-generics.md) | The consequences of generics for checking and building, and the location of the language specification. |
| [Native toolchains](./05-native-toolchains.md) | The C++ compiler (Clang) used for the final build stage: discovery, selection, and pinning per project or per machine. |
| [Diagnostics and generated help](./06-diagnostics.md) | Diagnostic format, the significance of the earliest diagnostic, and the generated help page. |
| [Native packages and ABI boundaries](./07-native-interop.md) | Calling existing C/C++ libraries from CP3: bindings, ownership, and boundary rules. |
| [Tests and verification](./08-tests-and-verification.md) | Testing CP3 programs with `cp3c test`, and testing the compiler with the repository test suites. |
| [Project settings and build cache](./09-project-settings-and-cache/index.md) | The `package.json` settings file, the `.cp3/` folder, and cache reuse rules. |
| [Generated C++ inspection](./10-generated-cpp-inspection.md) | Inspection of generated C++: appropriate uses, and the prohibition on editing generated files. |
| [Build profiles and PGO](./11-build-profiles-and-pgo.md) | The three build profiles (incremental, debug, release), optimization flags, and profile-guided optimization. |
| [Packages and .cp3pak](./12-packages.md) | Turning a library into a `.cp3pak`, installing, publishing, linking, and updating. |

## Lesson structure

Every lesson follows the same structure:

1. **Definitions.** Each term is defined before use.
2. **Commands.** Commands are presented in a single block for direct execution.
3. **Operation.** The underlying mechanism is described step by step.
4. **Additional detail.** Further sections describe implementation details and edge cases.

## Recommended sequence

1. Verify that a C++ compiler is available for the final build stage: [Native toolchains](./05-native-toolchains.md).
2. Create a project and run it: [CLI commands](./01-cli-commands/index.md).
3. Review the settings file and the `.cp3/` folder: [Project settings and build cache](./09-project-settings-and-cache/index.md).
4. For failures, consult [Diagnostics and generated help](./06-diagnostics.md) and [How a build flows](./02-compilation-pipeline/index.md).

## Related pages

- [Quick start](../quick-start.md)
- [Compiler design](../internal-engineering/01-compiler-design.md)
