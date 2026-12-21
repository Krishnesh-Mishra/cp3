---
title: "Incremental compilation and linking"
---

Independent native translation-unit jobs execute concurrently. The compiler's per-unit generated fragment cache reuses eligible code generation records; incremental native builds reuse content-keyed objects and precompiled headers. Dependency, toolchain and profile identity participate in cache compatibility.

The generated program selects runtime and standard-library components according to use. Console printing alone does not require the Windows window-control source and GUI dependency; window-control calls select that component.

See [Build cache and reuse](/internal-engineering/11-build-cache) for cache keys and invalidation. Source: `src/codegen/src/detail/generator/fragment_cache.cpp`, `src/cli/src/commands/build/build.cpp` and `src/std/console/native.hpp`.
