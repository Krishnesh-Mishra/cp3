---
title: Numeric fast paths
---
Numeric-heavy CP3 code can avoid three costs at once: the generic `f64` representation, per-operation range checks that cannot fail, and temporary strings or arrays built only to be consumed. Each mechanism below is proof-gated like the rest of this chapter — when its proof succeeds the fast spelling is emitted, and when it fails the ordinary checked or double-precision path runs unchanged. The governing rules are stated in the [chapter index](./index.md).

## Exact integer arithmetic in loops

Eligible pure functions and bounded entry loops use exact `int64_t` arithmetic under a guard: when the arguments and every intermediate are exactly representable, the integer body is used; otherwise the ordinary double body replays, preserving `f64` boundary behavior (including negative zero). Proven entry-body counters additionally promote to `int64` loop emission at the loop level, so counter increments, comparisons, and index arithmetic do not convert through `double` per iteration. See [Compiler performance work](../01-compiler-design.md#compiler-performance-work) for the entry-body summary.

## Checked native arithmetic

Native `add`, `subtract`, and `multiply` use compiler overflow intrinsics on Clang and GCC; division and remainder keep explicit traps or defined edge-case results. The fast form is therefore never a different semantics — it is the same check, spelled with the instruction the compiler asked for. Native array literals and `join` preserve integer precision through the same paths. The `i64`/`u64` → `double` conversion check (`parseTo<f64>`) likewise uses plain 64-bit range compares against ±2⁵³ instead of 128-bit compares — same admission set, cheaper and range-elidable.

## Widening sums over growable arrays

For a regular integer array, a single-statement `for...of` loop can sum elements explicitly widened with `parseTo<T>`. The compiler also accepts a same-width bitwise operation with an invariant scalar before the conversion. The runtime checks the array length and the accumulator's distance from its limits against the full element range. When every prefix fits, Clang can vectorize the sum. Otherwise, checked addition runs in source order and leaves the last successful sum visible to a catch handler. Other loop bodies and conversions use the ordinary lowering.

In 12 paired Windows x64 release runs with Clang 23.1.4, `sum-array` went from 46.82 to 38.67 ms, and a growable `u16[]` sum probe went from 60.83 to 30.16 ms. Output matched in every pair. Peak working set was effectively unchanged in both. The generated `i32[]` loop contains AVX2 instructions on the measured host.

## Numeric callback fusion

Eligible pure numeric `map`/`filter`/`reduce` sequences run in one loop without materializing the intermediate arrays. The seed must be safe to read before the loop, callbacks must be pure numeric, and if a callback throws, the first error in eager phase order is preserved — the fused order is observably the staged order. A proven single-use counted source feeds the same pipeline directly ([Counted-source streaming](./05-collections-and-text.md#counted-source-streaming)).

## Guarded byte reads

`parseTo<N>(s.charCodeAt(k))` compiles to a guarded direct byte read when the index path is proven integral, instead of the general checked `charCodeAt` lowering. The guard is part of the emitted code: an out-of-range index takes the ordinary checked path, so the parse result and its failure behavior are identical either way. When `N`'s range covers `[0, 255]` (every native integer except `i8`), the in-range arm converts the byte with a plain `static_cast` instead of the `checked::narrow` floating-point checks; the out-of-range arm keeps `narrow`, so failure behavior is bit-for-bit. On `hash-string-int` this took the median from 117 ms to 56 ms.

## Const-index appends

Appending a byte whose index is a compile-time constant — `s.append(t.charAt(c))` and the `s += t.charAt(c)` form — emits a direct byte append instead of materializing a one-character temporary string per iteration. This is the shape of byte-at-a-time string builders in parsers and hash loops. On `hash-string-int` the append fast paths, together with the reservation and borrowing work in [Escape analysis](./01-escape-analysis.md), brought the median from 143 ms to roughly 65 ms on this host (single-host, noisy; treat as directional).

## Callback monomorphization

A function parameter typed as a plain function (`cmp: (a: i32, b: i32) => bool`) ordinarily lowers to a by-value `std::function`, so every call through it is a type-erased indirect call the optimizer cannot inline (~7M of them in a hand-rolled sort). When a whole-unit proof shows every call site passes an inline arrow for that position — or forwards an already-admitted parameter in its own frame, which covers recursion and helper forwarding — and every use of the parameter is a direct call or such a forwarding, the function is emitted as a template over that parameter instead: the arrow's concrete closure type deduces at the call site and calls through it inline. Any other use (stored, returned, passed a variable or member value, called through a spread) disqualifies the whole function back to `std::function`, bit-for-bit. Listener-shaped (boxed) parameters are never admitted.

## Text kernels

ASCII case mapping uses an AVX2 path when the target supports it, with the scalar path otherwise — same bytes in, same bytes out, by construction. String searches from an offset skip the already-scanned prefix, and immediate searches on borrowed substrings are covered in [Collection and text performance](./05-collections-and-text.md).

## Narrow, divisor, and access fast paths

Native narrow-type conversions, constant-divisor division/remainder, and direct array-access spellings each carry fast forms that engage only under their individual proofs (range, divisor constancy, snapshot or bounds evidence). Shapes outside a proof keep the general checked lowering; there is no global "unsafe arithmetic" mode anywhere in the generator.
