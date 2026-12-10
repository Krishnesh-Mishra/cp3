---
title: "cyclic-object-graph"
description: "Build a fully linked ring of nodes, walk it past a full cycle, drop the only external reference to it, settle, and repeat. The checksum is identical in every language; what..."
---
Build a fully linked ring of nodes, walk it past a full cycle, drop
the only external reference to it, settle, and repeat. The checksum
is identical in every language; what differs is each runtime's
reclamation mechanism for the now-unreachable cycle, which is
observed through the runner's external peak-RSS sampler (not folded
into the output, since raw RSS is machine- and language-dependent).
A runtime that leaks cycles simply retains all 500,000 nodes — the
same order of peak as the alive set — so the RSS column separates
the mechanisms without any entry needing a different workload.

## Workload

Constants (identical in every entry):

```text
RINGS = 250
NODES = 2000
STEPS = 3 * NODES + 7 = 6007 steps per ring
MOD = 65521
```

Total nodes created across the run: 250 * 2000 = 500,000. Total walk
steps: 250 * 6007 = 1,501,750 (printed; see below).

Node shape: `{ id, val, next }` with

```text
id  = ring * NODES + pos        (ring, pos are 0-based)
val = id % 97
```

Per ring, in order:

1. **Build** the ring fully linked: node `pos` points at `pos + 1`
   via `next`, and the last node's `next` closes the ring back to
   the head (representation of that closing edge varies by language;
   see the mechanism table). The head is held in a single `slot`.
2. **Walk** `STEPS` steps from the head following `next`, folding
   each visited node's value: `total = (total + val) % MOD`. The
   walk runs `_step`/`step` counters locally; the caller adds
   `STEPS` to the printed step count per ring (the walk performs
   exactly that many iterations, so the counts are identical).
3. **Drop** the ring: `slot = null` (or the language equivalent).
   The walk ends when the function returns, so no walker reference
   survives into this step.
4. **Settle**: `await sleep(0)` three times where the language has
   an async event loop (cp3, JavaScript, Python). These are
   collector safe points in cp3 and harmless yields elsewhere.
   C++, Rust, Go, Java and Goose have no async settle step; their
   entries omit it (see Deviations).

`id` is stored per the shared node shape but not folded: the
checksum folds `val` only, and reclamation (RSS) is never folded.

## Expected stdout

```text
7372
1501750
```

First line is the folded total, second line the step count
(250 * 6007). Run:

`python benchmarks/runner/run_benchmark.py --only cyclic-object-graph`

## Reclamation mechanism per language

| Language | Ring edge | Drop | Settle | Who reclaims the cycle |
| --- | --- | --- | --- | --- |
| cpp | `next` strong `shared_ptr`; closing back-edge is the head's **weak** `prev` to the last node | `slot = nullptr` | none (no async) | Acyclic ownership (`weak_ptr` back-edge, cf. parent-tree): dropping the head cascades the `shared_ptr` chain. A strong closing edge would leak by design. |
| rust | `next` strong `Option<Rc<RefCell<Node>>>`; closing back-edge is the head's **weak** `prev` | `drop(slot.take())` | none (no async) | Acyclic ownership (`Weak` back-edge, cf. parent-tree): dropping the head cascades the `Rc` chain. A strong `Rc` cycle would leak by design. |
| go | strong `*node` ring, `last.next = head` | `slot = nil` | none | Go tracing GC collects the unreachable cycle. |
| java | strong `Node` ring, `last.next = head` | `slot = null` | none | JVM tracing GC collects the unreachable cycle. |
| js | strong object ring, `last.next = head` | `slot = null` | `await sleep0()` x3 (`setTimeout` 0) | V8 GC collects the unreachable cycle. |
| python | strong plain-object ring, `tail.next = head` (no `__slots__`) | `slot = None` | `await asyncio.sleep(0)` x3 | CPython cyclic GC (reference counting alone cannot free a ring). |
| cp3 | strong `Node \| null` ring, `last.next = head` | `slot = null` | `await sleep(0)` x3 | Automatic Bacon–Rajan trial-deletion collector (`CycleRef`) at event-loop safe points; see below. |
| goose | pool indices in a pool array, `last.next = head` index | `slot = -1`, then `pool.pop()` every slot of the ring | none | Goose has no references: the pool slots for the ring are explicitly popped before the next ring is built, so at most one ring is resident. |

For C++ and Rust, the strong `next` chain ends at the last node
(`next` null/`None`); the ring is closed by the weak `prev` edge
from the head to the last node. Their walkers wrap to the head
handle they already hold when `next` is null at the last node,
which visits exactly the same sequence of values as following a
strong closing edge — only the ownership differs, which is the
point of the row. Every other entry stores `last.next = head`
directly.

## cp3 notes: pitfalls followed and collector evidence

Entry: `cp3/src/index.cp3`. Two probe-proven codegen pitfalls are
avoided, no others are worked around:

1. **Link writes through a non-nullable helper.** Field assignment
   through a nullable-narrowed variable emits broken C++, so every
   `next` write goes through `link(p: Node, nxt: Node)` with
   non-nullable locals (the parent-tree / linked-list pattern).
   Field *reads* through a narrowed copy inside `walk` follow the
   linked-list `fold` pattern.
2. **`walk` takes `Node | null`; `slot` is passed directly.** The
   first draft narrowed a copy (`const head = slot; if (head !==
   null) walk(head, ...)`) with `walk(head: Node, ...)`. That failed
   codegen verbatim:

   ```text
   cp3/.cp3/build/src/index.cpp:351:75: error: no viable conversion from 'std::optional< ::cp3::runtime::CycleRef< ::cp3_mod_src_index::Node>>' to 'const ::cp3::runtime::CycleRef< ::cp3_mod_src_index::Node>'
   351 |                 const ::cp3::runtime::CycleRef<::cp3_mod_src_index::Node> head = cp3_mod_src_index::slot;
   cp3c: C++ compilation failed (exit 1)
   ```

   The shipped entry instead uses the proven linked-list `fold`
   signature (`walk(head: Node | null, ...)`, called as
   `walk(slot, total)`); no new workaround was invented. The
   `{weak: obj}` observer shape is not used anywhere (it emits
   namespace-broken code); reclamation is verified only via the
   runner RSS sampler, never folded.

Collector evidence in this tree: cp3 compiles collector-eligible
strong-reference cycles to `CycleRef` handles reclaimed by
Bacon–Rajan trial deletion at event-loop safe points
(`docs/content/internal-engineering/02-no-garbage-collector.md`,
design in `docs/.rough/design/cycle-collector.md`; runtime
contract pinned by `src/runtime/tests/cycle_test.cpp` — an
unreachable island is freed, a reachable one is not). That is why
the settle step is three `await sleep(0)` safe points after
`slot = null`: the ring is unreachable before the first await, so
successive safe points can collect it before the next ring is
built. A prior probe of this workload shape (walk + drop + RSS)
passed against this collector, and the shipped entry was
standalone-verified to print the exact expected output.

## Deviations and omits

- **No language is omitted** (`omit: {}`); all 8 entries are
  authored and standalone-verified.
- **Settle step exists only where async exists** (cp3, JavaScript,
  Python). C++, Rust, Go, Java and Goose omit the three settle
  awaits; build, walk, drop and fold are otherwise identical.
  In JavaScript the settle is a `setTimeout(0)` promise (Node has
  no builtin sleep); in Python it is `asyncio.sleep(0)`, a bare
  event-loop yield. On Windows the JavaScript entry's wall time is
  therefore dominated by `setTimeout(0)` timer granularity
  (750 sequential zero timers), not by the ring work.
- **C++/Rust weak back-edge** instead of a strong closing edge
  (table above): visited sequence and checksum identical,
  ownership acyclic by idiom.
- **Goose pool:** nodes are pool indices (Goose has no pointer or
  reference type, as in linked-list/goose); dropping a ring is
  `slot = -1` plus popping its pool slots.
- `STEPS` is spelled `3 * NODES + 7` where const arithmetic is
  natural and `6007` in cp3/Goose, the same value.

## Results

_Updated 2026-12-10T09:44:12 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * cyclic-object-graph  expected = 7372
1501750 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms   p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       118.2    118.2    118.2    -   2.52x faster      4.8       57
  java        190.6    190.6    190.6    -   1.56x faster     54.1        1
  cp3         298.3    298.3    298.3    -       baseline      7.2      550
  rust        300.2    300.2    300.2    -   1.01x slower      4.9      840
  python      494.0    494.0    494.0    -   1.66x slower     27.9        -
  go          519.5    519.5    519.5    -   1.74x slower     11.5     1751
  cpp         566.0    566.0    566.0    -   1.90x slower      5.1       40
  js        11691.8  11691.8  11691.8    -  39.19x slower     43.8        -
    +  output verified: 8/8 match oracle '7372\n1501750'

gate: BIG WARN (fix this): cyclic-object-graph: cp3 298 ms is 1.56x java (191 ms), tripwire 1.00x
```
