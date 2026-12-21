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
