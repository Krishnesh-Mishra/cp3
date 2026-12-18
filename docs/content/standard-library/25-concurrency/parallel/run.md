---
title: "parallel.run — named independent tasks, ordered results"
---
`parallel.run(f1, f2, …, fN)` runs each closure you list as an independent task on the
pool and collects what they return into an array — **in the order you listed them**, not
the order they finished. It is the spelling for work that arrives as a fixed handful of
named jobs: "score these four segments", "evaluate these three candidate strategies",
"compute this total from both halves". If your work is instead one range of identical
iterations, [`parallel.for`](./for.md) is the shape; if the range folds into a single
answer, [`parallel.reduce`](./reduce.md) is. This page covers `run`'s one contract in
full: who runs, what may be captured, what the results mean, and what happens when a task
throws.

## Definition

```ts
parallel.run(...closures: (() => T)[]): T[]
```

Read the signature piece by piece:

1. **Any number of closures — at least one.** Zero closures is an arity error (`CP3403`:
   "parallel.run takes at least one callable"). One closure is legal and runs inline on
   the calling thread (see the cost model below); the array simply has one element.
2. **Every closure takes no parameters.** The runtime calls each closure with no arguments
   — there is nothing to pass, because each closure is written for its own job and reads
   whatever it needs from captured (read-only) variables. A closure declaring a parameter
   is refused (`CP3912`).
3. **Every closure is synchronous.** `async` closures are refused (`CP3912`): pool threads
   have no event loop, so an `await` inside would never be driven. This is a shape rule,
   not a suggestion — it fires even if the body never actually awaits.
4. **Every closure returns the same kind `T`.** The result is a homogeneous `T[]`, so
   mixed returns have no defined element type and are refused (`CP3904`). Literal returns
   widen to their base kind; a variable or helper's declared return type must match
   exactly.
5. **Each argument must be an inline arrow written at the call site.** `parallel.run(42)`
   is refused, and so is a named function passed by name. Helpers are welcome *inside* the
   arrows — call them there.

The call itself is synchronous: the calling thread blocks until every task has finished,
then the results array exists, complete, on the calling thread. There is no promise to
await and no handle to poll.

## A worked example, word by word

The shape to internalise first is: independent sub-computations, each returning a partial
answer, combined by the caller in a known order. Here each of two closures sums `i*i` over
its own slice with an ordinary loop, and a third reads a captured variable:

```ts
import console from "std/console";

function sumSquares(lo: f64, hi: f64): f64 {
  let total: f64 = 0;
  let i: f64 = lo;
  while (i < hi) {
    total = total + i * i;
    i = i + 1;
  }
  return total;
}

let base: f64 = 10;
let results = parallel.run(
  () => base + 1,
  () => sumSquares(0, 5),
  () => sumSquares(5, 10)
);
console.log(`${results[0]},${results[1]},${results[2]},${results.length}`);
let combined = results[0] + results[1] + results[2];
console.log(`${combined}`);
```

This program prints:

```text
11,30,255,3
296
```

Step by step:

1. `sumSquares` is an ordinary module-level helper. Nothing about it is parallel-specific:
   it takes two numbers, loops locally, and returns a number. Helpers like this are the
   workhorses inside pool closures — the arrow below is a one-line adapter that fixes the
   helper's arguments.
2. `let base: f64 = 10;` is captured by the first closure and *read* (`base + 1` → `11`).
   Reads of captured state are always allowed. Note the annotation: `base` must be an
   `f64`, because the other closures return `f64` and every closure in a `run` call must
   return the same kind. An unannotated `let base = 10` would resolve to a non-`f64`
   integer kind, and the call would be refused as mixed (`CP3904`) — the kinds are
   checked, not guessed.
3. Each `() => …` arrow is a task. It takes no parameters, returns a value, and reads only
   what it captured. The two `sumSquares` tasks share no mutable state; each accumulates
   into its own local `total` inside the helper.
4. `results` is a `f64` array of length 3, in argument order: `results[0]` is the first
   closure's `11`, `results[1]` the first slice's `0+1+4+9+16 = 30`, `results[2]` the
   second slice's `25+36+49+64+81 = 255` — regardless of which pool thread finished first.
5. The combination (`results[0] + results[1] + results[2] = 296`) happens on the calling
   thread, after the call returns. That is the design, not a leftover: the pool returns
   values, the caller combines them.

Two smaller shapes from the test suite round out the picture. A single closure is legal —
`parallel.run(() => 5)` yields a one-element array — and closures may return any one kind
consistently, strings included:

```ts
let single = parallel.run(() => 5);
console.log(`${single[0]}`); // 5

let words = parallel.run(() => "a", () => "b", () => "c");
console.log(`${words[0]}${words[2]}`); // ac
```

`words[2]` is `"c"` because position 2 holds the third closure's result. Position is
identity here: the array index *is* the argument index.

## Ordering guarantees — the one promise `run` makes

The pool executes tasks concurrently, in whatever order threads become available, and
tasks finish in unpredictable order. The contract that makes that usable is on the
*results*: task *k*'s return value is stored in slot *k*. The runtime writes each result
into its own argument-indexed slot, so completion order cannot leak into the array.
Consequences worth internalising:

- **You may index by meaning.** If closure 0 scores segment A and closure 1 scores segment
  B, `results[0]` is segment A's score forever, on every run, on every machine. Reordering
  tasks changes the array; reordering *completion* does not.
- **You may not infer execution order from results.** `results` tells you where each
  answer belongs, never when it was computed. Any logic that depends on "task 2 ran after
  task 1" is already broken; put that logic on the calling thread, after the call, using
  the results.
- **Side effects inside tasks are unordered.** If two closures both print, either may
  print first. If a task calls a helper that mutates module-level state, those mutations
  race — the checker bans *direct* writes to captured variables inside the closure body,
  but a helper you call is your responsibility: keep helpers pure functions of their
  arguments and read-only captures.

Contrast this with [`parallel.for`](./for.md), where there is no results array at all and
iteration order is likewise unspecified — the indexed-write discipline there is what makes
unordered execution safe.

## Captures: read freely, write never, combine after

The closure-capture rules are the same for every `parallel.*` spelling (the [index
page](./index.md) states the contract once); `run` shows them at their most tempting to
break, because named tasks invite a shared accumulator. Resist exactly as follows:

```ts
// Refused with CP3902 — do not write this
let total = 0;
parallel.run(() => { total = total + 1; });
```

Reassigning a captured variable inside a pool closure is `CP3902`, full stop — as are
`total++`, compound assignment, `.push` on a captured array, and field writes on captured
objects. The compiler is not accusing you of writing racy code; it is refusing to emit
*any* write to state another thread may be reading, because the borrow is non-owning and
shared. The legal shapes are:

- **Return the value; combine on the caller.** `() => partialSum(...)`, then add the slots
  after the call. This is the worked example's whole pattern.
- **Declare the state inside the closure.** Scaffolding locals (`let t = 3; return t +
  1;`) are closure-local and freely mutable — they live and die on whichever pool thread
  ran the task.
- **Read captured state as inputs.** `() => base + 1`, `() => data[i]`-style reads of
  captured arrays (reading by a computed index is fine; it is *writing* by one that needs
  `parallel.for`'s proof) are the intended use.

One subtlety: captured variables are borrowed, not copied. That is safe only because the
call is synchronous — the caller blocks, so nothing can mutate or destroy the captured
values while pool threads read them. It also means a closure can never legitimately
observe a later value of a captured variable: there is no "later", the call is over before
the caller runs again. If a design needs tasks to see updated state mid-flight, it needs
messages (a worker), not the pool.

## The closure shape rules, and why they exist

Three refusals guard `run`'s arguments, all under `CP3912` except mixed returns:

1. **No parameters.** `parallel.run((value: f64) => value)` fails with "a parallel.run()
   closure takes no parameters: the call runs each closure with no arguments". There is no
   argument to give — each closure is a self-contained job. If two jobs differ only by a
   value, capture the value in two arrows (`() => work(a)`, `() => work(b)`), or use
   [`parallel.for`](./for.md) over indices.
2. **No `async`.** `parallel.run(async () => 1)` fails with "a parallel.* closure cannot
   be async: parallel.* is synchronous and its pool threads have no event loop, so an
   await inside the closure would never be driven". Split the work instead: await whatever
   is asynchronous *before* the call, then hand the pool plain values to compute over.
   (For genuinely asynchronous fan-out, you want promises on a loop or workers — see
   [Workers: file and inline entries](../02-workers.md).)
3. **No type parameters.** A generic arrow (`<T>() => 1`) fails with "a parallel.run()
   closure cannot be generic: the call site has no argument to infer its type parameters
   from". Type inference needs a call site with arguments to infer *from*; `run` provides
   none. Instantiate concretely instead: write the closure for the one `T` you need, or
   call a generic helper from inside a non-generic arrow, where the helper's call site
   does carry arguments.
4. **One return kind.** `parallel.run(() => 1, () => "two")` fails with `CP3904`: the
   result is a homogeneous array, so mixed closures have no element type. Fixes, in order
   of preference: make every closure return the common type (annotate helpers and captured
   variables so kinds line up — see the worked example's `base: f64`); return a common
   union/record shape from every closure; or split into two `run` calls with separate
   arrays.

A related shape trap: a block-body closure with no `return` returns `undefined`, which
mismatches a value-returning sibling (`CP3904`). If a closure uses braces, give it an
explicit `return` of the common kind.

## Errors: what happens when a task throws

This is the part of `run`'s contract to read twice, because it splits in two — and the
split is a property of how the call was dispatched, not of your code.

**The common case: several tasks, dispatched to the scheduler.** If a task throws, the
exception is captured at the task boundary, the remaining work in the region is cancelled
(sibling tasks that have not started are not called), and the failure is re-raised on the
waiting thread — where the parallel runtime terminates the process with it. Verified
behaviour: a two-task `parallel.run` whose second task throws prints the runtime's
terminate message, delivers **no results array**, runs nothing after the call, and cannot
be intercepted by a `try`/`catch` around the call. The first error wins; there is no
partial-results outcome to recover from. (A sibling task already in flight may still run
to its end — cancellation stops *dispatching*, it does not reach inside a running closure
— but its result is discarded with everything else.)

**The inline case: a single task.** `parallel.run(() => …)` with one closure collapses to
one chunk and executes on the calling thread, where a throw propagates like any ordinary
throw — catchable by the nearest `try`/`catch` around the call. The same collapse happens
for nested calls (see below) and on a machine reporting one worker of parallelism.

Design consequences:

- **Do not write task bodies that throw expected failures.** Range errors, parse failures,
  "no solution" outcomes — anything routine — should come back as *values*: an `f64`
  sentinel, a bool-plus-value record, a union. Decide at the task boundary, while the pool
  can still deliver the answer.
- **Validate before you dispatch.** Inputs a task cannot handle should be rejected on the
  calling thread, before `run`, so the pool only ever sees total (non-throwing) closures.
- **Never let correctness depend on which path a throw takes.** "It worked in my
  `try`/`catch` test" with one task tells you nothing about the two-task call. If a
  failure must be catchable, it must be a returned value in *every* shape.

Note what is *not* here: there is no per-task error slot, no "results[1] is the error"
convention, and no way to ask the pool to keep going after a failure. `run` is
all-or-nothing: either every task returns and you get the array, or the program ends
(dispatched case).

## Cost model: when `run` beats a loop, and when it loses

Each closure becomes one task, handed to the bounded scheduler; the calling thread waits
at a barrier for the slowest task. Idealised latency, in abstract units (illustrative, not
measured):

- Sequential calls: `t1 + t2 + … + tN`.
- With `run` across `P` genuinely parallel workers: roughly `max(t1, …, tN)` if `N ≤ P`,
  or the makespan of packing `N` tasks onto `P` workers if `N > P` — **plus** dispatch and
  join overhead `D`.

`run` wins when the tasks are individually heavy and roughly balanced, so the parallel
makespan is dominated by one task's arithmetic and `D` is lost in the rounding. It loses —
badly — in three common shapes:

1. **Trivial tasks.** `parallel.run(() => 1 + 1, () => 2 + 2)` spends the full handoff
   cost to save nothing. The scheduler cannot help by chunking, either: unlike
   `for`/`reduce`, `run` has no grain guard, because its task count is the literal list
   you wrote. A hundred one-line closures are a hundred dispatches. If the work reads as a
   loop, write a loop.
2. **One straggler among many.** Latency is set by the slowest task. If one closure does
   95% of the work, `run` saves at most the remaining 5% minus overhead. Balance the
   slices yourself (see the worked example's equal-width ranges) or choose `for`/`reduce`,
   whose chunking balances for you.
3. **More tasks than sense.** Width is capped by the machine's parallelism. Listing 1,000
   closures does not create 1,000-way parallelism; it creates 1,000 dispatches queued onto
   the same bounded workers, plus whatever the queue costs. When the task set is really
   "one range, same operation", that is [`parallel.for`](./for.md)'s job, with its
   chunking and grain guard.

A useful sanity check before reaching for `run`: could you name the tasks? `run` shines
when the closures are genuinely distinct jobs with distinct code, each heavy enough to
matter. If you are writing the same arrow body N times with different captured constants,
you probably want a range — `for` for side effects into slots, `reduce` for one folded
answer.

## `run` versus its neighbours

| Your situation | Reach for | Why |
| --- | --- | --- |
| A few distinct, heavy, independent computations; caller wants every answer | `parallel.run` | One task per named job; results in argument order |
| One range, same operation per index, answers stored per index | [`parallel.for`](./for.md) | Chunked range scheduling; the indexed-write slot pattern; no result array to assemble |
| One range, same operation per index, one combined answer | [`parallel.reduce`](./reduce.md) | Chunked folding + ordered combine; no per-element array in between |
| Trivial or tiny work; a loop over a handful of elements | A plain `for`/`while` loop | Dispatch cost dominates; the loop *is* the fast path |
| Work awaits, does I/O, holds connections, or must live and evolve | `async` on a loop, or a `Worker` ([Workers: file and inline entries](../02-workers.md)) | Pool threads have no loop and closures may not `async` (`CP3912`) |
| Tasks must produce *different* result types | Separate `run` calls, or a common union/record return | One call yields one homogeneous `T[]` (`CP3904`) |

Two of these deserve a sentence each. **`run` vs `for`:** `run`'s tasks are written out
one by one in source, so the task count is small, fixed, and visible; `for`'s iterations
are generated from a range, so the count can be a million without a million arrows. If you
cannot write the tasks down individually, you want `for`. **`run` vs sequential calls:**
the honest alternative to `run` is usually just calling the helpers one after another on
the calling thread. `run` earns its overhead only when the helpers are heavy *and*
independent — if task 2 needs task 1's answer, there is nothing to parallelise and the
sequential call sequence is the correct program.

## Nesting: legal, inline, and not a multiplier

A closure may itself call `parallel.run` — through a helper, as the test suite does:

```ts
function innerSum(): f64 {
  let inner = parallel.run(() => 10, () => 20);
  return inner[0] + inner[1];
}
let outer = parallel.run(() => innerSum(), () => 3);
console.log(`${outer[0] + outer[1]}`); // 33
```

This works because the runtime collapses nested calls to a single inline chunk on the pool
thread already running the outer task: the inner closures execute sequentially, on that
thread, without touching the scheduler. Correct — and exactly as parallel as the outer
call was. Nesting is a code-organisation tool (a helper that happens to use the pool),
never a width multiplier. If you are nesting for speed, flatten the structure into one
call.

## Common pitfalls

1. **Writing to a captured accumulator.** `total = total + x` inside a task is `CP3902`.
   Return the partial; add the slots after the call. The checker saves you from shipping
   the race — meet it halfway and shape the code as values-in, values-out.
2. **Mixed return kinds by accident.** One closure over an `f64` helper and one over an
   unannotated integer variable is `CP3904`. Annotate captured variables and helpers so
   every closure visibly returns the same `T`.
3. **Parameters, `async`, or generics on the arrows.** All three are `CP3912` shape
   errors. Capture values instead of passing them; do async work before the call;
   instantiate generics inside a concrete arrow.
4. **Letting tasks throw routine failures.** Dispatched throws terminate the process with
   no results; only the single-task inline case is catchable, and relying on that
   difference is fragile. Encode expected failure as a returned value.
5. **Expecting completion order in the array.** Results are written to argument slots;
   finish order is invisible by design. Code that "works because task 1 finishes first" is
   a latent bug — don't write it.
6. **A hundred trivial closures.** `run` has no grain guard: its dispatch cost is paid per
   closure you write. Heavy, balanced, nameable tasks only.
7. **Mutating shared state through a helper.** The capture checker scans the closure body,
   not your helpers' bodies. A helper that increments a global makes task results
   order-dependent even though every direct rule is obeyed. Keep helpers pure.

## Recap

1. `parallel.run(f1, …, fN)` runs nullary synchronous arrows as tasks and returns `T[]` in
   argument order, on the calling thread, after blocking until all finish.
2. Closures capture read-only; results are returned and combined by the caller.
   Parameters, `async`, and type parameters on the arrows are `CP3912`; mixed return kinds
   are `CP3904`.
3. Ordering is positional, never temporal: slot *k* always holds task *k*'s value,
   whatever order tasks completed in.
4. A throwing task in a dispatched (multi-task) call terminates the process with no
   results; a throw in the single-task inline case propagates catchably. Encode expected
   failures as values; validate before dispatch.
5. `run` wins for a few heavy, balanced, independent, nameable tasks. Ranges belong to
   `for`/`reduce`; trivial work belongs in a plain loop; waiting work belongs on a loop or
   in a worker.

## Next step

[`parallel.reduce`](./reduce.md) — when the tasks are really one range folded into one answer: the latency arithmetic, the floating-point ordering trap, and what the initial value does and does not promise.
