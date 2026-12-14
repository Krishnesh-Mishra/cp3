---
title: Escape analysis
---
Escape analysis lets eligible class instances live directly in a local variable or an array's element storage. The compiler checks how the instance is constructed and used before it removes the shared handle and its per-instance allocation. If a value escapes its defining region, the compiler retains shared ownership.

This chapter explains what the compiler recognizes today, what disqualifies a candidate, and how you verify that the proof fired for your program.

## Rationale

Allocation and reference-count traffic are two separate costs, and [No garbage collector](./03-ownership-and-garbage-collection.md) covers both. For object-heavy code (parsing, building intermediate records, loop-local temporaries), the principal optimization is removal of the allocation rather than a faster allocator. Escape analysis provides that optimization, and it is deliberately narrow so that observable behavior is never changed.

## Proof procedure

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

## Recognized candidate shapes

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

When indexed accesses are field reads and the class has one plain numeric, boolean, or enum field, the array can store only that field. The constructor still runs for every pushed element. A later `items[i].value` reads the scalar at that index with the normal bounds behavior.

### 4. Alias bindings

`const b = a` where `a` is a proven stack object becomes another non-owning pointer to the same storage — aliases share, never copy.

### 5. Non-owning parameter passing

For direct calls to a private, synchronous top-level function, the compiler can borrow a class-typed parameter whose uses stay in that frame. It checks for direct data-field reads or verified getters, and checks the body for writes and unknown calls. The generated parameter is a C++ `T&`, and the call site passes `*expr` to avoid copying a handle. Cyclic classes and functions used as callbacks retain their owning signatures.

The proof propagates through a chain of private synchronous functions that only return a direct call forwarding their sole parameter unchanged. The parameter types must match, and the chain must reach a proved borrower. The caller passes an already-borrowed reference unchanged. On the `borrow-chain` workload, this also let the source object live on the stack. Ten paired Windows release runs went from 922.1 to 59.8 ms and from 6.82 to 6.35 MiB peak RSS.

A private generic function with one parameter can also borrow when its body only returns a data field of that parameter or calls a verified getter with no arguments on it. The instantiated signature takes a reference to the class, such as `Box<T>&`. The existing stack-allocation proof can then accept a local `Box<i64>` passed to that function. Writes and returning the handle itself keep the owning signature. On `generics-mono`, 16 interleaved Windows release pairs with matching output moved from 235.48 to 38.10 ms median wall time and from 7.156 to 7.125 MiB median peak working set.

Borrowing also covers read-only `string` and array parameters: when the safety scan proves the callee body never writes the parameter — including writes that flow through depth-1 locals, which the scan resolves to their source binding — the parameter is borrowed instead of copied. Identity-preserving forwarding borrows the same way. Any proven write keeps the owning signature.

Array parameters additionally borrow when the callee only writes *elements* through them (`arr[i] = v`, `arr[i]++`): the parameter spells `const Array<E>&` (element writes go through the shared pointee identically under a copy), while rebinding, member writes, field-through-element writes, `delete` on elements, method calls on the parameter, and any escape or onward owning pass reject back to the by-value signature. This is the heap-function shape (`heap.push` stays owning — push is a call, not a traced write).

Cycle-collector classes (`CycleRef`) borrow too, including nullable `Node | null` parameters: the spellings are `const CycleRef<T>&` and `const OptionalHandle<CycleRef<T>>&` under the same no-escape proof, with CycleRef-only tightenings (alias-rooted depth≠1 writes, ordinary-spelling aliases, and tracked nullable writes reject; nullable admission requires the collector model and accounts only null-equality reads). Soundness: the eliminated copy pair can never be the load-bearing release — the outermost owner holds the count during the call, so every garbage transition still goes through a real release. On the tree benchmarks this removed 8–20 handle-copy pairs per level: `avl-tree` 176→130 ms, `bst-ops` 254→201 ms.

## Borrowed array-element reads

`const queue = queues[target]` ordinarily copies the element handle (an atomic increment/decrement pair for counted handles). When the proof in `support/core/array_refs.cpp` admits the declarator, the binding instead holds a `const` reference to the slot, emitted through `arrayAtRef` with the identical bounds check. The same admission covers **field reads** (`const child = node.left`): the binding holds a const reference to the field storage, spelled with the ordinary field-read text verbatim, admitted under a region scan (no write to the root or the borrowed field path, no non-allowlisted call, no `await` in the enclosing block) for counted-handle and nested-array shapes, bare or behind `OptionalHandle`. Scalars keep the whole-unit admission only. **Plain identifier aliases** (`const n = node`) borrow identically: a handle copy and a reference denote the same pointee, so the only divergence to exclude is reseating the source slot — the source must never be plain-written unit-wide, must outlive the alias (same frame or a non-exported `const` global), must not be a `ref` parameter, and must not be passed onward as a call argument in-region (a `ref` callee could reseat it). Two admissions exist. The **whole-unit** admission requires the container to be a fresh literal that is never mutated, written, or escaped anywhere in the unit, with the binding read only in its declaring frame. The **region-scoped** admission covers nested-array handles in loop bodies (`const queue = queues[target]` … `queue.push(v)`): the container may be filled before the loop, but from the declarator to the end of its enclosing block the scan must find no container write, no call except allowlisted non-callback methods on the binding itself (any other call could reach the container through a module-scope alias), and no `await` (another task could write the slot meanwhile). Qualification is by binding identity, so same-named bindings in sibling loops do not conflate. Pushing through a borrowed nested-array binding mutates the shared inner storage identically under a copy or a reference, so root writes through the binding are admitted; scalars and class handles keep the whole-unit admission only. The region scan also admits allowlisted mutators (`push`/`pop`/…) on proven-fresh *other* arrays — literal-initialized bindings never plain-written anywhere in the unit — since a fresh allocation cannot alias the borrowed slot; this is the graph-traversal shape (`const row = adj[v]` … `q.push(nb)`). On `actor-mailbox` this took the median from 160 ms to 31 ms. The same slot-reference idea fuses same-index read-modify-writes (`a[i] = a[i] + c`): one `arrayAtRef` slot read-modify-written in place instead of a checked read plus a checked write, admitted only when receiver, index, and the other operand are provably pure and no snapshot/rolling/narrowed rewrite owns the receiver. `k-nucleotide` fell from 29 ms to 15 ms.

## Disqualifying conditions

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

## Thread-confined `LocalRef`

The same pass also chooses the class representation: classes in a compilation unit that shows **no worker/parallel boundary, no weak references, no interfaces, no inheritance, and nothing exported** may use the non-atomic `LocalRef<T>` instead of `Ref<T>` (see [No garbage collector](./03-ownership-and-garbage-collection.md#localref-non-atomic-counting)). That decision is unit-wide and coarse — it is *not* escape analysis and it does not stack-allocate anything; it removes atomic traffic for handles that would exist anyway. Stack storage and `LocalRef` compose: a stack candidate never allocates at all, and a non-stack candidate in a clean unit may still use `LocalRef`.

## The counted-push reserve hint

A separate, equally narrow pass (`src/codegen/src/emit/misc/push_reserve.cpp`) recognizes a `while` loop with:

- a plain counter, a comparison against a known bound, and a unit increment of that same counter;
- exactly one push site in the body (a single side-effect-free conditional push may contribute an upper-bound reservation);
- a push receiver that is a plain array identifier with a single non-spread argument;
- no `break`/`continue`/nested loops/unrecognized calls.

When all of that holds, it emits one `::cp3::runtime::arrayReservePush(arr, bound - i)` **before** the loop — the vector allocates its capacity once instead of growing geometrically. It reserves *capacity*, never *length*; a failed reservation is ignored; `length` semantics are untouched; and a 256 MiB cap applies. Do not generalize it to arbitrary loops — the fail-closed checks exist so that the reservation never precedes an observable effect that otherwise would not have occurred.

## Snapshot gates and loop versioning

Array and string loop snapshots take a raw data pointer before the loop so indexed access inside the body can skip per-access container work. When the snapshot's entry-range proof cannot be established by the loop header itself, each access additionally carries a gate test — a boolean computed once before the loop steps to the checked path.

**Gate versioning** removes that per-access test from the hot loop. When one enclosing branch can establish every plan's gate, the loop is emitted twice: in the gate-proven copy, snapshots are registered as versioned and the dispatchers read the raw pointer directly; in the `else` copy, it is the ordinary gated emission, unchanged. Registration into the active-snapshot tables is deferred into per-branch lambdas with save/restore, so neither copy can leak snapshot state into the other or into surrounding code.

Versioning is skipped where duplication is not sound or not worthwhile: fast/DataView scopes, rolling-row loops, int64-counter loops (which return through their own emission path), and large bodies (over 64 statements). Measured on `embedding-cosine-search`, the median fell from 37.6 ms to 29.1 ms; `spectral-norm` was verified firing in the generated C++ with oracle-exact output.

Snapshot plans also admit **loop-invariant identifier bounds** (`while (p < hi)`) and **two-counter conjunction conditions** (`while (i < mid && j < hi)` — the merge-sort shape), behind entry gates (`bound <= size`, plus a sign conjunct for signed bounds) inside the same gate/versioning machinery. A statement-level sole-increment finder admits branch increments while rejecting increments in nested loops or expressions, and a matching access after the increment in the same iteration rejects the plan (the counter is no longer condition-proven there). One plan per receiver: the second counter's sites on the same receiver keep checked accessors. On `sort-big` this took the median from 282 ms to 241 ms.

## Rolling rows for dynamic-programming tables

Dynamic-programming tables are often flat `H x W` arrays touched only through the current and previous rows. When the rolling-rows proof (`analyzeRollingRows`, same file) succeeds — a zero-push init loop that shrinks to `2 * W` pushes, nest accesses classified to rows `outer` and `outer - 1` only, post-loop reads of the final row only, and no unclassifiable use anywhere in the unit — the table keeps only two rows, and every classified index `row * W + col` is rewritten to `((row & 1) * W + col)` through the checked accessors on the shrunk buffer. Any use the proof cannot classify rejects the whole plan and the full table is kept.

Column expressions of the form `inner - invariant` (the knapsack shape) need the invariant's sign proven. A dominating `invariant <= inner` guard covers the lower bound (`col >= 0`); the upper bound needs `invariant >= 0` proven, either by constant evaluation to a non-negative value that is kept unit-wide (the invariant is unwritten everywhere), or — for a plain load such as `const wi: i64 = weights[i - 1]` — by an **element-range proof**: the source array starts from a literal whose elements are all provably non-negative, and a whole-unit classification of every write finds only pushes and plain element assignments whose values are provably non-negative under a small interval evaluator (literals, const identifiers, native unsigned ranges, `length`, `+`, `-`, `*`, `%`, ternary, and `parseTo<T>` range intersection; a user `parseTo` shadowing the builtin rejects the proof outright). Reads are unrestricted; any other write shape, a rebinding of the array handle, or an escape of the array rejects. This admits the `dp-algorithms` Phase C knapsack, whose weights are filled with `1 + parseTo<i64>(r % 50)` in `[1, 50]`: median 42.5 ms to 22.2 ms, oracle-exact.

## Fixed-size local arrays on the stack

A proven fixed-size local array can use zero-allocation `std::array<E, N>` stack storage instead of a heap-backed array object, with the supported operations overloaded for that spelling; small-array inline capacity is budgeted by bytes rather than element count. The discipline is the same as for stack class objects — unproven shapes keep the ordinary array representation. On `template-format` this spelling halved the median, from 52 ms to 26 ms.

Two related passes extend the same idea. **Multi-push reserve hints** handle loops that push to several parallel arrays in lockstep: every receiver reserves once, up front, instead of each growing independently. **Counted push-fill loops become resizes**: a bounded init loop that only pushes into a fresh array is emitted as one resize-and-fill, so the loop body carries no per-element growth check.

## Coverage and remaining work

Eligible scoped values already use direct stack storage. The compiler emits fixed C++ structs for statically known class and record shapes, so a named field read can use a direct field access. A fixed layout can still need managed ownership when the value escapes. For a proved-local `Point`, release Clang reduced a two-field calculation to an `xor i32` and a return in optimized IR. Revisit scalar replacement when a measured hot path still materializes a local object after native optimization.

| Implemented | Remaining proof or experiment |
| --- | --- |
| Direct storage for proven local objects and arrays | Extend non-capture summaries beyond the call shapes this page describes. |
| Borrowed call parameters, private forwarding chains, and read-only method receivers | Extend borrowing to general function bodies and cross-module calls. |
| Contiguous class values, scalar snapshots, and small closed interface variants | Extend containment proofs to additional object graphs while preserving aliases, identity, and mutation. |
| Counted reserve hints for proven append loops; multi-push reserves for parallel-array fills; counted push-fill loops emitted as resize-and-fill | Measure exact-fit trimming for long-lived arrays and preserve the current capacity cap. |
| Snapshot gate versioning (gate-proven loop copies beside the gated copy) | Extend versioning to `for` loops and DataView scopes. |
| Rolling DP rows with element-range invariant proofs | Widen the invariant proof to more proven load shapes. |

Whole-program escape summaries and escape analysis through `await` are still candidates. [Escape-analysis candidates](https://github.com/Krishnesh-Mishra/cp3/blob/master/ROADMAP.md#escape-analysis-amplification)

## Exclusions

- **No SROA.** The compiler does not split arbitrary aggregates into independent SSA values; value arrays are the entire extent of "decomposed" storage.
- **No arena.** Short-lived objects are not bulk-allocated from a thread-local arena; escaping objects keep individual `Ref<T>` handles.
- **No general dataflow.** This is a local, intra-frame proof over resolved bindings — a whole-program ownership system would be a different compiler.
- **DataView loop analysis is a recorded, unconsumed scaffold.** The pass (`analyzeDataViewLoops`, same file) detects narrow `getUint8`/`getFloat64` reduction loops over fresh fixed-size typed arrays, but nothing in the emitters consumes `fastDataViewReads_` today. No vectorized loads should be expected from this pass; the performance of the typed-array hot loop is determined by the generated code and must be verified by inspection.

## Verification procedure

1. Build or run with `--show-runtime` and read the generated module function.
2. A direct local appears as `auto stack_object_<n> = ...; auto* const name = &stack_object_<n>;`.
3. A value array appears as `Array<ElementStruct>` or `Array<Scalar>`. A borrowed parameter appears as `T&` in the callee's signature and a dereference at the call site.
4. A non-stack object in a clean unit appears as `makeLocalRef`/`LocalRef<…>`; in an ineligible unit, as `makeRef`/`Ref<…>`.
5. Add an escaping use such as a return or export to exercise the ordinary shared path.
6. Verify observable behavior first, using the relevant tests, then measure with sufficient repetitions to report variation. A benchmark improvement is not evidence by itself; the generated code is determinative.

## Related pages

- [No garbage collector](./03-ownership-and-garbage-collection.md) — lifetimes, `Ref`, `LocalRef`, weak links, and the cycle collector
- [Compiler design](../01-compiler-design.md) — where in the pipeline the analysis runs
- [Arrays](../../language/04-values-and-objects/04-arrays/index.md) and [Optimization pipeline](./index.md) — the staged account of where this analysis runs
