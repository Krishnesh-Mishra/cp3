---
title: "Native build preparation"
---

A source project has an editable description under `native/<id>/` and a validated result under `.cp3/native/<id>/`. The build must prepare the result before the module loader can resolve `import native`. The entry points are `cmdBuildOrRun` in `src/cli/src/commands/run/run.cpp` and `prepareNativeProjects` in `src/cli/src/native/sdk/native_project.cpp`.

## Discovery and ordering

CP3 scans direct children of `native/` for `native-project.json`. Each manifest's name must match its directory. CP3 reads the public headers, sources, include directories, definitions, target outputs and `nativeDependencies`. It prepares dependencies before their dependents. Returning to a project that is already being prepared reports a circular dependency.

For a managed project with no source list, CP3 collects implementation files below `src/`. An external project supplies a build command and target output paths. External commands execute project code during a build. Inspect those commands and their inputs when reviewing a package.

## Decide whether to reuse a result

The per-target input fingerprint incorporates the build format, target, compiler identity, source integrity and dependency snapshot digests. Source integrity includes the values of variables named by `environmentInputs`. If a build script reads a variable that changes its output, include that variable in the list.

A matching fingerprint is one condition for reuse. CP3 also checks the installed SDK against its recorded integrity. External builds require their output directory to exist. An unchanged header does not make an edited implementation reusable.

## Validate a new target

The builder prepares outputs in a temporary directory, generates declarations from the public headers and checks the target files. The validated SDK and its build record are promoted after these checks. Other targets can be retained when their interface remains compatible. A changed public declaration can require validation across multiple targets.

## Build a dependency from bundled source

`prepareNativeDependencies` first checks whether an installed project supplies a usable binding for the current target. When it needs to build from source, it verifies the installed snapshot before copying native inputs into a separate build directory. Compilation there preserves the installed package bytes identified by the lockfile.

This distinction matters when sharing a package. The [C project walkthrough](/package-management/03-native-libraries/07-native-source-projects/00-c-in-a-cp3-project/) builds the author's source. [Bundling source and binaries](/package-management/03-native-libraries/07-native-source-projects/05-bundling-source-and-binaries/) describes the inputs available to a consumer.
