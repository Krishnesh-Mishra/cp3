---
title: SDK discovery
---

The CLI parses `native-install` options in `src/cli/src/commands/pkg/native_install.cpp`. The pipeline in `src/cli/src/commands/pkg/native_install_support.cpp` resolves the binding ID and destination, checks the manifest's type mode when the command runs within a project, and calls SDK resolution.

## Resolve the SDK and target

`src/cli/src/native/sdk/sdk.cpp` resolves an explicit path or searches for a locally available SDK by name. It identifies public headers and merges discovered include directories with the supplied `--include` directories. Preprocessor definitions and target toolchain arguments travel separately into the binding request. The same discovery pass records public roots so the binder can distinguish the SDK's API from declarations in system or unrelated transitive headers.

Library discovery lives in `src/cli/src/native/sdk/sdk_libs.cpp`. It records link names and concrete artifacts, including runtime DLLs when found. Discovery identifies files and paths for a later application build. The linker determines whether the chosen artifacts provide the actual symbols and satisfy the target ABI.

The local toolchain supplies the default target. `--target` overrides the triple for binding generation, which matters for types such as C `long` whose width depends on the target. The triple becomes part of the binding metadata.

## Load libclang

`src/cli/src/native/libclang/libclang.cpp` loads the libclang dynamic library and resolves the C API functions the binder calls. `CP3_LIBCLANG` can select a particular library. The compiler's application build and this discovery step have distinct jobs. Libclang parses and inspects declarations. The C++ toolchain later compiles and links the generated application.
