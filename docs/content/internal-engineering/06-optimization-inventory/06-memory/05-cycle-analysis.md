---
title: "Cycle analysis and collection"
---

## Cycles and reachability

1. **Provable islands are reclaimed automatically.** At compile time, the compiler builds the whole-program strong-reference graph (class fields, inherited statics, arrays, collections, unions, closures at the type level) and computes strongly connected components. A component of size > 1, or a class with a self-edge, is **cycle-capable**; a class is **collector-eligible** only when every strong edge is a walkable handle (a direct class handle or an optional of one) to another eligible class, and no edge is opaque (an interface the compiler cannot enumerate, a type parameter, an opaque object field, a `ConcurrentMap` payload).
2. **Unsupported owning cycles can produce CP3401.** The diagnostic identifies a cycle whose fields the collector cannot walk. Ordinary class references remain owning references, so keeping a child alive also preserves any parent it owns.

The collector uses thread-local trial deletion. A surviving `CycleRef` release queues a suspect. External owners preserve their targets and the candidates reachable along strong edges. Other islands in the same batch can still be reclaimed. The live scan reuses the candidate workspace. Each pass clears trial counts on surviving controls, and the collector keeps control blocks alive while it destroys the collected members. [Bacon and Rajan’s cycle-collection paper](https://citeseerx.ist.psu.edu/document?doi=bbc24d224416a66bb0431194a85ea9139bd18ce6&repid=rep1&type=pdf)

The runtime slices candidate visitation using a 4,096-node limit and a 200 µs clock check. A move or release that invalidates a paused trial causes the collector to retry from fresh counts. A destroyed candidate's control block stays available until that snapshot is discarded. Ordinary posted tasks and timers offer a collection point after microtasks drain, and the main run loop does the same after external callbacks return. The idle loop can continue a paused trial before it waits. Preparing candidates, finding survivors, and destroying objects still need separate budgeting. The final drain runs to completion without polling the tick clock.

The event pump caches the collector pointer for one invocation of the loop. The first queued suspect activates it. This keeps the acyclic callback path free of per-callback thread-local lookups.

In a separate ten-pair runtime probe with identical node layouts, one million strong islands took 462.6 ms and 5.21 MiB, while the explicit-weak back-link variant took 218.2 ms and 4.92 MiB. Both released two million objects. The proposed 3% overhead target remains open.

If a suspect's last strong reference goes away between trials, the runtime removes it from the queue immediately. The control block can then be freed as soon as its weak observers are gone. A paused trial retains its existing queue ownership until it can resume safely.

## Control-block and collection costs

The generated control block stores the concrete type stamp and visitor. A bounded thread-local free list reuses same-specialization control blocks after destruction. An already queued surviving suspect with zero trial count can return after updating its count. The suspect enqueue and no-work collection check inline their common paths. Expired suspects unlink promptly when a trial does not retain them.

Source: `src/sema/src/checks/class/cycle_analysis.cpp` and `src/runtime/include/cp3/core/cycle.hpp`.

## Recursive records built from older children

A recursive field can form a tree or a directed acyclic graph (DAG). If every edge points to a child that already existed when the parent was constructed, following edges strictly decreases allocation age. A cycle is impossible, even when two parents share a child.

For a single private, thread-confined class, `src/codegen/src/support/class/construction_dag.cpp` checks the constructor and every use in the unit. The constructor may only assign parameters directly to fields. The emitter can [move a single-use child handle into its field](./03-lifetime-and-last-use.md#moving-constructor-parameters-into-fields). The compiler accepts a limited set of expressions and calls. It keeps cycle collection for unrecognized uses, including writes through aliases, reference parameters, callbacks and constructor reentry. The existing weak-reference, worker and export checks still apply.

Proven records use `LocalRef` and allocate directly through the application's allocator. On last release, the generated `cp3_dag_release` visitor detaches owning fields. A child joins the worklist only when its last owner disappears. The runtime reuses the dead reference count for the next pointer. The worklist belongs to one release operation, requires no additional heap allocation and keeps stack usage independent of graph depth. User-written recursive traversals still use the call stack.

The six constructor-graph checks in `tests/areas/executions/cases/memory/methods/constructor-graph/` cover sharing, a 100,000-node chain and four collector fallbacks. Check generated factories as well as output. The shared and deep cases should emit `makeLocalTypedRef` and the other four should emit `makeCycleRef`. The runtime driver in `src/runtime/tests/cycle_test.cpp` checks live counts after releasing duplicate edges and an independently held leaf.

The same construction proof lets a [read-only traversal borrow child fields](./02-alias-and-borrow-analysis.md#child-fields-in-read-only-traversals). A reader that reassigns its parent parameter can still use the DAG representation. It keeps an owning copy of the child across that reassignment.

### Windows x64 measurements

The baseline compiler used source snapshot `0acfed60`. Both compilers built the unchanged Binary Trees applications with Clang 23.1.4, `-O3`, LTO and native CPU targeting. Each workload ran on one logical processor with one warmup pair and alternating process order. The table gives median elapsed time including startup and median peak working set. Every run checked the exit code, empty stderr and expected output.

| Workload | Pairs | Time before → after | Peak MiB before → after |
| --- | ---: | ---: | ---: |
| Custom Binary Trees | 25 | 33.25 → 23.10 ms | 8.41 → 6.28 |
| Benchmarks Game depth 10 | 41 | 24.41 → 23.45 ms | 10.56 → 10.30 |
| Benchmarks Game depth 16 | 15 | 321.98 → 191.42 ms | 30.55 → 18.25 |

Depth 10 is sensitive to process startup. Depth 16 is an intermediate workload. The official depth 21 and other platforms remain unmeasured. A separate 500,000-node chain overflowed the baseline stack during release and completed with iterative release.
