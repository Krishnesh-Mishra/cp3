---
title: "syncParallel.reduce — folding a range into one answer"
---
`syncParallel.reduce(range, initial, body)` folds a whole range into a single value: start
from `initial`, visit every index once, and let `body(acc, i)` produce the next
accumulator. It is the spelling for "sum this", "best so far", "count by category" — any
question whose answer is one value computed from a range. This page earns its length as
much from *when the fold cannot be parallelised* as from when it can: the latency
arithmetic that justifies `reduce`'s existence, the floating-point ordering trap, what the
initial value really promises, and the boundary where the compiler quietly falls back to a
sequential fold and your speedup evaporates.

For the asynchronous version, use `await parallel.reduce(...)`. Import the receiver from `"std/concurrency"`. See [parallel computation](./index.md) for capture rules.

## Definition

```ts
syncParallel.reduce(range, initial: U, body: (acc: U, i: isize) => U): U
```

1. **`range`** is a half-open `start..end` range, exactly as in
   [`syncParallel.for`](./for.md). `i` is the signed index width (`isize`, lowered to a native
   64-bit integer) — cast it for arithmetic, as in `(i as f64)`.
2. **`initial`** is the starting accumulator, of some type `U`. It is also the answer for
   an empty range: `syncParallel.reduce(0..0, 7, …)` returns `7` without ever calling `body`.
   Its type must be a copyable *value* type — a number, string, bool, array, record, enum,
   or a union/option of those — because the accumulator is copied once per element
   (`CP3913` if it is a class instance, handle, promise, or function).
3. **`body`** is an inline synchronous arrow taking `(acc, i)` and returning the next `U`.
   It may not be `async` (`CP3912`), and it may not write captured state
   (`CP3902`/`CP3901`) — the accumulator it *returns* is the channel for progress, not any
   shared variable.
4. **The result** is one `U`, returned on the calling thread after the calling thread
   unblocks. The semantics are defined as the left-to-right sequential fold:

```text
acc = initial
for i in start ..< end:
  acc = body(acc, i)
result = acc
```

Hold onto that definition. Everything else on this page — chunking, combining, the
exactness guard — is an implementation of it that is allowed to change *how* the work is
scheduled only when it can prove the result (and, for pure proven bodies, every observable
effect) is the same.

## Worked examples

### Sum, product, extreme

```ts
import { syncParallel } from "std/concurrency";
import console from "std/console";

let total = syncParallel.reduce(1..101, 0, (sum, i) => sum + (i as f64));
console.log(`${total}`); // 5050

let prod = syncParallel.reduce(1..5, 1, (acc, i) => acc * (i as f64));
console.log(`${prod}`); // 24

let best = syncParallel.reduce(0..5, 0, (best, i) => (i as f64) > best ? (i as f64) : best);
console.log(`${best}`); // 4
```

Three folds, three identities. The sum starts at `0`, the additive identity: adding it
changes nothing. The product starts at `1`, the multiplicative identity. The maximum
starts at `0`, which works *because every element of `0..5` is ≥ 0* — see "Identity is a
promise you make" below for what happens when that assumption fails.

### Empty and single-element ranges

```ts
import console from "std/console";
import { syncParallel } from "std/concurrency";
let empty = syncParallel.reduce(0..0, 7, (acc, i) => acc + (i as f64));
console.log(`${empty}`); // 7 — body never runs, initial value returned
```

The test suite pins the boundary shapes directly: `9..9` returns the initial value for sum
(`0`), product (`1`), and max alike; `9..10` folds exactly one element. If your range can
be empty, your initial value must be the correct answer for "nothing" — not a placeholder.

### A record accumulator: histogram

The accumulator need not be a number. A record of counts folds just as well, provided the
body *rebuilds* the record rather than mutating shared state:

```ts
import console from "std/console";
import { syncParallel } from "std/concurrency";
let hist = syncParallel.reduce(0..10, { even: 0, odd: 0 }, (acc, i) =>
  i % 2 === 0
    ? { even: acc.even + 1, odd: acc.odd }
    : { even: acc.even, odd: acc.odd + 1 }
);
console.log(`${hist.even},${hist.odd}`); // 5,5
```

Read the body as a pure function of `(acc, i)`: it consumes the accumulator copy it was
handed and returns a fresh record. That purity is what lets the runtime copy the
accumulator per element, and per chunk, without aliasing surprises. A narrower record
version appears throughout the tests — `syncParallel.reduce(0..5, { sum: 0 }, (acc, i) => ({
sum: acc.sum + (i as f64) }))` — which is the template to copy for multi-field
accumulators (running total plus count plus extreme, and so on).

## Why `reduce` exists: the latency arithmetic

A fair question: why not compute every element in parallel with [`syncParallel.for`](./for.md)
into an array, then fold the array sequentially on the calling thread? Or launch partial
sums with [`syncParallel.run`](./run.md) and add them up yourself? The answer is a serial
fraction that quietly repossesses the whole speedup. Work it numerically, with assumptions
stated plainly — the following is *illustrative arithmetic*, not a measurement of any
machine:

Assume `n = 1,000,000` elements, evaluating one element's term costs 1 unit, combining two
partials costs 1 unit, and `P = 8` workers can genuinely run side by side.

- **Sequential fold.** Evaluate-and-fold on one thread: `n` evaluations and `n` combines,
  all serial — latency ≈ `2n` units, here 2,000,000.
- **Collect in parallel, combine after.** `syncParallel.for` evaluates all `n` terms into an
  array in parallel: latency ≈ `n / P` = 125,000 units. Then the calling thread folds the
  array: `n` combines, serial — 1,000,000 units. Total ≈ 1,125,000 units. The parallel
  phase did its job perfectly and the total is still dominated by the serial combine.
  Worse, if evaluating the terms is *cheap* (the values are already sitting in an array
  and the only work is the combining), this shape gains almost nothing at all: the `n`
  combines were the whole computation, and they all still happen on one thread.
- **The ideal tree.** Combine partials pairwise, in parallel rounds: pass 1 combines
  neighbours, pass 2 combines those results, and so on. Each round halves the number of
  partials, so there are `log2(n) ≈ 20` rounds for `n = 1,000,000`. The *total* number of
  combines is unchanged — `n − 1`, the work is still **O(n)** in total operations — but
  the *depth* (latency) collapses to the rounds, lower-bounded also by total work over
  workers, `n / P`. Latency and throughput are different claims: a tree reduction does the
  same total work as a sequential fold; it just stops doing it one piece at a time.
- **What cp3 actually does.** Not a pairwise tree — and the distinction matters for your
  results (next section). The runtime splits the range into balanced chunks, folds each
  chunk privately, and combines the chunk partials **in chunk-index order on the calling
  thread**. The serial tail is therefore `O(chunks)` combines, not `O(n)`: with the
  runtime's grain guard (at least 1024 elements per chunk), the chunk count is at most `n
  / 1024`, so at `n = 1,000,000` the serial combine is at most about a thousand combines
  against a million elements of parallel work — a serial fraction under 0.1% in this
  model. (On the runtime's 20-logical-CPU reference host, the default at a million
  elements works out to 160 chunks of roughly 6,250 elements: the slowest chunk's fold,
  packed onto workers alongside its peers, plus at most 160 ordered combines.)

That is the honest version of the sales pitch: `reduce` exists so that the combining step
does not re-serialise the computation. Total operations stay `Θ(n)` in every shape above —
nobody gets `n` operations for less than `n` operations — but the latency drops from
"everything, one at a time" to "the largest chunk, plus a short ordered tail", *when the
body qualifies for chunking*. The next two sections draw that boundary precisely.

## Associativity, and what cp3 actually guarantees

### The mathematical requirement

Folding in chunks computes a different parenthesisation of the same operations: the
sequential fold is `(((t0 ⊕ t1) ⊕ t2) ⊕ t3) …` while chunked folding groups each chunk
first, then combines chunk results. Regrouping is valid exactly when the combining
operation is **associative**: `(a ⊕ b) ⊕ c = a ⊕ (b ⊕ c)` for all values involved.
(Commutativity — swapping operands — is a separate property; the runtime combines chunks
in index order, so chunk-level swaps never arise. Manual code that combines partials out
of order would additionally need commutativity.)

Integer addition and multiplication are associative. Maximum and minimum are associative
(and idempotent: `max(x, x) = x`, which is why repeating the initial value per chunk is
harmless for them — see below). Floating-point addition is **not** associative, and this
is not pedantry — it changes bits:

```ts
let a: f64 = 10000000000000000; // 1e16
let leftToRight = (a + 1) - a;   // 0: a + 1 rounds back to a, then a - a = 0
let regrouped = 1 + (a - a);     // 1: a - a = 0 first, then 1 + 0 = 1
```

Same three numbers, same operation, two groupings, different answers. A reduction that
regroups floating-point additions is a *different computation* that happens to agree on
friendly inputs. The perf-parallel test corpus leans on exactly this boundary — terms like
`9007199254740991` (2⁵³ − 1, the largest integer a double represents exactly) beside small
terms — and asserts the parallel result matches the sequential fold.

### cp3's contract: proof first, reassociation never

Here is the part to state carefully, because it is stricter than the textbook version.
CP3's `syncParallel.reduce` does **not** freely reassociate your fold. The compiler only uses
the chunked lowering for bodies it can prove are one of a few exact shapes, and the
runtime re-checks exactness while running:

- `acc + term` from initial `0` over a double accumulator, where `term` never mentions
  `acc` and is proved pure and integer-exact;
- `acc * term` from initial `1`, same conditions;
- the max/min conditional shape (`v > best ? v : best` and its mirror forms), same purity
  conditions;
- `acc + term` over a *native integer* accumulator, any initial value, with checked
  per-element adds.

For the double shapes, every chunk accumulator and every combine step must stay an *exact
integer strictly below 2⁵³*; the runtime additionally proves that the sequential prefix
entering each chunk would also stay exact. Any non-finite, fractional, or oversized
intermediate abandons the chunked attempt and **reruns the sequential fold**, which is
unobservable precisely because the body was proved pure. For every other body — fractional
sums, string concatenation, record accumulators, anything involving `acc` beyond the
proven shapes — the lowering is the sequential fold to begin with.

Practical reading of that contract:

1. **Your result always matches the left-to-right sequential fold** — bit for bit,
   including floating point. That is a stronger guarantee than most parallel libraries
   offer, and the test corpus pins it (fractional harmonic sums over 100,000 terms compare
   equal to the sequential loop).
2. **Speedup is conditional.** A fractional floating-point sum — `acc + 1 / (i + 1)` —
   will *not* take the chunked path, because the intermediates are not exact integers. You
   get the correct sequential answer at sequential speed. If you need a faster
   floating-point reduction, you are changing algorithms (pairwise/tree summation,
   compensated/Kahan summation), and the changed rounding is *your* design decision to
   make explicitly — e.g. by writing the chunks yourself with [`syncParallel.run`](./run.md)
   partials and a combine you chose — not something `reduce` will quietly do to you.
3. **Purity is load-bearing.** The rerun-after-abandonment trick is only sound if
   evaluating a term twice (chunk attempt, then sequential) has no observable effect. A
   body that calls a helper incrementing a global counter, consuming a stream, or doing
   I/O breaks that premise. The compiler's purity proof is conservative and will refuse to
   chunk such bodies — but between "refused, runs sequentially" and "your helper mutates
   while claiming purity" sits your responsibility: keep terms pure functions of `acc`,
   `i`, and read-only captures.

## Identity is a promise you make

The initial value plays two roles, and confusing them is the most common `reduce` bug:

1. **Empty-range answer.** If the range is empty, the initial value *is* the result.
2. **Neutral element.** In a chunked fold every chunk starts from the initial value, and
   the partials are combined with the same operation. The initial value must therefore
   satisfy `initial ⊕ x = x` for every `x` the fold can produce — `0` for sums, `1` for
   products. When it doesn't, the compiler's shape gate refuses the chunked lowering
   (add-from-nonzero, multiply-from-non-one fall back to sequential), so you keep
   correctness and lose speed without any error pointing at the cause.

For extremes the promise is subtler. `max` with initial `0` over a range that can go
negative returns `0`, not the range's maximum:

```ts
import { syncParallel } from "std/concurrency";
let best = syncParallel.reduce(-3..1, 0, (acc, i) => (i as f64) > acc ? (i as f64) : acc);
// 0 — the initial value beats every element (-3, -2, -1, 0)
```

The test corpus pins this boundary on purpose (including the mirror image: min with
initial `100` over `0..5` correctly walks down to `0`). Choose the initial value at or
beyond the extreme you seek — below every element for max, above every element for min —
or seed the fold from the data itself when the range is provably non-empty. There is no
universal "identity" for max over arbitrary reals; the initial value *is* your domain
assumption, written down.

One more identity subtlety for records: each field's initial component must be that
field's neutral element, for the same reason. `{ even: 0, odd: 0 }` works because `0` is
neutral for counting-by-increment in both fields.

## When `reduce` is the wrong tool

Three shapes deserve to be named, because `reduce` will accept all of them and quietly run
them sequentially — correct answers, no parallelism, and a misleading name:

1. **Dependent recurrences.** `acc = acc * 2 + term(i)`, Fibonacci-style steppers,
   anything where the next accumulator depends on the *whole* previous accumulator beyond
   a proven combine shape. Example: `syncParallel.reduce(0..n, 0, (acc, i) => acc * 2 + (i as
   f64))`. Chunking such a fold is not merely unproven — it is *meaningless* without extra
   structure: a chunk starting from `initial` computes a different function than the same
   chunk starting from the true prefix, and combining two chunk *values* with the step
   operation does not reconstruct the sequential result (you would need to compose the
   chunks' step *functions*, not their outputs). The compiler detects the shape (the
   accumulator may appear only as the left operand of the fold) and keeps the sequential
   lowering. Write a plain loop; it says what you mean.
2. **Order-sensitive, non-commutative operations.** String concatenation (`acc + piece`)
   and matrix multiplication (`acc * Mᵢ`) depend on operand order, and chunked combining
   would need to preserve it exactly. CP3 keeps these sequential — a string-concat reduce
   does return the pieces in index order, just one at a time. If order-sensitive work must
   run in parallel, make the order explicit yourself: [`syncParallel.for`](./for.md) into
   per-index slots, then join/compose the slots in index order on the calling thread.
3. **Impure or effectful terms.** A term that reads a mutable global the checker cannot
   see through, advances a generator, or performs I/O cannot be re-evaluated safely and
   cannot be reordered. The purity gate refuses chunking; the fold runs in index order,
   once each. If the effects *are* the point, the work is sequential by nature — or
   belongs in a worker with explicit messages.

And the boundary case that is not "wrong" but merely oversold: **fractional floating-point
folds**, as above. Correct sequential semantics, sequential speed. Reach for `reduce`
there only for the shape and the guarantee, not for a speedup.

## Errors and edge cases

- **Accumulator type (`CP3913`).** Starting a fold from a class instance —
  `syncParallel.reduce(0..3, new Counter(), …)` — is refused: the accumulator is copied per
  element and must be an ordinary value. Rebuild rich accumulators as records of value
  fields, returning a fresh record from the body.
- **Closure shape.** Exactly two parameters, `(acc, i)`, synchronous, inline arrow. Wrong
  arity, non-range first argument, and wrong argument count are `CP3403`/`CP3401` family
  errors; `async` is `CP3912`.
- **Throws.** The blocking call throws or the async job rejects. A failed fold has no final accumulator.
- **Integer overflow (native accumulators).** The exact integer-add lowering uses checked
  adds and the same ordered-prefix proof; overflow anywhere discards the chunked attempt
  and reruns the sequential checked loop, so the observable trap is the sequential one.
  Overflow is never silently wrapped into a plausible-looking answer.
- **Empty ranges** return `initial` without calling `body` (verified above) — including
  for record accumulators.

## Choosing between `reduce`, manual partials, and friends

| Your situation | Reach for | Why |
| --- | --- | --- |
| Sum/product/max/min over a range, integer-exact terms | `syncParallel.reduce` | Proven-shape chunking; result bit-identical to the sequential fold |
| One answer from a range, body not in a proven shape (records, strings) | `syncParallel.reduce` for correctness, a loop if you want honesty | Falls back to sequential; correct, but no speedup to claim |
| Fractional floating-point sum, speed matters more than bit-identical order | Manual chunks (`syncParallel.run` partials + your combine) — a deliberate algorithm change | `reduce` will not reassociate floats for you; choosing a new rounding is your call to make and document |
| Recurrence, order-sensitive concatenation, matrix products | Plain loop, or `for`-into-slots + ordered caller-side join | Chunk combining is invalid or unproven; order must be explicit |
| Per-element answers needed, not one fold | [`syncParallel.for`](./for.md) | `reduce` collapses to one value by design |
| A few distinct heavy jobs | [`syncParallel.run`](./run.md) | Tasks are written-out closures, not a range fold |

## Common pitfalls

1. **Assuming every `reduce` is syncParallel.** Only proven shapes chunk; everything else is a
   sequential fold wearing a parallel name. If the speedup matters, check your shape
   against the list above — integer-exact `+` from `0`, `*` from `1`, max/min
   conditionals, native-integer `+`.
2. **Expecting floating-point reassociation.** `reduce` guarantees the sequential
   rounding, which means fractional sums run sequentially. Complaining that the fast path
   skipped your `1/(i+1)` terms is complaining that it kept its promise.
3. **A non-neutral initial value.** Sum from `5`, max over negatives from `0`, product
   from `0` — each silently changes the answer or forfeits chunking. The initial value is
   a mathematical claim; pick the true identity for your operation and domain.
4. **Mutating the accumulator record in place and expecting chunk semantics.** Return a
   fresh record per step. The copy-per-element contract is value semantics; bodies that
   reach for `acc` as shared scratch space are fighting it (and unproven bodies run
   sequentially anyway).
5. **Side effects hiding in term helpers.** A global counter incremented by the term
   function makes results call-order-dependent. The capture checker cannot see through
   your helper — keep terms pure.
6. **Using `reduce` for a recurrence.** `acc * 2 + term` folds correctly and sequentially;
   it does not fold in parallel, and no combine step fixes that. Write the loop.

## Recap

1. `syncParallel.reduce(range, initial, body)` is defined as the left-to-right sequential
   fold; chunking is an optimisation the compiler applies only with a purity-and-exactness
   proof, never a semantics change.
2. It exists to kill the serial combine: a collect-then-fold shape leaves `O(n)` combines
   on the calling thread, while chunked folding leaves `O(chunks)` — total work stays
   `O(n)`, latency collapses to the largest chunk plus a short ordered tail.
3. Associativity is the mathematical licence to regroup; floating-point addition lacks it
   (bits change with grouping), so cp3 refuses to reassociate floats and reruns
   sequentially instead. Integer-exact `+`/`*` and max/min are the chunkable shapes.
4. The initial value must be a true neutral element for your operation (and the
   empty-range answer). Max-from-`0` over negative ranges is the canonical self-inflicted
   wound.
5. Recurrences, order-sensitive operations, and impure terms run sequentially under this
   name. That is a promise kept, not a bug — but plan your performance expectations
   accordingly.

## Next step

[`syncParallel.for`](./for.md) — the range spelling with no combined answer: per-index slots, the one legal captured write, chunk scheduling and load balance, and when `for` beats `run`.
