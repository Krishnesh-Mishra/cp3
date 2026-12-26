---
title: "Native SDKs and source projects"
---

A **binding** describes the native declarations a CP3 program can import. An **SDK** supplies headers and, where required, compiled libraries. The binding name belongs to the project that registers it.

## Import an existing SDK

```sh
cp3 native-install ./sdk --name sensor --dry-run
cp3 native-install ./sdk --name sensor
```

The first command inspects the input and reports the plan. The second stores the binding. Import the registered name in CP3 source and use the declarations found in the public headers. [Install and call](/package-management/03-native-libraries/01-install-and-call/) walks through the header and the corresponding CP3 code.

| Option | Use |
| --- | --- |
| `--include <dir>`, `--define <name[=value]>` | Supply include paths and preprocessor definitions. Repeat for each value. |
| `--lib-dir <dir>`, `--link <name>` | Supply search directories and library names for linking. |
| `--target <triple>` | Describe the platform and ABI for header parsing. The linked library must match the target. |
| `--pointer-args FUNCTION:PARAM`, `--handle-output FUNCTION:PARAM` | Specify pointer or output handling for a named parameter. Repeat for additional parameters. |
| `--long-double-as-f64` | Convert scalar `long double` values through `f64`. This can reduce precision. |
| `--out <dir>`, `--force` | An explicit output directory writes a standalone binding outside the project registration workflow. `--force` permits replacement. |
| `--verbose`, `--json` | Inspect discovery details or request a machine-readable report. |

## Build from source

[Follow a complete C project](/package-management/03-native-libraries/07-native-source-projects/00-c-in-a-cp3-project/) or initialize a C++ library as follows.

```sh
cp3 init-native --name sensor --language cpp --build-mode cp3 --bundle-source --no-watch --yes
```

Use this in a project where `sensor` is available as a new name. The initializer creates `native/sensor/native-project.json`, a header and an implementation. The project manifest registers `sensor` and the root lock records the source origin. The editable files and the generated SDK snapshot have distinct paths.

- `--language c` creates a C implementation. `--language cpp` creates a C++ implementation.
- `--build-mode cp3` uses the managed build. `--build-mode external` uses the command given by `--build-script`.
- `--bundle-source` makes source available when distributing the package. With `--no-bundle-source` consumers depend on the supplied target variants.
- `--watch` adds native inputs to `dev`. `--no-watch` leaves them out of the watch set.

[Native source projects](/package-management/03-native-libraries/07-native-source-projects/) covers output directories, target selection, external commands and rebuilds.
