---
title: "Loop fusion and source streaming"
---

Loop fusion combines traversals whose intermediate results need not be materialized when observable operation order can be preserved.

## Numeric callback fusion

Eligible pure numeric `map`/`filter`/`reduce` sequences run in one loop without materializing the intermediate arrays. The seed must be safe to read before the loop, callbacks must be pure numeric, and if a callback throws, the first error in eager phase order is preserved — the fused order is observably the staged order. A proven single-use counted source feeds the same pipeline directly ([Counted-source streaming](#counted-source-streaming)).

## Counted-source streaming

For an eligible top-level native `i64` range, the compiler passes the original bounds directly to the fused pipeline. The matcher requires an empty `const` array, a declared `let` counter, a strict comparison against an immutable bound, one push of the current index, and an increment by one. The immediately following initializer must use the array as its only pipeline input. A second observation of the array, an alias, or a pipeline callback outside the existing purity rules keeps the materialized path.

The compiler still leaves the counter at its final value. An initially empty range keeps the original value. The runtime uses the same phase-order logic for ranges and arrays, so a later `map` failure takes precedence over an earlier interleaved `filter` or `reduce` failure, as it would in separate eager passes.

In ten paired Windows release runs, `closure-capture` fell from 86.9 to 47.1 ms and peak RSS from 83.4 to 6.9 MiB. This optimization covers a strict top-level shape. Function-local sources and other loop shapes still use the ordinary array representation.

Source: `src/language/arrays/codegen_methods.cpp` and `src/codegen/src/emit/decl/program.cpp`.
