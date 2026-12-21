---
title: "Ownership and garbage collection"
---

Ordinary objects use reference counting. The compiler identifies class graphs eligible for trial deletion, which reclaims unreachable cycles at event-loop safe points.

## LocalRef: non-atomic counting

Eligible classes can use non-atomic counts and compact handle layouts. See [Reference counting and allocation pools](./06-memory/04-reference-counting.md).

## Cycles and reachability

Type classification selects eligible types for runtime trial deletion. See [Cycle analysis and collection](./06-memory/05-cycle-analysis.md).

## Closure captures and lifetime extension

Captures can extend lifetime through shared cells or copied values. See [Lifetime and last-use analysis](./06-memory/03-lifetime-and-last-use.md).

## Array storage behind a reference

Array aliases share storage; eligible private storage uses specialized layouts. See [Array representations](./06-memory/06-array-representations.md).

## The three mechanisms

See [Memory and ownership](./06-memory/index.md).

## Values versus references

See [Reference counting and allocation pools](./06-memory/04-reference-counting.md).

## Model exclusions

See [Optimization decisions](./decisions.md).

## Inspecting the model

See [Verification and measurements](./12-verification-and-measurements.md).

## Allocation and ownership performance

See [Memory and ownership](./06-memory/index.md).

## Related pages

See [Memory and ownership](./06-memory/index.md).
