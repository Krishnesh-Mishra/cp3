---
title: "SIMD and reduction loops"
---

SIMD (single instruction, multiple data) processes several elements with one machine instruction. A checked integer reduction can expose vectorizable native operations when the compiler and runtime establish that every prefix of the sum fits the accumulator.

## Widening sums over growable arrays

For a regular integer array, a single-statement `for...of` loop can sum elements explicitly widened with `parseTo<T>`. The compiler also accepts a same-width bitwise operation with an invariant scalar before the conversion. The runtime checks the array length and the accumulator's distance from its limits against the full element range. When every prefix fits, Clang can vectorize the sum. Otherwise, checked addition runs in source order and leaves the last successful sum visible to a catch handler. Other loop bodies and conversions use the ordinary lowering.

In 12 paired Windows x64 release runs with Clang 23.1.4, `sum-array` went from 46.82 to 38.67 ms, and a growable `u16[]` sum probe went from 60.83 to 30.16 ms. Output matched in every pair. Peak working set was effectively unchanged in both. Inspection found AVX2 instructions in the native code for the `i32[]` reduction on that host.

Clang selects target instructions for the generated reduction. Other loops retain their existing lowering and native optimization opportunities.

## Exact floating-point reductions

Some DataView and snapshot loops admit reassociation after a range and precision proof. For example, a known-length DataView reduction over a stable typed array can derive a bound from a proven element range and fractional precision. The bound limits the scaled magnitude of every partial sum to the range exactly representable in `f64`. Only admitted exact reductions receive the reassociation and vectorization hints. DataView's direct-load proof and the reassociation proof are separate.

Source: `src/language/arrays/codegen_methods.cpp` and `src/runtime/include/cp3/core/checked.hpp` for widening sums. See `src/codegen/src/emit/control/control.cpp` and `src/codegen/src/support/core/escape_analysis.cpp` for exact reductions.

### Exact dot products

The compiler recognizes a two-statement `while` loop that assigns `sum = sum + left[i] * right[i]` to an uncaptured `f64` accumulator and advances a native integer counter by one. The counter must be at least 32 bits wide. Each read must match a separate read-only array snapshot. A fixed base can accompany the index when the snapshot permits it.

For a proven trip count `N` from 1 through one billion, the compiler bounds the absolute values of the integral elements in each array by `A` and `B`. It checks `N × A × B ≤ 2^53` by dividing the budget in integers. This bounds every product and every subset sum, including partial sums in vector lanes. All are exactly representable in `f64`, so regrouping preserves the result.

The proof requires constant array bindings and tracked writes. A retained `fill` result can expose an alias, so it disqualifies the proof. A strict upper bound alone establishes a nonnegative counter range only for unsigned integers. The compiler uses that range only for a direct first write in the loop body.

On each entry, the raw-pointer path checks both snapshot bounds, the actual trip limit for a folded expression, a zero counter and a positive-zero seed. Only this path enables Clang reassociation. A failed proof or guard keeps additions in source order.

All five CLI cases passed with `.\cp3dev.cmd test cli -- --command-filter numeric-dot`. They check the exact loop and the absence of reassociation for excessive product magnitude, fractions, a retained `fill` alias and a write using a signed counter. The `typed-arrays` and `perf-array` execution cases also passed. The former checks folded bases, a tail, re-entry with a nonzero seed or index and cancellation after an inexact product sum.
