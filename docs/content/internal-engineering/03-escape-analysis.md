---
title: Escape analysis
---
# Escape analysis

Escape analysis lets eligible class instances live directly in a local variable or an array's element storage. The compiler checks how the instance is constructed and used before it removes the shared handle and its per-instance allocation. If a value escapes its defining region, the compiler retains shared ownership.

This chapter explains what the compiler recognizes today, what disqualifies a candidate, and how you verify that the proof fired for your program.

## Why it matters

Allocation and reference-count traffic are two separate costs, and [No garbage collector](./02-no-garbage-collector.md) covers both. For object-heavy code (parsing, building intermediate records, loop-local temporaries), the winner is not "a faster allocator" — it is removing the allocation. Escape analysis is CP3's tool for that, and it is deliberately narrow so it never changes observable behavior.

## How it works

The pass is `analyzeEscapeAllocations` in `src/codegen/src/support/core/escape_analysis.cpp`, run during code generation *after* semantic analysis resolves bindings and *before* any C++ is emitted. It does not reason about source names; it walks the checked AST and binds every use to a resolved binding identity (an unresolved binding silently fails every check — the analysis is fail-closed by construction).

The analysis tracks, per binding:

- every read and write, and the statement frame it occurs in;
- member reads and writes (`obj.prop`, including writes to full field paths);
- index reads (`obj[i]`, `arr[i]`);
- calls — including method calls, which are classified by shape;
- whether the binding escapes a frame boundary (returned, stored longer-lived, captured, passed to an unknown caller).

Only then does it decide how to store each candidate. The emitted code for a proven class candidate is a plain local plus a non-owning pointer:

```cpp
// proven candidate `new Cell(1)` in frame
auto stack_object_3 = Cell(1);
auto* const cell = &stack_object_3;
```

A proven array can use ordinary array storage with the class instances stored directly as elements. Each push must construct a fresh value. Indexed reads can access scalar fields or invoke proven read-only methods.

```cpp
// `const xs: Cell[] = [];` with only proven pushes and scalar field reads
auto xs = cp3::runtime::makeArray<Cell>(std::vector<Cell>{});
```

## What the compiler recognizes today

Five candidate shapes survive the current proof. If your code does not match one of them, the ordinary shared path is kept — that is the correct outcome, not a failure.

### 1. Stack class objects

`const c = new C(...)` becomes a direct local when **all** of the following hold:

- `C` is a known user class with **no base class** and no field initializers;
- at most one constructor, and if one exists its body is only assignments of the form `this.<scalar field> = <pure expression>`;
- field accesses are statically known **scalar** fields (number, string, boolean, enum, native scalar, scalar literal types), or narrowly accepted getter forms that return a known scalar field;
- every use of the candidate stays in the defining frame and is a supported read/write pattern;
- nothing returns, exports, stores outer-side, passes to an unknown callee, or captures it in an escaping closure.

### 2. Stack local arrays

`const a: T[] = []` with only supported uses stays on CP3's array ABI. The proof accepts `.length` in both type modes, including the native `usize` result.

### 3. Value arrays of fresh objects

A proven array that only receives freshly constructed, stack-safe class instances can store the values contiguously. Its indexed accesses may read scalar fields or call a non-virtual method with no parameters and a single return expression built from the object's scalar fields and literals. Detached methods, calls that can mutate or expose the receiver, and virtual dispatch retain the ordinary representation. The array still owns its backing storage.

A local `const entry = items[i]` can stay on the same value path when the class has only plain numeric, boolean, or enum fields and the binding is used only to read those fields. The compiler copies the value at the checked index into a local, so later pushes cannot invalidate it. Captures, writes, and any use that exposes object identity keep the shared representation.

An interface array can also store concrete values when every push constructs one of a small, known set of scalar-only implementations. This path requires every indexed use to call a verified read-only method. The generated union records the concrete class of each element and dispatches the original method after a bounds check.

When indexed accesses are field reads and the class has one plain numeric, boolean, or enum field, the array can store just that field. The constructor still runs for every pushed element. A later `items[i].value` reads the scalar at that index with the normal bounds behavior.

### 4. Alias bindings

`const b = a` where `a` is a proven stack object becomes another non-owning pointer to the same storage — aliases share, never copy.

### 5. Non-owning parameter passing

For direct calls to a private, synchronous top-level function, the compiler can borrow a class-typed parameter whose uses stay in that frame. It checks for direct data-field reads or verified getters, and checks the body for writes and unknown calls. The generated parameter is a C++ `T&`, and the call site passes `*expr` to avoid copying a handle. Cyclic classes and functions used as callbacks retain their owning signatures.

The proof propagates through a chain of private synchronous functions that only return a direct call forwarding their sole parameter unchanged. The parameter types must match, and the chain must reach a proved borrower. The caller passes an already-borrowed reference unchanged. On the `borrow-chain` workload, this also let the source object live on the stack. Ten paired Windows release runs went from 922.1 to 59.8 ms and from 6.82 to 6.35 MiB peak RSS.

A private generic function with one parameter can also borrow when its body only returns a data field of that parameter or calls a verified getter with no arguments on it. The instantiated signature takes a reference to the class, such as `Box<T>&`. The existing stack-allocation proof can then accept a local `Box<i64>` passed to that function. Writes and returning the handle itself keep the owning signature. On `generics-mono`, 16 interleaved Windows release pairs with matching output moved from 235.48 to 38.10 ms median wall time and from 7.156 to 7.125 MiB median peak working set.

## What disqualifies a candidate (fail closed)

Every one of these keeps the ordinary `Ref<T>` path:

- a base class, a field initializer, or an unsupported constructor shape;
- a reference-valued or optional field used in a way the analysis does not understand;
- an unknown or effectful call on the object or its array;
- an alias the walk cannot trace through resolved bindings;
- a use from another frame, or a capture by a closure whose lifetime escapes;
- returning the object, exporting it, storing it into longer-lived state, or inserting it into an escaping collection;
- any member index/access pattern outside the structural analysis;
- any unresolved binding identity.

An unsupported use such as a foreign call can send the candidate back to shared storage.

## Thread-confined `LocalRef` (the sibling decision)

The same pass also chooses the class representation: classes in a compilation unit that shows **no worker/parallel boundary, no weak references, no interfaces, no inheritance, and nothing exported** may use the non-atomic `LocalRef<T>` instead of `Ref<T>` (see [No garbage collector](./02-no-garbage-collector.md#localref-paying-for-counting-only-where-someone-might-look)). That decision is unit-wide and coarse — it is *not* escape analysis and it does not stack-allocate anything; it removes atomic traffic for handles that would exist anyway. Stack storage and `LocalRef` compose: a stack candidate never allocates at all, and a non-stack candidate in a clean unit may still use `LocalRef`.

## The counted-push reserve hint

A separate, equally narrow pass (`src/codegen/src/emit/misc/push_reserve.cpp`) recognizes a `while` loop with:

- a plain counter, a comparison against a known bound, and a unit increment of that same counter;
- exactly one push site in the body (a single side-effect-free conditional push may contribute an upper-bound reservation);
- a push receiver that is a plain array identifier with a single non-spread argument;
- no `break`/`continue`/nested loops/unrecognized calls.

When all of that holds, it emits one `::cp3::runtime::arrayReservePush(arr, bound - i)` **before** the loop — the vector allocates its capacity once instead of growing geometrically. It reserves *capacity*, never *length*; a failed reservation is ignored; `length` semantics are untouched; and a 256 MiB cap applies. Do not generalize it to arbitrary loops — the fail-closed checks exist so the reservation never precedes an observable effect that wouldn't have happened anyway.

## Coverage and remaining work

Eligible scoped values already use direct stack storage. The compiler emits fixed C++ structs for statically known class and record shapes, so a named field read can use a direct field access. A fixed layout can still need managed ownership when the value escapes. For a proved-local `Point`, release Clang reduced a two-field calculation to an `xor i32` and a return in optimized IR. Revisit scalar replacement when a measured hot path still materializes a local object after native optimization.

| Implemented | Remaining proof or experiment |
| --- | --- |
| Direct storage for proven local objects and arrays | Extend non-capture summaries beyond the call shapes this page describes. |
| Borrowed call parameters, private forwarding chains, and read-only method receivers | Extend borrowing to general function bodies and cross-module calls. |
| Contiguous class values, scalar snapshots, and small closed interface variants | Extend containment proofs to additional object graphs while preserving aliases, identity, and mutation. |
| Counted reserve hints for proven append loops | Measure exact-fit trimming for long-lived arrays and preserve the current capacity cap. |

Whole-program escape summaries and escape analysis through `await` are still candidates. [Escape-analysis candidates](https://github.com/Krishnesh-Mishra/cp3/blob/master/ROADMAP.md#escape-analysis-amplification)

## What remains out of scope

- **No SROA.** The compiler does not split arbitrary aggregates into independent SSA values; value arrays are the entire extent of "decomposed" storage.
- **No arena.** Short-lived objects are not bulk-allocated from a thread-local arena; escaping objects keep individual `Ref<T>` handles.
- **No general dataflow.** This is a local, intra-frame proof over resolved bindings — a whole-program ownership system would be a different compiler.
- **DataView loop analysis is a recorded, unconsumed scaffold.** The pass (`analyzeDataViewLoops`, same file) detects narrow `getUint8`/`getFloat64` reduction loops over fresh fixed-size typed arrays, but nothing in the emitters consumes `fastDataViewReads_` today. Do not expect vectorized loads from this; the typed-array hot loop is only as fast as the generated code says it is — inspect it.

## How to prove it fired

1. Build or run with `--show-runtime` and read the generated module function.
2. A direct local appears as `auto stack_object_<n> = ...; auto* const name = &stack_object_<n>;`.
3. A value array appears as `Array<ElementStruct>` or `Array<Scalar>`. A borrowed parameter appears as `T&` in the callee's signature and a dereference at the call site.
4. A non-stack object in a clean unit appears as `makeLocalRef`/`LocalRef<…>`; in an ineligible unit, as `makeRef`/`Ref<…>`.
5. Add an escaping use such as a return or export to exercise the ordinary shared path.
6. Verify observable behavior first (the correct tests), then measure with enough repetitions to report variation. A benchmark win is not evidence by itself; the generated code is.

## Related pages

- [No garbage collector](./02-no-garbage-collector.md) — lifetimes, `Ref`, `LocalRef`, weak links, and the cycle collector
- [Compiler design](./01-compiler-design.md) — where in the pipeline the analysis runs
- [Arrays](../language/04-values-and-objects/04-arrays.md) and [Optimization pipeline](../cli-and-compiler/03-optimization-pipeline.md) — user-facing summary of this machinery
