---
title: "Callback and generic specialization"
---

## Callback monomorphization

A function parameter typed as a plain function (`cmp: (a: i32, b: i32) => bool`) ordinarily lowers to a by-value `std::function`, so every call through it is a type-erased indirect call the optimizer cannot inline (~7M of them in a hand-rolled sort). When a whole-unit proof shows every call site passes an inline arrow for that position — or forwards an already-admitted parameter in its own frame, which covers recursion and helper forwarding — and every use of the parameter is a direct call or such a forwarding, the function is emitted as a template over that parameter instead: the arrow's concrete closure type deduces at the call site and calls through it inline. Any other use (stored, returned, passed a variable or member value, called through a spread) disqualifies the whole function back to `std::function`, bit-for-bit. Listener-shaped (boxed) parameters are never admitted.

Private generic functions with admitted single-parameter field or getter reads may also use a concrete borrowed class reference. This enables stack promotion at eligible callers. See [Alias and borrow analysis](../06-memory/02-alias-and-borrow-analysis.md) for the borrowing proof and measurements.

Source: `src/codegen/src/support/core/escape_analysis.cpp` and `src/codegen/src/emit/decl/decl.cpp`.
