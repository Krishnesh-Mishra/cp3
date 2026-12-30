---
title: "Numeric fast paths"
---

The loop and call chapters explain the proof and generated forms underlying numeric optimizations.

## Exact integer arithmetic in loops

Range and induction proofs specialize arithmetic. See [Range and induction-variable analysis](./07-loops-and-arithmetic/01-range-and-induction.md).

## Widening sums over growable arrays

When a range check proves that every partial sum fits, the generated reduction can use SIMD. Otherwise, checked addition runs in source order. See [SIMD and reduction loops](./07-loops-and-arithmetic/04-vectorization.md).

## Exact dot products

When every product and partial sum fits exactly in `f64`, a guarded loop can regroup the additions. See [Exact dot products](./07-loops-and-arithmetic/04-vectorization.md#exact-dot-products).

## Numeric callback fusion

Eligible numeric map, filter and reduce callbacks run in one traversal without creating intermediate arrays, with errors reported in eager phase order. See [Loop fusion and source streaming](./07-loops-and-arithmetic/03-fusion-and-streaming.md).

## Callback monomorphization

Concrete inline arrows allow templated calls. See [Callback and generic specialization](./08-functions-and-calls/02-callbacks-and-generics.md).

## Checked floating-point input

The CLI enables `fast_float` when generated code calls `floatingFromText` and the SDK includes the backend header. Otherwise the checked runtime uses `std::strtod`. Both paths parse to `double` before narrowing to `f32`, preserving both rounding steps.

Under round-to-nearest, `fast_float` handles input that starts with a digit or decimal point after whitespace and an optional sign. It must consume the entire trimmed input without error and return a nonzero value. For all other cases, including hexadecimal text, partial matches, zero, underflow and other rounding modes, `std::strtod` parses the original text. The runtime checks full consumption before reporting underflow and rejects non-finite results. The passing `types-decimal-input` execution case covers rounding, malformed suffixes and range errors.

## Checked integer input

For base 10, `std::from_chars` reads the initial digits into an unsigned 64-bit magnitude. On success the checked parser resumes at the first unconsumed byte to handle separators, whitespace and invalid suffixes. If no digits match or the magnitude overflows, the 128-bit parser starts at the original digit position. Other bases use that parser throughout. The passing `types-integer-input` execution case covers signed and unsigned limits, separators, malformed suffixes and a valid `u128` value above the 64-bit limit.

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
