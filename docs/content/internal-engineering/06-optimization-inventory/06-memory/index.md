---
title: "Memory and ownership"
---

Memory optimizations reduce allocations, ownership traffic and storage size under proofs that preserve observable behavior. Managed ownership and selective cycle collection govern objects that require them.

## Contents

- [Escape analysis and stack storage](./01-escape-and-stack-storage.md) — allocation sites and direct local storage
- [Alias and borrow analysis](./02-alias-and-borrow-analysis.md) — binding identity, borrowed slots and parameters
- [Lifetime and last-use analysis](./03-lifetime-and-last-use.md) — ownership moves, shortened scopes and declaration sinking
- [Reference counting and allocation pools](./04-reference-counting.md) — handle representations and bounded reuse
- [Cycle analysis and collection](./05-cycle-analysis.md) — type classification and collection costs
- [Array representations](./06-array-representations.md) — contiguous values, fixed storage and byte storage
