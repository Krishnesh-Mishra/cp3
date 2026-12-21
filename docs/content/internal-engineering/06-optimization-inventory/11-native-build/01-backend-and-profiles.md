---
title: "Backend optimization and profiles"
---

The release recipe selects native optimization flags, including optimization level, link-time optimization, target ISA and optional unrolling and profile flags. Clang can inline calls, eliminate dead computations, perform scalar replacement of local aggregates, vectorize loops and optimize control flow. CP3 proofs can give the native backend a simpler representation, such as a direct local or guarded raw reduction.

Link-time optimization makes information available across translation units. Profile-guided optimization supplies execution frequencies through the configured instrumentation or sample profile. Machine-level results depend on the selected target, profile and toolchain.

See [Build profiles and PGO](/cli-and-compiler/11-build-profiles-and-pgo) for flags and defaults. Source: `src/cli/src/toolchain/toolchain/toolchain.cpp` (`optimizationFlags`).
