---
title: "parallel.for — a range of side-effecting iterations"
---
`parallel.for(range, body)` runs `body(i)` once for every index in a half-open range,
possibly on several pool threads at once, and returns `undefined`: there is no results
array and no combined answer. It is the spelling for element-wise work — transform this
array in place, fill these slots, score every row — where each iteration's output belongs
to its own index and nobody needs a fold. This page covers the range itself, the one
captured write the compiler allows and why that exact shape matters, how the range is
chunked and scheduled (including the load-balance caveat that follows), and when `for`
beats [`parallel.run`](./run.md) — and when it loses to it.

## Definition

```ts
parallel.for(range: Range, body: (i: isize) => undefined): undefined
```

1. **`range`** is a `start..end` range expression — half-open: `start` is included, `end`
   is excluded. The bounds are arbitrary expressions evaluated on the calling thread at
   the call, most often literals (`0..n`) or lengths (`0..out.length`). A reversed or
   empty range (`0..0`, `5..5`) is legal and runs the body zero times.
2. **`body`** is an inline synchronous arrow taking exactly one parameter, the index `i`.
   The index type is the signed index width (`isize`, lowered to a native 64-bit integer),
   so element arithmetic usually needs a cast — `squares[i] = (i * i) as f64` is the test
   suite's own idiom. `async` bodies are refused (`CP3912`): pool threads have no event
   loop.
3. **The return is `undefined`.** Anything the iterations accomplish must land somewhere
   else — canonically, in the iteration's own slot of an array (below), or in purely local
   computation. If you need one combined answer, that is [`parallel.reduce`](./reduce.md);
   if you need a list of per-task answers from written-out closures, that is
   [`parallel.run`](./run.md).
4. **Completion is a barrier.** When `parallel.for` returns, every iteration has finished
   and every slot write is visible on the calling thread. A second `parallel.for`
   immediately after the first therefore *reads the first one's results* — the calls do
   not overlap, ever.

## Worked examples

### Element-wise transform into a preallocated array

```ts
import console from "std/console";

let base = [10, 20, 30];
let out = [0, 0, 0];
parallel.for(0..out.length, (i) => { out[i] = base[i] + 1; });
console.log(out.join(",")); // 11,21,31
```

Three facts hide in this one-liner. `out` is allocated at full length *before* the call —
iterations fill slots, they do not append (`.push` on a captured array is `CP3902`
anyway). The write `out[i]` uses the body's own induction variable `i`, which is the one
indexed write the checker can prove disjoint across iterations (next section). And the
read `base[i]` may use any index expression, because reads are always allowed — only
writes are policed.

### In-place doubling

```ts
let numbers = [1, 2, 3, 4, 5];
parallel.for(0..numbers.length, (i) => {
  numbers[i] = numbers[i] * 2;
});
console.log(numbers.join(",")); // 2,4,6,8,10
```

Reading and writing the *same* slot within one iteration is the blessed pattern twice
over: the write is provably iteration-private, and the read therefore sees this
iteration's own input, never a neighbour's output. Element-wise independence is the whole
safety story — the moment iteration `i` needs a value iteration `i − 1` writes, the
iterations are no longer independent and `parallel.for` is the wrong shape (see the
pitfalls).

### Squares, and the empty range

```ts
let squares = [0, 0, 0, 0];
parallel.for(0..squares.length, (i) => { squares[i] = (i * i) as f64; });
console.log(squares.join(",")); // 0,1,4,9

let empty: f64[] = [];
parallel.for(0..0, (i) => { empty[i] = (i) as f64; });
console.log(`${empty.length}`); // 0 — body never runs
```

Note that `0..3` over a four-element array (as in the test suite's `slots` example) writes
slots `0, 1, 2` and leaves slot `3` at its initial value: the range and the array need not
agree, and disagreement is not an error — it is just indices you chose not to visit.

## The indexed-write exception, precisely

The capture rules ban writing captured state (`CP3902`). For indexed writes into a
captured array the ban has exactly one carved-out exception, and its precision is the
point:

> You may write `a[i] = …` inside `parallel.for` when `a` is captured *and* `i` is that
  `parallel.for`'s own induction variable — the bare parameter itself, used directly as
  the index.

Why this shape and no other: the range visits each `i` exactly once, so each iteration
writes a *different* slot of `a`. Disjointness is not argued at runtime or entrusted to
discipline — it follows from the construct, and the checker (which knows the induction
variable's name) can verify it statically. Every deviation breaks the proof and is refused
with `CP3901` ("only parallel.for's own induction variable is allowed as the index (a
computed index cannot be proven disjoint)"):

```ts
// fails with CP3901 — j is a captured variable, not the induction variable
let a = [1, 2, 3];
let j = 1;
parallel.for(0..a.length, (i) => { a[j] = 0; });
```

Consequences and neighbours of the rule:

- **The exception does not exist in `run` or `reduce`.** Their closures have no
  `parallel.for` induction variable, so *any* indexed write to captured state inside them
  is `CP3901` — `slots[0] = 1` in a `run` closure included, even though only one closure
  writes it. In `run`, return the value instead; in `reduce`, return the next accumulator.
- **Reads are unrestricted.** `base[i]`, `base[j]`, `base[i * 2]` — any index expression
  may be *read*. The asymmetry is deliberate: concurrent reads need no proof.
- **Locals may be derived from `i` freely.** `const cell = i * 3; out[i] = cell as f64;`
  is legal — the *index* is still the bare `i`; only the value is computed. (`cell` is
  closure-local state, which no rule restricts.)
- **The array must be pre-sized.** Slot writes store into existing slots; writing past the
  end is an out-of-range error, not growth. Allocate to the range's length first, as in
  every example above.
- **One slot, one writer — by construction.** Because the range yields each index once, no
  two iterations of the same call can write the same slot *through this pattern*. Two
  *sequential* `parallel.for` calls may of course write the same slots — the barrier
  between calls orders them.

## Scheduling: chunks, grain, and the load-balance caveat

Verified from the runtime, the range is not dispatched iteration by iteration. It is split
into **balanced contiguous chunks**: the first `total % chunks` chunks receive one extra
element, and each chunk is a plain sequential loop over its sub-range on whichever pool
thread takes it. Chunk indices are handed out in unspecified order as workers become free;
the calling thread blocks at the barrier until the last chunk returns.

The chunk count is computed, not chosen by you:

- **Desired:** eight chunks per worker of scheduler concurrency (logical processors) —
  deliberate oversubscription, because logical processors are not equal (performance and
  efficiency cores), and extra queued chunks let a fast worker pick up work while a slow
  one finishes its current chunk. The ordered barrier, not the schedule, is what keeps
  results stable.
- **Grain guard:** never split below **1024 elements per chunk**. The chunk count is
  `min(8 × workers, floor(total / 1024))`, floored at `1`. A range under 1024 elements
  therefore collapses to a single chunk and runs *inline on the calling thread* — no
  dispatch, no speedup, no overhead either. (For scale: at a million elements on the
  runtime's 20-logical-CPU reference host that is 160 chunks of roughly 6,250 elements.)
- **Nested calls collapse to one chunk**, exactly as in `run`: a `parallel.for` inside a
  pool closure runs inline on that thread.

The load-balance caveat follows directly from "contiguous chunk, taken as a unit": if
per-iteration cost is wildly uneven *and correlated with position* — early iterations
expensive, later ones trivial (a search that cheapens as it goes, a solver whose first
cases are the hard ones) — then the chunk containing the expensive head is paced by its
slowest iterations, on one thread, while other workers finish their cheap chunks and idle
at the barrier. The 8× oversubscription shrinks this tail (chunks are smaller than worker
count) but cannot split a chunk already running. Practical responses, in order: shrink the
exposure by ordering the range so costs interleave (hard to know in general); restructure
genuinely uneven work so cost is per-chunk predictable; or accept that this workload's
parallelism is latency-bound by its heaviest contiguous region and measure before
optimising further. What you may not do is assume the scheduler rebalances *within* a
chunk — it does not.

The symmetric caveat for *uniform* work: chunking is why `for` scales gracefully to a
million iterations where a hand-written [`run`](./run.md) list could not. The grain guard
is the runtime refusing to pay scheduling costs for ranges too small to matter.

## Ordering: what is promised, what is not

- **Promised:** every index in the range is visited exactly once per call (unless a throw
  intervenes — below); every slot write of the `a[i]` pattern is complete and visible when
  the call returns; calls are barriers with respect to each other and to the calling
  thread's subsequent code.
- **Not promised:** the order iterations execute in, relative to each other — within a
  chunk they run in index order on one thread, but chunks interleave arbitrarily across
  threads, so a chunk starting at index 500,000 may run entirely before the chunk starting
  at 0. Side effects visible outside the slot pattern (printing from inside the body,
  mutating state through a helper) therefore appear in unspecified order. If order
  matters, emit it after the call, from the filled slots, on the calling thread.
- **Reads of slots other iterations write are your race.** `out[i] = out[i - 1] + 1` reads
  a slot being written concurrently by a neighbouring iteration; the checker allows the
  read (reads are always allowed), but the value you get depends on scheduling, because no
  ordering exists between the two iterations of the same call. The exception's proof
  covers *disjoint writes*, not *ordered reads*. Element-wise independence is a semantic
  obligation the checker cannot fully state for you — keep each iteration reading only
  inputs (or its own slot).

## Errors

The dispatch machinery is shared with [`parallel.run`](./run.md), and so are the error
semantics:

- **Dispatched case** (more than one chunk: a large range on a multi-worker machine): a
  throw escaping a chunk is captured at the task boundary, remaining chunk dispatch is
  cancelled, and the runtime terminates the process with the error. No result is delivered
  — the function returns `undefined` only on success — and a `try`/`catch` around the call
  cannot intercept the scheduler-path termination. Slot writes already performed by
  finishing iterations are moot: the program has ended.
- **Inline case** (single chunk — small range, nested call, or single-worker machine): the
  chunk loop runs on the calling thread, so a throw propagates like an ordinary throw to
  the nearest handler, stopping the loop at the throwing iteration. Writes from earlier
  iterations remain visible to a catching caller.

Same practical rule as everywhere in this subchapter: validate inputs before dispatch, and
don't throw routine per-element failures from the body. If a per-element failure is
expected data (this row didn't parse, that candidate was rejected), *record it in the
element's slot* in a form the caller can interpret after the barrier — that is safe in
every dispatch mode.

## `for` versus `run` versus the plain loop

| Your situation | Reach for | Why |
| --- | --- | --- |
| Same operation over a range; output stored per index (in-place transform, fill) | `parallel.for` | Range-generated iterations; the `a[i]` slot pattern; chunked scheduling with grain guard |
| One combined answer from a range (sum, max, count) | [`parallel.reduce`](./reduce.md) | Folding without materialising per-element results; ordered chunk combine |
| A few distinct, heavy, individually-written jobs; caller wants each answer | [`parallel.run`](./run.md) | One task per named closure; results in argument order; heterogeneous code per task |
| Tiny range / trivial body | Plain `for` loop | Sub-grain ranges run inline anyway; hand-written iteration count pays no dispatch cost and reads plainly |
| Iteration `i` needs iteration `i − 1`'s output (prefix, recurrence, scan) | Plain loop (or a dedicated scan algorithm) | `for` iterations are unordered across chunks; neighbour reads race by design |
| The body awaits, locks onto a connection, or holds live state | `async` on a loop, or a worker | No event loop on pool threads; `async` bodies are `CP3912` |

The `for`-vs-`run` line in one sentence: **`run`'s tasks are written in the source;
`for`'s iterations are generated by a range.** If you would write the same arrow a
thousand times, you want `for`. If each closure carries genuinely different code that you
can name, you want `run` — its results array is addressed by argument position, which is
exactly the addressing named jobs want. When the range is small, both lose to the plain
loop, and `for` at least degrades gracefully (inline, sequential, correct) instead of
paying per-closure dispatch.

## Common pitfalls

1. **Computed-index writes.** `a[j]`, `a[i + 1]`, `a[i * 2]` as *targets* are `CP3901`,
   however disjoint they look to you. The proof admits the bare induction variable only;
   derive values into locals and write `a[i]`, or restructure. (Reads by computed index
   remain legal.)
2. **Appending instead of filling.** `.push` on a captured array is `CP3902`, and slot
   writes past the end throw. Preallocate to the range's length; treat `parallel.for` as a
   fill/transform, not a builder. Collect-then-combine shapes belong to `run` (returns) or
   post-call loops over slots.
3. **Reading a neighbour's in-progress output.** `out[i] = out[i - 1] + …` compiles —
   reads are unrestricted — and races. The checker proves writes disjoint; ordering
   between iterations is yours to keep element-wise.
4. **Assuming range order in side effects.** Logs and helper mutations from inside the
   body interleave by chunk schedule. Emit ordered output after the barrier, from the
   slots.
5. **Expecting speedup on small ranges.** Under the 1024-element grain there is one chunk
   and it runs on your own thread. A 50-element `parallel.for` is a plain loop with
   heavier syntax; write whichever reads better.
6. **Chasing the load-balance tail with more threads.** Contiguous chunks are the
   scheduling quantum; when cost correlates with position, the heavy chunk paces the call.
   Oversubscription (8×) mitigates but does not split running chunks — restructure the
   work mapping, don't just widen.
7. **Non-inline bodies and wrong arities.** The body must be an inline arrow taking
   exactly the index — a named function, a two-parameter arrow, or a missing body are
   `CP3401`/`CP3403`. Call helpers inside the arrow.
8. **Throwing routine per-element failures.** In the dispatched case that terminates the
   process; record expected failures in the slot and interpret them after the call.

## Recap

1. `parallel.for(range, body)` visits each index of a half-open range exactly once,
   returns `undefined`, and bars the calling thread until every iteration completes. The
   index is `isize` (native 64-bit) — cast for arithmetic.
2. The blessed write is `a[i] = …` with `i` the body's own bare induction variable:
   disjoint by construction, hence `CP3901`- legal. All other captured writes — including
   any indexed write in `run`/`reduce` — are refused; preallocate slots, never append.
3. Scheduling is balanced contiguous chunks (eight per worker desired, 1024-element grain
   minimum, single inline chunk below that and when nested). Chunk order is unspecified;
   results-as-effected are complete at the barrier.
4. Load balance is chunk-shaped: position-correlated cost variance leaves a tail no amount
   of width splits. Keep iterations element-wise independent; neighbour reads race by
   design.
5. Choose `for` over `run` when iterations are range-generated; choose `run` for a few
   named, distinct jobs; choose a plain loop for small ranges and for genuinely sequential
   dependencies.

## Next step

Back to the [parallel index](./index.md) for the whole-pool map, or sideways to
[`parallel.run`](./run.md) and [`parallel.reduce`](./reduce.md) for the two spellings this
one is most often confused with.
