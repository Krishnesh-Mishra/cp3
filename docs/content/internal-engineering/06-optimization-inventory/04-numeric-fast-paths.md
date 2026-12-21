---
title: "Numeric fast paths"
---

The loop and call chapters explain the proof and generated forms underlying numeric optimizations.

## Exact integer arithmetic in loops

Range and induction proofs specialize arithmetic. See [Range and induction-variable analysis](./07-loops-and-arithmetic/01-range-and-induction.md).

## Widening sums over growable arrays

When a range check proves that every partial sum fits, the generated reduction can use SIMD. Otherwise, checked addition runs in source order. See [SIMD and reduction loops](./07-loops-and-arithmetic/04-vectorization.md).

## Numeric callback fusion

Eligible numeric map, filter and reduce callbacks run in one traversal without creating intermediate arrays, with errors reported in eager phase order. See [Loop fusion and source streaming](./07-loops-and-arithmetic/03-fusion-and-streaming.md).

## Callback monomorphization

Concrete inline arrows allow templated calls. See [Callback and generic specialization](./08-functions-and-calls/02-callbacks-and-generics.md).

## Text kernels

On an AVX2 target, the ASCII case-mapping kernel processes 32 bytes at a time. Scalar code handles the remaining bytes. See [String operations](./09-collections-and-text/02-string-operations.md).

## Checked native arithmetic

See [Range and induction-variable analysis](./07-loops-and-arithmetic/01-range-and-induction.md).

## Guarded byte reads

See [String operations](./09-collections-and-text/02-string-operations.md).

## Const-index appends

See [String operations](./09-collections-and-text/02-string-operations.md).

## Narrow, divisor, and access fast paths

See [Range and induction-variable analysis](./07-loops-and-arithmetic/01-range-and-induction.md).
