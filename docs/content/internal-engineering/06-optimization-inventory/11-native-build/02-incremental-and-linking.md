---
title: "Incremental compilation and linking"
---

Independent native translation-unit jobs execute concurrently. The compiler's per-unit generated fragment cache reuses eligible code generation records; incremental native builds reuse content-keyed objects and precompiled headers. Dependency, toolchain and profile identity participate in cache compatibility.

All application profiles emit separate C++ and object files that mirror the source modules, including modules shared with workers. A clean release compiles every unit. On an incremental build, a body-only edit can reuse other modules' objects when the shared generated header stays identical. Shared worker graphs bypass the generated fragment cache but still qualify for native object reuse.

For each runtime translation unit, `runtimeSourceHash` in `src/cli/src/pkg/cache/cache.cpp` follows literal quoted includes relative to the file containing each directive. It records each local header's canonical path and content hash once per unit, including nested headers. Public include roots retain their shared fingerprint.

For example, editing the private `runtime_ws.hpp` invalidates the objects for `runtime_ws.cpp`, `runtime_ws_client.cpp` and `runtime_ws_frames.cpp`. Unrelated runtime objects remain eligible for reuse. This keeps the client and server on the same declarations when a shared signature changes.

Each reusable unit fragment keeps its own guarded object and interface definitions. During program assembly, `appendProgramGlobals` in `src/codegen/src/emit/decl/program.cpp` compares complete blocks and emits the first occurrence of each distinct definition in source order. Forward declarations, unfamiliar text and different definitions with the same guard stay in place.

The generated program selects runtime and standard-library components according to use. Console printing alone does not require the Windows window-control source and GUI dependency; window-control calls select that component.

The compiler tracks `process.argv` and synchronous output separately across module fragments. An argument read selects `main(argc, argv)` and initializes the argument snapshot. Standard output, standard error and `process.exit(code)` select the output runtime. When these are the only process features used, the generated program includes `process_sync.hpp`. These operations alone require no event-loop drain. A mixed program using `process.nextTick` still runs queued callbacks after synchronous output.

A direct read of the built-in `process.argv[i]` uses `argvForRead()` to borrow the startup vector. The checked `arrayAt` lookup counts negative indices from the end and retains the usual bounds panic. `process.argv.length` also reads the snapshot directly. Taking `process.argv` as an array still produces an independent mutable copy. The CLI case `process-sync-lowering.json` checks both generated forms and reads `process.argv[-1]` after mutating the copy. The `args` fixture checks iteration over a saved array.

The native build selects `runtime_info.cpp` when generated code calls the process helpers for `cwd`, `chdir`, `pid`, `ppid`, `uptime`, `hrtime` or `memoryUsage`. These probes call libuv directly. The separate `uv_loop.cpp` bridge is selected by the network, I/O or file-system headers. Process stdin and child readers post directly to the CP3 event loop.

Each unit records `readsRawStdin` and `stdinHistory` in bits 43 and 44 of its fragment mask. Program assembly combines both flags across cached and newly generated units. A cached import using `readAll()` therefore blocks [bounded stdin buffering](../10-async-and-io/04-network-and-files.md#raw-reads-from-regular-files) even if the entry unit reads only raw bytes. Incremental semantics epoch 16 invalidated records that lacked these flags.

## Windows runtime dependencies

When an SDK import library lacks a resolved runtime DLL, `src/cli/src/native/sdk/sdk_libs.cpp` asks `dlltool --identify-strict -I` for its exact name. The resolver validates the filename and library stem, then checks beside the archive and in the sibling `bin` directory for `lib` or `lib64`. If identification fails or the file is missing, the DLL list stays unchanged. The Windows probe in `native_projects_check.py` verifies that `libsample-1.dll` is skipped and only the requested `libsample-7.dll` is copied when present.

Windows x64 release builds can delay four optional `advapi32.dll` imports used by [mimalloc](../06-memory/04-reference-counting.md#allocation-reuse) for large pages and legacy randomness. This requires `ld.lld.exe` beside the compiler and the short import archive `libcp3_mi_advapi.a`. The system archive remains available for other APIs.

Programs without native bindings qualify. With bindings, `staticArchiveBindings` in `src/cli/src/commands/build/build_native.cpp` requires each SDK module to name at least one library and every name to resolve to a recorded static GNU `.a` archive. Import libraries (`.dll.a`), shared libraries, runtime DLLs, isolated runtimes and unresolved links keep ordinary linking.

The CLI case `mimalloc-release-startup` checks allocator initialization and application output. A large-page request produced the same unsupported-system warning and output with both link configurations.

See [Build cache and reuse](/internal-engineering/11-build-cache) for cache keys and invalidation. Source: `src/codegen/src/detail/generator/fragment_cache.cpp`, `src/cli/src/commands/build/build.cpp`, `src/std/console/native.hpp`, `src/std/process/codegen.cpp`, `src/std/process/native.hpp` and `src/cli/src/toolchain/runtime/util.cpp`.
