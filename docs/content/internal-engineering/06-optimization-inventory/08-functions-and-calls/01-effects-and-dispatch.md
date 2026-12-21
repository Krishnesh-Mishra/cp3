---
title: "Effect analysis and devirtualization"
---

An effect summary describes operations that may be observable outside a function. The semantic analyzer computes restricted function-effect summaries through a fixed point and records foldable scalar module initializers. The facts support admitted callback and parallel transformations. Unknown effects remain conservative.

## Devirtualization

A call whose receiver is proven concrete at a recorded site can emit a direct qualified implementation call. The checker records the target for qualifying freshly constructed receivers. Optional, abstract or unresolved receivers retain ordinary dispatch.

## Native purity attribute

The generator can mark a verified leaf function with the native `CP3_PURE` attribute. The admitted body must terminate, and operations must avoid trapping or unknown effects. The attribute supplies Clang with evidence for eliminating or combining redundant calls.

Source: `src/sema/src/checks/stmt/parallel_check.cpp` (`computeFunctionEffects`, `computeDevirtualizedCalls`, `computeStaticInitializers`), `src/codegen/src/emit/class/class_expr.cpp` and `src/codegen/src/emit/decl/decl.cpp`.
