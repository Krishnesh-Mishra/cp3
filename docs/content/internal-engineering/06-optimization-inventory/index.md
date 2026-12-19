---
title: Optimization inventory
---
This chapter is the single home for CP3's optimization mechanisms: what is implemented, the proof that permits it, what falls back when the proof fails, and where the measurements are recorded. Consult it before proposing a compiler, runtime, or toolchain optimization — if a mechanism is already listed here, extend its proof rather than re-deriving it; if a design was rejected, the reason is recorded in the [decision log](https://github.com/Krishnesh-Mishra/cp3/blob/master/docs/.rough/DECISIONS.md#rejected-optimization-proposals). The implementation detail lives on the area pages below; [escape analysis](./01-escape-analysis.md), [ownership and garbage collection](./03-ownership-and-garbage-collection.md), and [runtime libraries](../05-runtime-libraries.md) describe their mechanisms in full. **Optimization** means making the finished program faster or smaller *without changing program behaviour*, and CP3 applies it in two places: during CP3-to-C++ translation (this chapter), and inside Clang's processing of the generated C++ under the build profiles ([Build profiles and PGO](/cli-and-compiler/11-build-profiles-and-pgo)).

See [Optimization decisions](./decisions.md) for the reviewed analyses and transformations, their source evidence, and why broader forms are not applied.

## The rules every optimization here obeys

1. **Proof-gated and fail-closed.** CP3 optimizes only what it can prove, and retains the ordinary checked path when it cannot. If a proof fails, the safe version runs, without speedup. Source code is unchanged in either case, which is why generated C++ is the sole evidence of the selected form.
2. **No workload pattern-matching.** A transformation must be sound for every input its proof accepts and useful beyond the benchmark that motivated it. Recognizing a specific program shape to reproduce a known result — or skipping real work whose answer was precomputed — is not an optimization and is never applied; an unproven transformation is not applied even when it would be faster.
3. **No collateral slowdowns by construction.** The fallback path's cost is part of the design: shapes a proof rejects must run the same code they ran before the optimization existed. When a change touches shared machinery (the event loop, snapshot dispatch, array storage), neighboring workloads are re-measured, not just the motivating one.
4. **Measured, with the oracle checked.** A claim here is backed by generated-code inspection and repeated timing against the expected output, per [Measurement notes](#measurement-notes). The best single run is not a median, and a median is not proof.

Excluded transformations, permanently: no garbage collector is ever inserted by an optimization; no allocation is promised stack storage (escape analysis *may* place a proven-local object on the stack, it never guarantees it); and ownership is never changed by an optimization — who owns what is a semantic property of the program, not a tuning knob.

## How optimization is staged

Part 1, during translation, is where this chapter's mechanisms live: each is a proof over the checked AST or the runtime state, applied before emission, changing the generated C++ when it succeeds ([Verification](#verification-of-build-optimizations)). Part 2 is performed by Clang on that generated C++ — `-O3`, link-time optimization, `-march=native`, loop unrolling, `-fno-math-errno`, and profile-guided optimization under the release profile — and is controlled by build flags, not by proofs in this chapter (see [Compiler design](../01-compiler-design.md) for the profile table). Poor performance may originate in either layer, and the corrective action differs: a missing proof is fixed in this chapter's machinery; a weak backend result is fixed by changing what evidence the generated C++ gives Clang.

## Chapter pages

| Page | Mechanisms |
| --- | --- |
| [Escape analysis](./01-escape-analysis.md) | Stack objects and value arrays, borrowed parameters, snapshot gates and loop versioning, rolling DP rows, reserve hints, fixed-size stack arrays |
| [Async and promises](./02-async-and-promises.md) | The one-loop-per-thread model, promise-state layout, unhandled-rejection registry, timer/microtask rings, fetch connection pooling |
| [Ownership and garbage collection](./03-ownership-and-garbage-collection.md) | `Ref`/`LocalRef`/`CycleRef`, non-atomic ownership gates, `OptionalHandle` spellings, trial deletion |
| [Numeric fast paths](./04-numeric-fast-paths.md) | Exact-integer loop arithmetic, checked intrinsics, callback fusion, guarded byte reads, const-index appends |
| [Collection and text performance](./05-collections-and-text.md) | Inline array storage, dense Map/Set tables, counted-source streaming, string self-append, codec kernels |

## Verification of build optimizations

1. Build with `--show-runtime` (alias `--show`) and read the generated code under `.cp3/build/` (plus the mirrored runtime sources in `.cp3/build/_runtime/`). A proven-local object appears as a direct local, not a handle; a reserve hint appears before its loop. See [Generated C++ inspection](/cli-and-compiler/10-generated-cpp-inspection).
2. For machine-level questions ("was that loop vectorized?"), request a Clang optimization report *on the generated file* and confirm that it names the loop in question. A report concerning runtime internals is not evidence concerning program code.
3. Compare equivalent conditions: same profile, same toolchain, same machine, repeated runs — and re-run the neighboring workloads the change could plausibly affect.

Profile selection: routine editing uses the default incremental profile (`cp3c run`); distribution and benchmarks use `cp3c build` (release); debugging with symbols uses `--debug`. Fix the profile before comparing any two timings. Measurement requirements are given in [Tests and verification](/cli-and-compiler/08-tests-and-verification).

## Compiler and toolchain

| Mechanism | Current scope | Where to start |
| --- | --- | --- |
| Direct stack storage and borrowed calls | Proven-local classes and arrays can use direct storage. Supported read-only uses and borrowed call parameters avoid temporary ownership handles. Array-element and field reads can bind by reference under a whole-unit or region-scoped proof, avoiding handle copies for nested-array elements and tree-node fields. Function-typed parameters proven to receive only inline arrows are monomorphized as templates so callbacks inline. Unsupported aliases, captures, dispatch, or escapes use managed references. | `src/codegen/src/support/core/escape_analysis.cpp`, `src/codegen/src/support/core/array_refs.cpp` |
| Snapshot gate versioning | When one branch establishes every snapshot gate, the loop is emitted twice: a gate-proven copy whose snapshot reads are raw, and the ordinary gated copy unchanged. Skipped for fast/DataView scopes, rolling loops, int64-counter loops, and large bodies. | [Escape analysis](./01-escape-analysis.md#snapshot-gates-and-loop-versioning) |
| Rolling DP rows | Proven `H x W` DP tables shrink to two rows with checked-accessor index rewrites; invariant signs are proven by constant evaluation or a whole-unit element-range proof. Unclassifiable uses reject the plan. | [Escape analysis](./01-escape-analysis.md#rolling-rows-for-dynamic-programming-tables) |
| Fixed-size stack arrays | Proven fixed-size locals use `std::array<E, N>` stack storage with byte-budgeted inline capacity instead of a heap-backed array object. | [Escape analysis](./01-escape-analysis.md#fixed-size-local-arrays-on-the-stack) |
| Inline class arrays and read-only snapshots | A local array of fresh, eligible classes can store values contiguously. Read-only local bindings of scalar snapshots can outlive reallocation. A small closed set of interface implementations can use `std::variant` for eligible read-only calls, with checked indexing. | `src/codegen/src/support/core/escape_analysis.cpp` |
| Non-atomic ownership and selective cycle collection | `LocalRef` applies to eligible compilation units. Compile-time cycle classification selects the types that need trial deletion. Generated cycle objects keep their type stamp in the control block. Releasing a surviving queued suspect outside a trial needs only the count update. | [Ownership and garbage collection](./03-ownership-and-garbage-collection.md) |
| Capacity hints for arrays | Array builders reserve known sizes. Recognized counted pushes can reserve once, including mutually exclusive branches that push to the same receiver. Wider bound arithmetic and a capacity cap keep the hint from overflowing or reserving an arbitrary amount. | [Counted pushes](./01-escape-analysis.md#the-counted-push-reserve-hint) |
| Numeric callback fusion | Eligible pure numeric `map`/`filter`/`reduce` callbacks run in one loop. The seed must be safe to read before the loop. If a callback throws, it preserves the first error in eager phase order. | [Numeric fast paths](./04-numeric-fast-paths.md#numeric-callback-fusion) |
| Widening integer sums | Eligible `for...of` loops over growable arrays use a vectorizable sum after a bound proves every prefix fits. The fallback preserves overflow and the last successful accumulator value. | [Numeric fast paths](./04-numeric-fast-paths.md#widening-sums-over-growable-arrays) |
| Counted-source streaming | A proven single-use native `i64[]` populated by a strict counted loop feeds the fused pipeline directly. The final counter value and eager exception order are preserved. | [Collection and text performance](./05-collections-and-text.md#counted-source-streaming) |
| String self-append and native byte indexing | A proven self-append can reuse its destination buffer. Index checks use the integral subscript directly where possible. Append of a const-index `charAt` is a direct byte append; `parseTo<N>(s.charCodeAt(k))` is a guarded byte read. Indexed bytes retain `f64` arithmetic, and native lengths use `usize`. | [Numeric fast paths](./04-numeric-fast-paths.md) |
| Checked native arithmetic | Clang and GCC use overflow intrinsics for native add, subtract, and multiply. Explicit checks still cover division by zero and signed division overflow. Native array literals and `join` preserve integer precision. | `src/runtime/include/cp3/core/checked.hpp`, `src/language/typed-arrays/include/cp3/array_extras.hpp` |
| Exact `f64` fast paths | Supported functions and bounded entry loops use exact integer arithmetic where the guard or proof permits it. Ordinary double arithmetic handles other cases. | [Compiler performance work](../01-compiler-design.md#compiler-performance-work) |
| Console dependencies | The compiler selects the window-control source file only if the generated code uses `console.hide` or `console.show`. Printing alone no longer pulls in the Windows GUI library. Other imports may still require it. | `src/std/console/native.hpp`, `src/std/console/runtime_window.cpp` |
| Native build and link | Full distributions include a pinned Clang toolchain. Independent translation-unit jobs fan out within a build. Incremental builds use content-keyed object and precompiled-header caches. Release profiles use backend optimization and link-time optimization, with PGO when a profile is available. | `src/cli/src/commands/build/build.cpp`, [Build profiles](/cli-and-compiler/11-build-profiles-and-pgo), [Build cache and reuse](../11-build-cache/index.md) |

## Runtime and standard library

| Area | Implemented mechanisms | Where to start |
| --- | --- | --- |
| Allocation and arrays | mimalloc backs compiler and generated program allocations on supported builds. Eligible numeric arrays store their first four elements inline and spill to a contiguous buffer. Stable default ascending sort can use counting sort on narrow native integer domains. | `src/runtime/include/cp3/core/array_storage.hpp`, `src/language/typed-arrays/include/cp3/array_sort.hpp` |
| Collections and worker messages | Dense hash tables use seeded XXH3 for Map/Set buckets. The standard-library `Queue` uses moodycamel. Worker ports use a bounded Rigtorp ring plus ordered FIFO spillover. oneTBB schedules supported numeric kernels and parallel sorting. | [Runtime libraries](../05-runtime-libraries.md) |
| Promises, timers, and events | `Promise.withResolvers()` returns plain state-handle callables (no type-erased dispatch on the resolve path). Timers gain an index when cancellation scans become costly. `EventEmitter` reuses listener snapshots between edits so emission preserves the current listener order even when a callback edits registrations. Console avoids creating unused promises for synchronous callbacks. Unhandled-rejection tracking is O(1); one state owns the rejection box, and the first continuation shares its metadata word with the list counters. | [Async and promises](./02-async-and-promises.md) |
| Buffer movement and construction | `Buffer.copy` clamps ranges before using an overlap-safe move, including between slices of the same backing store. `Buffer.from` copies string, Blob, or Buffer bytes into independently owned storage without an intermediate ordinary string; numeric CP3 arrays are converted element by element without staging a native vector. This does not turn explicit copies into aliasing views or change byte coercion. | `src/std/buffer/include/cp3/std/buffer.hpp` |
| Files, text, and codecs | Synchronous reads of seekable files fill the size-probed allocation directly. When more bytes are allowed, a one-byte probe avoids allocating 256 KiB of scratch just to discover EOF. A file that grew, or a virtual file advertising zero size but returning bytes, is still drained up to the requested limit; read errors remain errors. Non-seekable and oversized reads retain the streaming path; sync writes go straight from caller views. UTF-8 code-point scans skip runs of ASCII a word at a time. simdutf validates UTF-8 in text decoding and handles bulk Base64 conversions. Dragonbox supplies shortest round-trip digits for floating-point output. | `src/std/fs`, `src/std/string`, `src/std/text`, `src/std/data`, `src/runtime/src/core/runtime.cpp` |
| JSON, regex, and random numbers | simdjson and glaze back JSON parsing and writing. PCRE2 prepares JIT code for hot regex patterns and retains an interpreter fallback. `Math.random()` uses xoshiro256+ with a separate cryptographic random API in `std/crypto`. | [Runtime libraries](../05-runtime-libraries.md) |
| HTTP and WebSockets | The HTTP response path borrows payload bytes where their lifetime permits it. `fetch` pools plain-HTTP connections per origin (bounded idle cache, stale-connection retry for idempotent requests; streaming uploads and explicit `Connection: close` bypass the pool), reuses receive storage for response bodies, and writes request head+body as one two-buffer `uv_write` with zero body copies. WebSocket sends borrow payload buffers and mask directly into frames. Optional HTTP middleware uses streaming gzip, deflate, or Brotli encoders. | `src/std/network`, [Runtime libraries](../05-runtime-libraries.md) |

## Measurement notes

Use matching fixtures and compiler profiles, check every sample against the benchmark oracle, and record at least 10 repetitions per configuration. When startup noise is material, interleave old and new binaries on the same machine and report medians with spread and peak RSS. For a correctness bug, first reproduce it with a focused case and rerun that case after the fix. Include boundary values and the fallback path when changing an optimization’s eligibility.

Selected Windows release comparisons from ten interleaved runs per configuration are recorded here to distinguish measured wins from implementation claims. Some earlier benchmark-runner rows used five runs. Treat single-host measurements as directional and re-measure before quoting them elsewhere.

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
| One million two-node cycle islands | Independent reclamation and trial cleanup, runtime probe | 309.2 ms, 5.19 MiB | 293.5 ms, 5.18 MiB |
| One million two-node cycle islands | Mutation-safe trials and synchronous draining | 290.4 ms, 5.20 MiB | 287.7 ms, 5.18 MiB |
| 400,000 acyclic timers | Event-loop collection safe points | 69.1 ms, 4.93 MiB | 69.6 ms, 4.95 MiB |
| `template-format` | Fixed-size `std::array` stack spelling (`a5660c69`) | 52 ms | 26 ms |
| `dp-algorithms` | Rolling rows + element-range invariant proof (`f856e435`) | 42.5 ms | 22.2 ms |
| `embedding-cosine-search` | Snapshot gate loop-versioning (`f89068c5`) | 37.6 ms | 29.1 ms |
| `async-cancellation` | O(1) unhandled-rejection clearing (`17bf4002`) | 2002 ms | 646 ms |
| `hash-string-int` | Const-index appends, reserves, borrowing (`fa6708f1` et seq.) | 143 ms | ~65 ms |
| `promise-chain` | Side-boxed rejection reason (`d84a0892`) | 469 MiB peak RSS | 408 MiB peak RSS |
| `actor-mailbox` | Region-scoped borrowed element reads (`array_refs.cpp`) | 160 ms | 31 ms |

### Post-0.4.0 runtime changes

The baseline was v0.4.0 and the candidate ended at `5cd72ea1`. Ten interleaved pairs per workload on Windows x64 with Clang 23.1.4 followed two warm-up pairs. The times include startup. Each run matched the baseline output. Peak working set fell in all 17 tested workloads. The table shows selected medians for the combined changes.

| Workload | Time before → after | Peak MiB before → after | Faster pairs |
| --- | ---: | ---: | ---: |
| `hello-world` | 26.06 → 22.73 ms | 7.07 → 5.80 | 10/10 |
| `avl-tree` | 157.53 → 99.84 ms | 19.78 → 16.98 | 10/10 |
| `linked-list` | 168.30 → 137.25 ms | 53.76 → 44.76 | 8/10 |
| `promise-chain` | 578.12 → 558.76 ms | 253.14 → 221.75 | 10/10 |
| `async-cancellation` | 655.56 → 662.13 ms | 80.99 → 76.13 | 5/10 |

### Earlier comparisons

The checked arithmetic comparison also measured `compute-multi` at 53.9 ms before and 58.7 ms after on this host. The dedicated single-core fixture showed a larger change than the parallel fixture.

The earlier fused callback correctness fix moved `closure-capture` from 75.1 to 77.0 ms with a materialized source. Counted-source streaming reuses the same eager exception-order algorithm.

Update the relevant page in this chapter when an optimization lands: a mechanism belongs to the area page that owns its proof (escape analysis, async, ownership, numeric, collections), and its row in the tables above. Keep pending candidates in the repository roadmap and record rejected designs and measurements in the [decision log](https://github.com/Krishnesh-Mishra/cp3/blob/master/docs/.rough/DECISIONS.md#rejected-optimization-proposals).
