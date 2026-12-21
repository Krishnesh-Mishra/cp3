---
title: "Optimization inventory"
---

## Definition

An optimization changes the generated program or runtime implementation to reduce execution time, allocation, memory traffic or code size while preserving observable behavior. CP3 applies source-aware proofs during translation and delegates machine-level optimization to Clang. Runtime data structures and native libraries also provide specialized operations.

## Terminology

- **Proof** — a fact established about a checked program, such as a stable bound or the absence of an escaping reference.
- **Guard** — a runtime condition establishing a fact required by a specialized path.
- **Fallback** — the ordinary operation used when a required fact fails or is unavailable.
- **Alias** — another reference to the same storage or object.
- **Lifetime** — the interval during which a value or storage must remain valid.
- **Emission** — translation of checked CP3 constructs into C++.

## Contents

1. [Memory and ownership](./06-memory/index.md) — escape, alias, borrow and lifetime analysis, reference counting and specialized layouts.
2. [Loops and arithmetic](./07-loops-and-arithmetic/index.md) — range and induction proofs, bounds-check elimination, fusion, SIMD and rolling storage.
3. [Functions, calls and specialization](./08-functions-and-calls/index.md) — effects, direct dispatch, callback specialization and native argument allocation avoidance.
4. [Collections, strings and binary data](./09-collections-and-text/index.md) — collection layouts, fused lookups, text operations, codecs, JSON and regex.
5. [Async execution, workers and I/O](./10-async-and-io/index.md) — compact promise states, frame pooling, timers, message transfers and network throughput.
6. [Native build optimization](./11-native-build/index.md) — Clang optimization, profiles and build reuse.
7. [Verification and measurements](./12-verification-and-measurements.md) — generated C++ inspection and historical paired measurements.
8. [Optimization decisions](./decisions.md) — the engineering audit of implemented, related, delegated and deferred techniques.

## Conditions for a transformation

The compiler applies transformations only when their required facts hold. A runtime guard selects the ordinary path when it fails. Observable mutation, reference identity, ownership, evaluation order, exceptions and numeric bounds form part of the proof.

Optimization reports from Clang describe native compilation. Generated C++ identifies the transformations selected during CP3 translation. Historical measurements identify the workload and configuration tested. The decision ledger records wider engineering proposals and their dispositions.

## Verification of build optimizations

See [Verification and measurements](./12-verification-and-measurements.md).

## Measurement notes

See [Verification and measurements](./12-verification-and-measurements.md).
