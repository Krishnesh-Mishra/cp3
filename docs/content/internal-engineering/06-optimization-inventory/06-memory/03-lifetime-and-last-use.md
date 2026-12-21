---
title: "Lifetime and last-use analysis"
---

Lifetime analysis establishes when values must remain valid. CP3 uses restricted use-sequence proofs over resolved bindings.

## Sole-use ownership moves

A local class handle, owning alias or eligible by-value class parameter whose sole read is a direct same-unit call argument can move into that call. The proof excludes other reads, writes, aliases of the binding, captures and loop repetition. Borrowed, stack, reference, optional and rest representations are excluded. The statement emitter revalidates the argument before emitting `std::move`, removing a retain/release pair.

## Moving constructor parameters into fields

A by-value string constructor parameter used solely as the right-hand side of a plain string data-field assignment can be moved at the store. The proof examines parameter defaults, field initializers and constructor bodies, including nested and exceptional uses. Parameter properties and unsupported field spellings retain the copy.

## Declaration sinking across suspension

A scalar or string local in an async block can move to just before its first subsequent read when its initializer is pure and non-trapping and the intervening window includes a suspension. Mutable module inputs, imports, shared cells, calls, constructions, writes to inputs and captures reject the proof. The admitted local need not occupy the coroutine frame during that suspension.

## Earlier release of private buffers

A private string staging array can release its storage after its final synchronous join. An adjacent built-in synchronous file write that is the joined text's proven final use permits shortening the text's scope to that write. Later observations, aliasing, capture or unknown effects preserve the original lifetime.

## Closure captures and lifetime extension

A capture that is never reassigned can be copied into the closure environment (a small scalar capture is often stored inline). A captured binding that **is** reassigned lowers to a shared **cell** (`Cell<T>` in `value.hpp`): the enclosing function and every closure observe one box, which is the source-level fact CP3 preserves. The box is allocated when the first reassigned capture is created, and lives as long as any capturing closure survives.

Consequently, an escaping closure retains every captured value, including large objects that are not obviously part of the closure state. This is the most common source of accidental retention in CP3 programs, and it means that leaving lexical scope is not, by itself, a lifetime proof.

Source: `src/codegen/src/support/core/escape_analysis.cpp` (`lastUseMoveDecls_`), `src/codegen/src/emit/decl/stmt.cpp` (`DeclSinkScan`) and `src/codegen/src/emit/class/class_expr.cpp`.
