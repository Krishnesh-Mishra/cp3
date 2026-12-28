---
title: "Alias and borrow analysis"
---

An alias is another reference to the same object. A borrow uses an existing owner's storage for a proven duration. CP3 tracks resolved binding identities, selected field and index roots and known call targets.

## Aliases and borrowed calls

### Aliases of stack objects

`const b = a` where `a` is a proven stack object becomes another non-owning pointer to the same storage — aliases share, never copy.

### Non-owning parameter passing

For direct calls to a private, synchronous top-level function, the compiler can borrow a class-typed parameter whose uses stay in that frame. It checks for direct data-field reads or verified getters, and checks the body for writes and unknown calls. The generated parameter is a C++ `T&`, and the call site passes `*expr` to avoid copying a handle. Cyclic classes and functions used as callbacks retain their owning signatures.

The proof propagates through a chain of private synchronous functions that only return a direct call forwarding their sole parameter unchanged. The parameter types must match, and the chain must reach a proved borrower. The caller passes an already-borrowed reference unchanged. On the `borrow-chain` workload, this also let the source object live on the stack. Ten paired Windows release runs went from 922.1 to 59.8 ms and from 6.82 to 6.35 MiB peak RSS.

A private generic function with one parameter can also borrow when its body only returns a data field of that parameter or calls a verified getter with no arguments on it. The instantiated signature takes a reference to the class, such as `Box<T>&`. The existing stack-allocation proof can then accept a local `Box<i64>` passed to that function. Writes and returning the handle itself keep the owning signature. On `generics-mono`, 16 interleaved Windows release pairs with matching output moved from 235.48 to 38.10 ms median wall time and from 7.156 to 7.125 MiB median peak working set.

Borrowing also covers read-only `string` and array parameters: when the safety scan proves the callee body never writes the parameter — including writes that flow through depth-1 locals, which the scan resolves to their source binding — the parameter is borrowed instead of copied. Identity-preserving forwarding borrows the same way. Any proven write keeps the owning signature.

Array parameters additionally borrow when the callee only writes *elements* through them (`arr[i] = v`, `arr[i]++`): the parameter spells `const Array<E>&` (element writes go through the shared pointee identically under a copy), while rebinding, member writes, field-through-element writes, `delete` on elements, method calls on the parameter, and any escape or onward owning pass reject back to the by-value signature. This is the heap-function shape (`heap.push` stays owning — push is a call, not a traced write).

Cycle-collector classes (`CycleRef`) borrow too, including nullable `Node | null` parameters: the spellings are `const CycleRef<T>&` and `const OptionalHandle<CycleRef<T>>&` under the same no-escape proof, with CycleRef-only tightenings (alias-rooted depth≠1 writes, ordinary-spelling aliases, and tracked nullable writes reject; nullable admission requires the collector model and accounts only null-equality reads). Soundness: the eliminated copy pair can never be the load-bearing release — the outermost owner holds the count during the call, so every garbage transition still goes through a real release. On the tree benchmarks this removed 8–20 handle-copy pairs per level: `avl-tree` 176→130 ms, `bst-ops` 254→201 ms.

### Read-only string inputs in branches

A function that inspects `text.charCodeAt(0)` can take `const std::string& text` even when a branch assigns a local result or throws `new Error("bad prefix")`. The scan recognizes the built-in `Error` with one string literal. Other constructions still need the ordinary constructor proof.

The scan uses the resolved binding when available. For a plain assignment target without a binding, `recordBlockStores` records individual stores in statements following a local declaration in that block. It excludes tracked parameter names. A later write to a same-named module variable outside the block still requires an owning snapshot. Nested functions and suspension still exclude the borrow.

`tests/areas/cli/cases/commands/specifications/core/string-block-borrow.json` checks both generated signatures and verifies that the snapshot retains its original text after the module variable changes.

## Borrowed array-element and field reads

A binding such as `const queue = queues[target]` generally copies an owning handle. A proven borrowed binding uses a const reference to the slot through `arrayAtRef` and preserves the bounds check. The same approach can bind a reference to field storage, including a counted handle behind `OptionalHandle`.

### Whole-unit and region proofs

The whole-unit proof admits reads from a fresh literal array when the container is never mutated, rebound or exposed and the borrowed binding is read only in its declaring frame. The region proof also admits selected handle-valued slots in a populated array or fields on a known root. From the declaration through the end of the enclosing block, the analysis excludes invalidating writes, unclassified calls and suspension. A borrowed inner array can still be mutated by an admitted operation such as `queue.push(v)`, which updates the same array a copied handle would reach. Some mutators on independently fresh arrays are also admitted.

A plain identifier alias can borrow when the source slot cannot be reseated and outlives the alias. Reference parameters and onward calls in the borrow region can expose that slot and therefore disqualify this form.

### Object slots in arithmetic loops

In a loop over a `Point[]` parameter, `const item = points[i]` can borrow the handle in the checked array slot. An update such as `item.x = Math.sqrt(item.x)` reaches the same object through either spelling. Borrowing saves a retain and release on each iteration. Replacing the slot through `alias[i] = other` would change which object the reference sees, so that case keeps a snapshot.

The parameter must own its array in the declaring frame. Neither binding may be rebound, and all reads of `item` must stay in that frame. The index is an identifier or numeric literal. The element type must match a class declared in the unit with no base class or accessors. An `as` or non-null assertion seen by the binding scan disables this proof.

`NumericRecordScan` checks the rest of the block, including nested `while` bodies. It admits arithmetic, simple declarations, indexed record reads and assignments to numeric variables or numeric data fields. Calls must resolve through the default `Math` import from `std/math`. An indexed write, an arbitrary call or an unrecognized operation ends the proof. The emitter checks the handle representation before binding the reference.

The CLI case `numeric-record-borrow.json` checks for `arrayAtRef` on the arithmetic path and owning copies across an aliased store and a call that replaces an element. It passes the same array for both parameters and checks which objects received the updates.

### Child fields in read-only traversals

After the [construction DAG proof](./05-cycle-analysis.md#recursive-records-built-from-older-children), a traversal can borrow a child slot with `const child = item.next`. The parent keeps the child alive across the recursive call. A shared child still has an owning edge from each parent, and the last release still uses the ordinary DAG worklist.

`borrowDagChildren` checks the entire body of a top-level function. It accepts no identifier writes and allows only direct calls that resolve to the function itself. The declaration must be a single `const` in the outer function block and the field receiver must resolve to a parameter. The emitter rechecks the data field and storage type, including optional handles. Reassigning the parent could release its last owner and invalidate the slot, so the saved child then needs its own handle.

The CLI case `dag-borrow.json` checks the generated reference in a recursive list traversal, the owning copy across parent reassignment and the returned lengths. Both CLI cases live in `tests/areas/cli/cases/commands/specifications/core/`.

### Same-index updates

In a statement such as `a[i] = a[i] + delta`, the generator can perform a checked slot lookup once and update that slot directly. The receiver, index and other operand must satisfy the purity proof. Snapshot, rolling-row and byte-storage plans have independent access spellings, so they take precedence.

The region-scoped borrowed element path reduced the recorded `actor-mailbox` median from 160 ms to 31 ms. The same-index rewrite reduced the recorded `k-nucleotide` median from 29 ms to 15 ms.

## Stored substring views

An eligible `const tail = s.substring(10)` or `s.slice(...)` can bind to a `std::string_view`. The owner must remain unwritten, unexported, free of captures and reference-passing that could invalidate its bytes, and outlive the result. The result's uses must accept the view representation. Supported chained slices inherit the owner proof. Unknown consumers, including generic calls that could deduce the representation, retain an owning string.

The analyses establish scoped alias and lifetime facts. Their scope is selected bindings and regions, with conservative handling of unknown heap effects.

Source: `src/codegen/src/support/core/array_refs.cpp`, `string_refs.cpp` and `escape_analysis.cpp`.
