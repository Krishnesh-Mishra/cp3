---
title: Compiler optimization and guarantees
---
**Optimization** means making the finished program faster or smaller *without changing program behaviour*. This page describes the two kinds of optimization CP3 applies: optimization within the CP3-to-C++ translation, and optimization performed by the C++ compiler, which the build profiles enable (see [Build profiles and PGO](/cli-and-compiler/11-build-profiles-and-pgo)).

This page is the staged account: at which stage each proof is applied, what changes in the generated C++ when the proof succeeds, and where the boundary with Clang-applied optimization lies. The [optimization inventory](./06-optimization-inventory.md) is the index of implemented mechanisms, their recorded limits, and their measurements; a mechanism is listed there once it is implemented, and the conditions under which it runs are stated here and on the chapter page that owns it.

The governing rule is as follows: **CP3 optimizes only what it can prove, and retains the ordinary checked path when it cannot.** If a proof fails, the safe version runs, without speedup.

## Part 1: optimization during translation

These optimizations occur during translation from CP3 to C++. They are not controlled directly; they are influenced only by writing code in forms that satisfy the required proofs.

| Optimization | Effect | Required proof |
| --- | --- | --- |
| Reserved capacity on proven append loops | A loop that pushes into one array with a known bound can reserve room up front instead of regrowing the array repeatedly. `push` behaviour and `length` are unchanged. | A recognized counter, bound, increment, and a single push site — otherwise no hint is emitted. The matcher resides in `src/codegen/src/emit/misc/push_reserve.cpp`. |
| Stack storage for proven-local objects (escape analysis) | Short-lived objects whose lifetime the compiler can prove stays inside one function may live directly on the stack instead of through managed references. | Constructor and use-shape proofs in `src/codegen/src/support/core/escape_analysis.cpp`; any unsupported construct keeps the ordinary representation. |
| Non-atomic reference counts (`LocalRef`) | Eligible classes use a cheaper ownership count with identical aliasing and destruction behaviour. | A unit-wide safety scan (thread or worker exposure, interfaces, exports, worker options, or any inheritance in the unit reverts the whole unit to the standard counting), plus per-class exclusions: an exported, generic, inheriting, or implementing class, a cycle-collector class, a weak-targeted or weak-declaring class, and a class with a method returning its own type retain the standard counting. A weak target with no nominal class reinstates the unit-wide gate. |
| Counted-loop reserve upper bounds | Conditional pushes in a recognized loop may reserve an upper-bound capacity. The hint never changes `length`. | The same loop-shape proof plus a provable bound. A native-integer remainder test can tighten the bound to the matching multiples. |
| Counted collection-fill reserve | A counted loop that inserts into a `Map` or `Set` can reserve capacity once instead of growing the collection repeatedly. | A native-integer counter of at most 64 bits, a literal or constant bound of at least 128, a single insert call followed by a unit increment, and a receiver that is not a captured cell. Otherwise no hint is emitted. |

These are *proof-gated optimizations*: when the proof succeeds the optimized form is emitted; when it fails the normal form is emitted. Source code is unchanged in either case, which is why generated C++ is the sole evidence of the selected form (see [Verification of build optimizations](#verification-of-build-optimizations)).

## Part 2: optimization by the C++ compiler

All optimizations enabled by the profiles, including `-O3`, link-time optimization (LTO: optimization across files at link time), `-march=native` (instructions for the processor of the current machine), loop unrolling, `-fno-math-errno`, and profile-guided optimization (PGO), are applied by **Clang to the generated C++**, not by CP3 to the source. CP3 supplies conforming C++ and the appropriate flags; the flags, defaults, and opt-outs (`--no-lto`, `--no-native`, …) are described in [Build profiles and PGO](/cli-and-compiler/11-build-profiles-and-pgo), and the profile table itself is summarized in [Compiler design](./01-compiler-design.md).

The distinction between the two parts is significant: Part 1 changes *the generated C++*; Part 2 changes *the processing that Clang applies to that C++*. Poor performance may originate in either layer, and the corrective action differs.

## Excluded transformations

- **No garbage collector is ever inserted**, and no pass waits for one. Memory follows CP3's ownership rules; optimization never changes who owns what.
- **No allocation is promised stack storage.** "Local variable" describes scope, not placement. Escape analysis *may* place a proven-local object on the stack; it never guarantees it.
- **No semantic rewriting to improve a benchmark result.** An unproven transformation is not applied. Correct behaviour takes precedence over speed.

## Verification of build optimizations

1. Build with `--show-runtime` (alias `--show`) and read the generated code under `.cp3/build/` (plus the mirrored runtime sources in `.cp3/build/_runtime/`). A proven-local object appears as a direct local, not a handle; a reserve hint appears before its loop. See [Generated C++ inspection](/cli-and-compiler/10-generated-cpp-inspection).
2. For machine-level questions ("was that loop vectorized?"), request a Clang optimization report *on the generated file* and confirm that it names the loop in question. A report concerning runtime internals is not evidence concerning program code.
3. Compare equivalent conditions: same profile, same toolchain, same machine, repeated runs. The best single run is not a median, and a median is not proof.

## Profile selection

- Routine editing: the default incremental profile (`cp3c run`), with cached rebuilds.
- Distribution and benchmarks: `cp3c build` (release).
- Debugging with symbols: `--debug`.

Fix the profile before comparing any two timings; mixing profiles invalidates the comparison. All flags are described in [Build profiles and PGO](/cli-and-compiler/11-build-profiles-and-pgo). Measurement requirements are given in [Tests and verification](/cli-and-compiler/08-tests-and-verification).

## Escape analysis model

If the compiler can prove that an object lifetime never leaves the frame that created it, the object may omit the usual reference machinery entirely; all other objects remain on the managed path. That statement constitutes the complete user-visible model. The full mechanism is described in [Escape analysis](./03-escape-analysis.md), and the design that excludes a garbage collector is described in [No garbage collector](./02-no-garbage-collector.md); neither is repeated here.

## Related pages

- [Escape analysis](./03-escape-analysis.md)
- [No garbage collector](./02-no-garbage-collector.md)
- [Optimization inventory](./06-optimization-inventory.md)
- [Compiler design](./01-compiler-design.md)
- [Build profiles and PGO](/cli-and-compiler/11-build-profiles-and-pgo)
- [Generated C++ inspection](/cli-and-compiler/10-generated-cpp-inspection)
