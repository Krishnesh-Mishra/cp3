---
title: External build commands
---

## Definition

An externally built native source project delegates compilation to a command specified by the author. The command can invoke the native build tools and configurations required by the library. CP3 prepares the target, runs the configured command, then validates and imports its completed outputs.

Choose external mode when initializing the native source project. The project contains a public header and build inputs, with an output directory for the generated SDK.

## The external project manifest

For example, an author using CMake could configure the following `native-project.json`. The corresponding CMake project and preset are supplied by the author.

```json
{
  "name": "sdk",
  "description": "Example native SDK implementation",
  "buildMode": "external",
  "scripts": {
    "build": "cmake --preset cp3-native && cmake --build --preset cp3-native"
  },
  "watchUnderDev": false,
  "bundleSource": true,
  "includeDirs": ["include"],
  "headers": ["include/sdk.h"],
  "outputDir": "out",
  "targets": {
    "x86_64-w64-mingw32": {
      "linkLibraries": ["lib/libsdk.dll.a"],
      "runtimeLibraries": ["runtime/sdk.dll"]
    },
    "x86_64-unknown-linux-gnu": {
      "linkLibraries": ["lib/libsdk.so"],
      "runtimeLibraries": ["runtime/libsdk.so.1"]
    }
  }
}
```

The command runner starts the selected build script in the native source project directory. The author's preset determines the compilation configuration.

## Paths and target information

| Field | Location |
| --- | --- |
| `includeDirs`, `headers` | Relative to the native source project root. |
| `outputDir` | Base directory for generated target outputs, relative to the native source project root. Default `out`. |
| A target's optional `outputDir` | Target-specific output directory overriding the default. |
| `linkLibraries`, `runtimeLibraries` | Paths relative to that target's output root. |

CP3 supplies target information to the command through environment variables:

- `CP3_NATIVE_TARGET` identifies the requested target triple.
- `CP3_NATIVE_OUT` gives an absolute fresh output directory in which to produce the declared SDK artifacts.

Configure the external build to respect both values. For example, a CMake project can read `$ENV{CP3_NATIVE_OUT}` when setting installation or artifact output paths. The names in the target record must match the library files the external build produces.

## Build and import

Run the owning project's regular build. CP3 selects the required variant, then invokes the build command if the previous result cannot be reused.

The command must terminate successfully with all declared output files produced. CP3 validates the public headers and selected libraries before accepting the new SDK. If a script fails or its outputs are incomplete, the native build fails and the previous validated SDK is preserved.

Temporary outputs and the configured external output directory belong to generated files. The installed native binding carries the verified SDK snapshot and metadata.

## Running bundled source

If the package includes its native source, a consumer compiling a previously unbuilt target may need the external tools and platform SDK expected by the build command. Its build runs in a derived build workspace for that package's source, preserving the original installed artifact.

Installations restore source artifacts and their integrity. A required native source build occurs as part of compiling the consuming program. See [Bundling source and binaries](./05-bundling-source-and-binaries.md).

## Common pitfalls

- **Writing output to a fixed host-specific directory.** Use the requested native output directory so the variant is staged correctly.
- **Finishing a script before required libraries exist.** Ensure the build command waits until its build finishes.
- **Assuming one build tool configuration covers every target.** Supply the correct cross-compiler, target libraries and build settings for each intended environment.

## Next step

[Development watching and rebuilds](./04-development-and-rebuilds.md).
