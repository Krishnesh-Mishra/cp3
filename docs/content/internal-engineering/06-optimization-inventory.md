---
title: Optimization inventory
---
# Optimization inventory

Look here before proposing a compiler, runtime, or toolchain optimization. The tables record implemented mechanisms and the conditions that let them run. The [escape analysis](./03-escape-analysis.md), [memory model](./02-no-garbage-collector.md), [runtime library](./05-runtime-libraries.md), and [build profile](../cli-and-compiler/11-build-profiles-and-pgo.md) pages describe the implementation in more detail.

For a topic's implemented scope and open work, see [compiler design](./01-compiler-design.md#compiler-performance-work), [allocation and ownership](./02-no-garbage-collector.md#allocation-and-ownership-performance), [escape analysis](./03-escape-analysis.md#coverage-and-remaining-work), [async and network performance](./04-async-non-blocking-io.md#runtime-performance-work), and [collection and text performance](./07-collection-and-text-performance.md).

## Compiler and toolchain

| Mechanism | Current scope | Where to start |
| --- | --- | --- |
| Direct stack storage and borrowed calls | Proven-local classes and arrays can use direct storage. Supported read-only uses and borrowed call parameters avoid temporary ownership handles. Unsupported aliases, captures, dispatch, or escapes use managed references. | `src/codegen/src/support/core/escape_analysis.cpp` |
| Inline class arrays and read-only snapshots | A local array of fresh, eligible classes can store values contiguously. Read-only local bindings of scalar snapshots can outlive reallocation. A small closed set of interface implementations can use `std::variant` for eligible read-only calls, with checked indexing. | `src/codegen/src/support/core/escape_analysis.cpp` |
| Non-atomic ownership and selective cycle collection | `LocalRef` applies to eligible compilation units. Compile-time cycle classification selects the types that need trial deletion. The cycle collector promptly unlinks expired pending candidates outside a paused trial. | [Memory model](./02-no-garbage-collector.md) |
| Capacity hints for arrays | Array builders reserve known sizes. Recognized counted pushes can reserve once, including mutually exclusive branches that push to the same receiver. Wider bound arithmetic and a capacity cap keep the hint from overflowing or reserving an arbitrary amount. | [Counted pushes](./03-escape-analysis.md#the-counted-push-reserve-hint) |
| Numeric callback fusion | Eligible pure numeric `map`/`filter`/`reduce` callbacks run in one loop. The seed must be safe to read before the loop. If a callback throws, it preserves the first error in eager phase order. | `src/language/arrays/codegen_methods.cpp`, `src/language/typed-arrays/include/cp3/array_extras.hpp` |
| Counted-source streaming | A proven single-use native `i64[]` populated by a strict counted loop feeds the fused pipeline directly. The final counter value and eager exception order are preserved. | [Collection and text performance](./07-collection-and-text-performance.md#counted-source-streaming) |
| String self-append and native byte indexing | A proven self-append can reuse its destination buffer. Index checks use the integral subscript directly where possible. Indexed bytes retain `number` arithmetic, and native lengths use `usize`. | `src/codegen/src/emit/control/assignment.cpp`, `src/std/string/include/cp3/std/string.hpp` |
| Checked native arithmetic | Clang and GCC use overflow intrinsics for native add, subtract, and multiply. Explicit checks still cover division by zero and signed division overflow. Native array literals and `join` preserve integer precision. | `src/runtime/include/cp3/core/checked.hpp`, `src/language/typed-arrays/include/cp3/array_extras.hpp` |
| Native build and link | Full distributions include a pinned Clang toolchain. Independent translation-unit jobs fan out within a build. Incremental builds use content-keyed object and precompiled-header caches. Release profiles use backend optimization and link-time optimization, with PGO when a profile is available. | `src/cli/src/commands/build/build.cpp`, [Build profiles](../cli-and-compiler/11-build-profiles-and-pgo.md) |

## Runtime and standard library

| Area | Implemented mechanisms | Where to start |
| --- | --- | --- |
| Allocation and arrays | mimalloc backs compiler and generated program allocations on supported builds. Eligible numeric arrays store their first four elements inline and spill to a contiguous buffer. Stable default ascending sort can use counting sort on narrow native integer domains. | `src/runtime/include/cp3/core/array_storage.hpp`, `src/language/typed-arrays/include/cp3/array_sort.hpp` |
| Collections and worker messages | Dense hash tables use seeded XXH3 for Map/Set buckets. The standard-library `Queue` uses moodycamel. Worker ports use a bounded Rigtorp ring plus ordered FIFO spillover. oneTBB schedules supported numeric kernels and parallel sorting. | [Runtime libraries](./05-runtime-libraries.md) |
| Promises, timers, and events | Function2 stores `Promise.withResolvers()` callbacks inline. Timers gain an index when cancellation scans become costly. `EventEmitter` reuses listener snapshots between edits so emission preserves the current listener order even when a callback edits registrations. Console avoids creating unused promises for synchronous callbacks. | `src/runtime/src/async/eventloop.cpp`, `src/runtime/include/cp3/async/emitter.hpp` |
| Files, text, and codecs | Large synchronous file reads use bulk I/O. UTF-8 code-point scans skip runs of ASCII a word at a time. simdutf validates UTF-8 in text decoding and handles bulk Base64 conversions. Dragonbox supplies shortest round-trip digits for floating-point output. | `src/std/fs`, `src/std/string`, `src/std/text`, `src/std/buffer`, `src/runtime/src/core/runtime.cpp` |
| JSON, regex, and random numbers | simdjson and glaze back JSON parsing and writing. PCRE2 prepares JIT code for hot regex patterns and retains an interpreter fallback. `Math.random()` uses xoshiro256+ with a separate cryptographic random API in `std/crypto`. | [Runtime libraries](./05-runtime-libraries.md) |
| HTTP and WebSockets | The HTTP response path borrows payload bytes where their lifetime permits it. `fetch` reuses receive storage for response bodies. WebSocket sends borrow payload buffers and mask directly into frames. Optional HTTP middleware uses streaming gzip, deflate, or Brotli encoders. | `src/std/network`, [Runtime libraries](./05-runtime-libraries.md) |

## Measurement notes

Use matching fixtures and compiler profiles, check every sample against the benchmark oracle, and record at least 10 repetitions per configuration. When startup noise is material, interleave old and new binaries on the same machine and report medians with spread and peak RSS. For a correctness bug, first reproduce it with a focused case and rerun that case after the fix. Include boundary values and the fallback path when changing an optimization’s eligibility.

Selected Windows release comparisons from ten interleaved runs per configuration are recorded here to distinguish measured wins from implementation claims. They describe this host and workload.

| Workload | Change | Before | After |
| --- | --- | ---: | ---: |
| `compute-single-int` | Checked add and subtract intrinsics (`46bf5601`) | 466.4 ms | 322.3 ms |
| `records` | Read-only indexed class snapshots (`660a5192`) | 52.1 ms | 29.9 ms |
| `binary-trees` with direct child references | Expired cycle-candidate cleanup (`e33bf09f`) | 133.5 ms, 151.6 MiB | 73.2 ms, 11.0 MiB |
| `binary-trees` | Combined collector change and fixture alignment with native peers (`03ca34b3`) | 334.5 ms | 66.5 ms |
| `interface-dispatch` | Inline concrete variants (`a7af554f`) | 309.4 ms | 157.7 ms |
| `interface-dispatch` | Counted reserve across exclusive branches (`579b8e13`) | 126.3 ms | 103.2 ms |
| `file-big` | Native length and byte-index lowering (`a3a45e0d`) | 460.1 ms | 368.2 ms |
| `closure-capture` | Counted-source streaming | 86.9 ms, 83.4 MiB | 47.1 ms, 6.9 MiB |
| `small-map-churn` | Demand-driven Map capacity | 67.5 ms | 44.5 ms |

The checked arithmetic comparison also measured `compute-multi` at 53.9 ms before and 58.7 ms after on this host. The dedicated single-core fixture showed a larger change than the parallel fixture.

### Evaluated approaches

- **`__builtin_panic`.** The project Clang toolchain rejects this spelling as an undeclared identifier. Checked operations use real runtime traps. Experiments with supported cold-path attributes are a separate roadmap item.
- **Inline owning references inside short arrays.** A two-slot prototype went from 341.3 to 345.9 ms on `binary-trees` and from 49.9 to 51.2 ms on `tree-walk` in ten interleaved runs. The prototype was dropped. Revisit with evidence from a different layout or workload.
- **Cold arithmetic diagnostic helper.** Preformatting overflow messages and moving the throw helper out of line went from 77.4 to 80.1 ms on `closure-capture` in ten interleaved runs. Peak RSS was effectively unchanged. The generated-code prototype was dropped. Benchmarks with frequent throws can evaluate the diagnostic path separately.
- **Fused callback exception order.** The earlier correctness fix moved `closure-capture` from 75.1 to 77.0 ms in a paired run. That experiment used the materialized source. Counted-source streaming reuses the same exception-order algorithm.

Add entries when a mechanism lands, with its eligibility, evidence, and any relevant negative trials. Record ideas still requiring implementation or evidence in the repository roadmap.
