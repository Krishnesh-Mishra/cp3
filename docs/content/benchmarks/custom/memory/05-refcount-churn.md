---
title: "refcount-churn"
description: "The contrast case to dsa-object/object-churn (which allocates a fresh object per iteration): here nothing is allocated inside the hot loop in any language. A fixed pool of 1024..."
---
The contrast case to `dsa-object/object-churn` (which allocates a fresh
object per iteration): here **nothing is allocated inside the hot loop in
any language**. A fixed pool of 1024 preallocated objects is passed, stored
and dropped 8,000,000 times, so the loop measures only reference
assignment/pass/store/drop traffic - retain/release where the language has
it, plain reference copies where it does not. One line, one integer:

```
772673190
```

The exact workload, exactly as every entry implements it:

1. Preallocate `pool[0..1024]`: object `i` is `{id: i, val: (i * 1103515245 +
   12345) % 1000003}`. Preallocate `ring[0..4096]` holding references,
   initially all null/empty.
2. `state` starts at `123456789`. For `iter in 0..8,000,000`:
   - Advance the xorshift32 generator (all arithmetic modulo 2^32):
     `state ^= state << 13; state ^= state >> 17; state ^= state << 5`
     (logical right shift). Inline integer ops only; no allocation.
   - `obj = pool[state % 1024]`, then pass it through the 3-deep identity
     chain `f3(f2(f1(obj)))` (each `f` returns its argument unchanged).
   - Store the reference into `ring[iter % 4096]`, overwriting (and thereby
     dropping) whatever reference was there.
   - Fold read: `total = (total + obj.val) % 1000000007`.
   - Every 1024th iteration (`iter % 1024 == 0`): assign a temp reference
     to `obj`, then clear the temp to null/None/empty.
3. Print `total`.

Final ITER: **8,000,000** in every entry. The Python entry was timed
standalone at ~8.8s for the full loop (a first cold run under parallel-lane
load took ~14s), inside the case-design budget, so ITER was not reduced.
The expected value above was derived mechanically from the identical
arithmetic (pool values, LCG sequence, fold) with no object allocation, and
every entry below was verified standalone against it.

## Mechanism honesty (what a pass/store/drop actually costs per language)

- **C++**: `std::shared_ptr<Obj>`; by-value parameters, ring assignment and
  the temp clear are non-atomic control-block retain/release pairs.
  Overwriting a ring slot releases the previous reference.
- **Rust**: `Rc<Obj>`; `clone()` on the pool fetch / ring store is the
  retain, `drop` (ring overwrite, temp `None`) is the release. Single
  threaded `Rc`, not `Arc`.
- **Go**: traced GC pointers (`*Obj`). There is no retain/release: the
  pass/store/drop are plain pointer copies, and liveness is decided by the
  collector from the pool + ring roots.
- **JavaScript**: traced GC references (V8). Same story as Go: reference
  copies only, no refcount traffic.
- **Java**: traced GC references, reference copies only. The identity
  methods are inlinable by the JIT; the ring array store forces the
  reference into the heap array each iteration regardless.
- **Python**: **CPython is reference-counted** - every pass, store and drop
  here is an incref/decref pair (plus a cyclic GC on top), so Python sits
  on the refcount side of this measurement, unlike the tracing-GC entries.
  Objects are plain class instances with no `__slots__`. (The spec's
  "zero allocation" means no new user objects/arrays/collections in the
  loop; CPython integer arithmetic for `state`/`total` is the exempt
  "inline ints only" part every entry shares in its own idiom.)
- **CP3**: acyclic class handles are `Ref<T>` (`shared_ptr` in codegen),
  so each by-value pass, ring store and drop is a retain/release pair,
  like the C++ entry.

One shared caveat: the identity functions `f1..f3` are trivially inlinable.
Where an optimiser can prove a pass cannot escape, it may elide the
retain/release pair entirely (C++ by-value `shared_ptr` under inlining,
Rust `Rc` moves, JVM inlining). That elision - or its absence - is part of
what each entry honestly measures; the ring store + fold read cannot be
elided because the stored reference and `obj.val` are observable each
iteration.

## Omits

- **goose**: omitted. Goose has no storable shared heap references (structs
  are values; `T&` is a borrow into an array/local only), so a goose ring
  could only store copies or pool indices and would exercise no
  retain/release at all. Omitted rather than mis-measured.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o refcount-churn.exe main.cpp
./refcount-churn.exe

# rust (benchlib uses the GNU target on machines without link.exe)
rustc -O main.rs -o refcount-churn.exe
./refcount-churn.exe

# go
go build -o refcount-churn.exe main.go
./refcount-churn.exe

# js
node main.mjs

# python
python main.py

# java
javac -d . Main.java
java -cp . Main

# cp3 (from repo root)
build/windows-release/bin/cp3c.exe build src/index.cp3   # cwd: cp3/
```

Rerun the whole tier via the suite (`memory/refcount-churn`) and compare
the `output` and `match` columns against `772673190`.

## Results

_Updated 2026-12-10T09:43:34 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * refcount-churn  expected = 772673190 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms   p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  java        118.5    118.5    118.5    -  15.66x faster     38.1        1
  rust        176.4    176.4    176.4    -  10.53x faster      4.8      840
  js          264.4    264.4    264.4    -   7.02x faster     42.9        -
  go          286.7    286.7    286.7    -   6.48x faster      6.1     1751
  cpp         767.4    767.4    767.4    -   2.42x faster      4.8       23
  cp3        1856.3   1856.3   1856.3    -       baseline      7.2      527
  python    11669.1  11669.1  11669.1    -   6.29x slower     11.2        -
    +  output verified: 7/7 match oracle '772673190'

gate: BIG WARN (fix this): refcount-churn: cp3 1856 ms is 2.42x cpp (767 ms), tripwire 1.20x
gate: BIG WARN (fix this): refcount-churn: cp3 1856 ms is 10.53x rust (176 ms), tripwire 1.20x
gate: BIG WARN (fix this): refcount-churn: cp3 1856 ms is 6.48x go (287 ms), tripwire 1.00x
gate: BIG WARN (fix this): refcount-churn: cp3 1856 ms is 7.02x js (264 ms), tripwire 1.00x
gate: BIG WARN (fix this): refcount-churn: cp3 1856 ms is 15.66x java (119 ms), tripwire 1.00x
```
