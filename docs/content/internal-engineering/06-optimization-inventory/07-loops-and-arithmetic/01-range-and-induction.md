---
title: "Range and induction-variable analysis"
---

An induction variable advances by a known step on successive iterations. The proof matches a local integer counter, a comparison with a stable bound and a sole unit increment or decrement. The native bound and step establish whether the update fits its type, including the margin needed for inclusive comparisons. Capture, competing writes and unsupported control flow reject the proof.

## Bounded recurrences

A modulo-fold accumulator can use a proved range for its previous value and the counter. A linear congruential recurrence `s = (s * A + C) % K` can remove overflow checks from the multiplication and addition when its entry value and constants establish that every intermediate fits. The divisor has its own remainder path. Two-counter proofs recognize selected paired updates. Other arithmetic remains checked.

## Exact integer arithmetic in loops

Eligible pure functions and bounded entry loops use exact `int64_t` arithmetic under a guard: when the arguments and every intermediate are exactly representable, the integer body is used; otherwise the ordinary double body replays, preserving `f64` boundary behavior (including negative zero). Proven entry-body counters additionally promote to `int64` loop emission at the loop level, so counter increments, comparisons, and index arithmetic do not convert through `double` per iteration. See [Compiler performance work](/internal-engineering/01-compiler-design#compiler-performance-work) for the entry-body summary.

## Checked native arithmetic

Native `add`, `subtract`, and `multiply` use compiler overflow intrinsics on Clang and GCC; division and remainder keep explicit traps or defined edge-case results. The fast form is therefore never a different semantics — it is the same check, spelled with the instruction the compiler asked for. Native array literals and `join` preserve integer precision through the same paths. The `i64`/`u64` → `double` conversion check (`parseTo<f64>`) likewise uses plain 64-bit range compares against ±2⁵³ instead of 128-bit compares — same admission set, cheaper and range-elidable.

### Native integer fallbacks

For `value ?? 0`, when the non-nullish part of `value` is a native integer and the fallback literal fits, the result keeps that integer type. The generator emits the literal at the joined width. A floating-point fallback could otherwise round even a present `i64` or `u64` above 2⁵³. This applies to direct numeric literals and their unary negatives. Compound expressions keep their own operand types.

The same literal rule applies to [collection arguments and fused Map updates](../09-collections-and-text/01-arrays-and-maps.md#native-integer-arguments).

## Narrow, divisor, and access fast paths

Native narrow-type conversions, constant-divisor division/remainder, and direct array-access spellings each carry fast forms that engage only under their individual proofs (range, divisor constancy, snapshot or bounds evidence). Shapes outside a proof keep the general checked lowering; there is no global "unsafe arithmetic" mode anywhere in the generator.

Source: `src/codegen/src/support/int/loop_proof.cpp`, `loop_proof.h`, `int_mode.cpp`, `top_int64.cpp` and `src/runtime/include/cp3/core/checked.hpp`.
