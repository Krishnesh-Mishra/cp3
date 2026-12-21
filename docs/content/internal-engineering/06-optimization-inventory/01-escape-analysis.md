---
title: "Escape analysis"
---

Escape analysis identifies values whose uses stay within a region. A proven-local class instance can live directly in a local C++ variable, avoiding its heap allocation and owning handle. Returning the instance or exposing it to an unknown caller can require managed storage.

## Proof procedure

Resolved bindings provide allocation-site and escape facts. See [Escape analysis and stack storage](./06-memory/01-escape-and-stack-storage.md).

## Borrowed array-element reads

A reference to a slot can avoid an owning copy. See [Alias and borrow analysis](./06-memory/02-alias-and-borrow-analysis.md).

## Thread-confined LocalRef

A unit gate selects non-atomic ownership. See [Reference counting and allocation pools](./06-memory/04-reference-counting.md).

## The counted-push reserve hint

Counted append loops may reserve capacity. See [Capacity and rolling storage](./07-loops-and-arithmetic/05-capacity-and-rolling-storage.md).

## Snapshot gates and loop versioning

Guarded loops can use raw stable pointers. See [Loop snapshots and bounds checks](./07-loops-and-arithmetic/02-snapshots-and-bounds.md).

## Rolling rows for dynamic-programming tables

Proved current/previous-row use can retain two rows. See [Capacity and rolling storage](./07-loops-and-arithmetic/05-capacity-and-rolling-storage.md).

## Fixed-size local arrays on the stack

Eligible bounded arrays can use direct fixed storage. See [Array representations](./06-memory/06-array-representations.md).

## Rationale

See [Escape analysis and stack storage](./06-memory/01-escape-and-stack-storage.md).

## Recognized candidate shapes

See [Escape analysis and stack storage](./06-memory/01-escape-and-stack-storage.md).

## Disqualifying conditions

See [Escape analysis and stack storage](./06-memory/01-escape-and-stack-storage.md).

## Coverage and remaining work

See [Optimization decisions](./decisions.md).

## Exclusions

See [Optimization decisions](./decisions.md).

## Verification procedure

See [Verification and measurements](./12-verification-and-measurements.md).

## Related pages

See [Memory and ownership](./06-memory/index.md).
