---
title: "Verification and measurements"
---

## Verification of build optimizations

1. Build with `--show-runtime` (alias `--show`) and read the generated code under `.cp3/build/` (plus the mirrored runtime sources in `.cp3/build/_runtime/`). A proven-local object appears as a direct local, not a handle; a reserve hint appears before its loop. See [Generated C++ inspection](/cli-and-compiler/10-generated-cpp-inspection).
2. For machine-level questions ("was that loop vectorized?"), request a Clang optimization report *on the generated file* and confirm that it names the loop in question. A report concerning runtime internals is not evidence concerning program code.
3. Compare equivalent conditions: same profile, same toolchain, same machine, repeated runs — and re-run the neighboring workloads the change could plausibly affect.

Profile selection: routine editing uses the default incremental profile (`cp3c run`); distribution and benchmarks use `cp3c build` (release); debugging with symbols uses `--debug`. Fix the profile before comparing any two timings. Measurement requirements are given in [Tests and verification](/cli-and-compiler/08-tests-and-verification).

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

Update the relevant page in this chapter when an optimization lands: a mechanism belongs to the area page that owns its proof (escape analysis, async, ownership, numeric, collections), and the applicable decision record. Keep pending candidates in the repository roadmap and record rejected designs and measurements in the [decision log](https://github.com/Krishnesh-Mishra/cp3/blob/master/docs/.rough/DECISIONS.md#rejected-optimization-proposals).
