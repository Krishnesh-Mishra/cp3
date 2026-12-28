---
title: "Incremental compilation and linking"
---

Independent native translation-unit jobs execute concurrently. The compiler's per-unit generated fragment cache reuses eligible code generation records; incremental native builds reuse content-keyed objects and precompiled headers. Dependency, toolchain and profile identity participate in cache compatibility.

All application profiles emit separate C++ and object files that mirror the source modules, including modules shared with workers. A clean release compiles every unit. On an incremental build, a body-only edit can reuse other modules' objects when the shared generated header stays identical. Shared worker graphs bypass the generated fragment cache but still qualify for native object reuse.

Each reusable unit fragment keeps its own guarded object and interface definitions. During program assembly, `appendProgramGlobals` in `src/codegen/src/emit/decl/program.cpp` compares complete blocks and emits the first occurrence of each distinct definition in source order. Forward declarations, unfamiliar text and different definitions with the same guard stay in place.

The generated program selects runtime and standard-library components according to use. Console printing alone does not require the Windows window-control source and GUI dependency; window-control calls select that component.

See [Build cache and reuse](/internal-engineering/11-build-cache) for cache keys and invalidation. Source: `src/codegen/src/detail/generator/fragment_cache.cpp`, `src/cli/src/commands/build/build.cpp` and `src/std/console/native.hpp`.
