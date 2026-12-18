---
title: "parallel.* — the bounded pool"
---
`parallel.*` is CP3's synchronous, bounded native pool for CPU-bound work. It is the tool
you reach for when a piece of pure computation is too expensive to run one step at a time
on the calling thread, the pieces are independent, and every piece can hand its answer
back as a value. This subchapter teaches the three spellings in depth —
[`parallel.run`](./run.md), [`parallel.reduce`](./reduce.md), and
[`parallel.for`](./for.md) — and, just as importantly, teaches when *not* to use any of
them.

Start from the geography in [the concurrency mental model](../01-mental-model.md): each
event loop runs your code on one thread, module state belongs to that loop, and nothing is
shared unless a mechanism says so. `parallel.*` is one of those narrow mechanisms. It does
not add a loop, it does not create a worker program, and it does not make a variable
shared. For the duration of one call it *borrows* pool threads, runs your closures on
them, and returns their results to the calling thread — which blocked the whole time.
Everything in these pages follows from that one sentence.

## Definitions

1. **The pool** is a bounded set of native worker threads managed by the runtime
   scheduler. "Bounded" matters: the amount of parallelism is the scheduler's concurrency
   (the machine's available parallelism, resolved once), not a number you can raise by
   writing more work. Asking for more chunks reschedules the same bounded capacity; it
   does not mint more cores.
2. **The calling thread** is the thread that executes the `parallel.*` call site — usually
   your event-loop thread. It blocks until every closure finishes. There is no promise, no
   callback, and no "check later" handle: when the call returns, all the work is done and
   all the results are present.
3. **A pool closure** is a synchronous inline arrow passed directly to `parallel.for`,
   `parallel.reduce`, or `parallel.run`. It runs on a pool thread. It cannot be `async`,
   because pool threads have no event loop to drive an `await` (`CP3912`).
4. **A capture** is a variable from the enclosing scope that a pool closure reads.
   Captures are read-only borrows for the duration of the call: reads are allowed, writes
   are refused (`CP3902`, and `CP3901` for indexed writes the compiler cannot prove
   disjoint). The synchronous contract is what makes the borrow safe — the caller cannot
   move on and invalidate the captured values while pool threads are still reading them.
5. **A chunk** is a contiguous sub-range of work. `parallel.for` and `parallel.reduce`
   split their range into balanced chunks (first chunks may carry one extra element) and
   hand chunks to the scheduler; a chunk may run before, after, or beside any other chunk.
   Chunk boundaries are a scheduling detail, never something your results may depend on.
6. **A result** is a value a closure *returns*. Pool closures do not accumulate into
   shared counters, append to shared arrays, or update shared objects — the checker
   refuses those writes. Results travel back to the calling thread and are combined there,
   in a defined order.

## The map: four different answers to "run this elsewhere"

CP3 has several ways to put work on other threads or other turns of a loop. They look
similar from a distance — "something else runs my code" — and they are routinely confused.
Here they are side by side, with the question each one answers:

| Mechanism | Where the work runs | Who waits, and how | What may cross back |
| --- | --- | --- | --- |
| `async` / `await` on your own loop | The same thread, a later turn of the same loop | Your function suspends; the loop runs other handlers meanwhile | A promise resolution, on the same thread |
| `parallel.*` | Native pool threads, for one call | The calling thread **blocks** until all closures finish | Return values, collected on the calling thread |
| `Worker` | A separate OS thread with its own event loop and module state | Nobody blocks; results arrive by message, or `await w.request(v)` | Deep-copied message values, FIFO |
| `SharedResource<T>` | One underlying object on a dedicated owner thread | The caller's `await` resumes on the caller's loop | Method results from the one shared live object |
| [HTTP Worker cluster](../06-http-worker-clusters.md) | N loops on N threads, each replaying your module | Each loop serves its own pinned connections | Nothing — N independent copies of everything |

Read the table by what it forbids, because the forbiddens are where designs break:

- **`async` does not parallelise computation.** Interleaving at `await` points lets one
  thread juggle concurrent waits; a handler that computes for 200 ms holds its loop for
  200 ms, however many promises it juggles around the arithmetic. If the bottleneck is the
  arithmetic itself, `async` is the wrong tool no matter how it is spelled.
- **`parallel.*` does not do I/O or live objects.** Pool threads have no event loop. An
  `async` closure is refused at compile time (`CP3912`) precisely because there is nothing
  there to drive it. Work whose time is spent *waiting* — sockets, timers, database
  replies — belongs on a loop: your own loop with `async`, or a worker's loop. A value
  returned from a pool closure is a finished copy of a computation, not a live connection
  you can keep using.
- **Workers do not share your variables.** A worker is a whole program elsewhere: own
  thread, own loop, own module state, nothing crossing except deep-copied messages
  ([Workers: file and inline entries](../02-workers.md)). That isolation is the point — and
  it means workers cannot read your caller's locals the way a pool closure can borrow them
  read-only for one synchronous call.
- **`parallel.*` does not give you a program.** There is no handle to keep, no message to
  send afterwards, no lifecycle to manage. The call borrows threads, computes, and gives
  them back. If the work needs to live for minutes, hold state, or talk back repeatedly,
  it is a worker's job, not the pool's.

### The three questions that pick the tool

When you are deciding where a piece of work belongs, ask in this order:

1. **Is the time spent computing, or waiting?** Waiting (I/O, timers, awaiting other
   services) belongs on an event loop — plain `async` on one loop, more loops, or a
   worker. Computing (arithmetic over data already in memory) is the pool's candidate.
   This single question excludes or admits `parallel.*` in most real designs.
2. **Must the work touch live objects or long-lived state?** A socket, a client, a cache
   that must persist and evolve — none of that can live in a pool closure. Stateful,
   self-contained programs are workers; one deliberately shared live object is
   [`SharedResource` basics](../04-shared-resource.md). The pool only ever sees values in and
   values out.
3. **Is the caller willing to block?** `parallel.*` is synchronous by contract: the
   calling thread stops until every closure finishes. On a server loop that means no other
   request is served by *that* loop during the burst. That is acceptable — often ideal —
   for a short, dense burst of arithmetic in a handler, a script, or a batch job. It is a
   poor shape for work of unbounded duration.

If the answers are "computing", "values only", and "yes, blocking briefly is fine", you
are in `parallel.*` territory. The rest of this subchapter is about doing that well.

## The mechanism, end to end

A `parallel.*` call is a compiler construct, not a library function call. Write the exact
spelling — `parallel.for(...)`, `parallel.reduce(...)`, or `parallel.run(...)` — and the
compiler recognises it by name and lowers it onto the runtime's structured pool surface.
Three consequences follow, and each surprises someone once:

1. **No import is needed, and importing changes nothing.** `import { parallel } from
   "std/concurrency"` is accepted and harmless — the imported binding is simply named
   `parallel`, which is the name the compiler keys on — but it does not create a callable
   object or a namespace you can store, pass, or alias. `parallel as p` is *not*
   recognised: the aliased spelling fails with cascading diagnostics that never mention
   aliasing. Import the name exactly as spelled, or not at all. (The full import story for
   `Worker` and `SharedResource` is in [Workers: file and inline
   entries](../02-workers.md).)
2. **The surface is closed.** There are exactly three members: `for`, `reduce`, and `run`.
   `parallel.map(...)` is an error (`CP3305`: `'parallel' has no member 'map'`), a wrong
   argument count is `CP3403`, and a non-closure or non-range argument is `CP3401`.
   Closures must be inline arrows written at the call site; a named function passed as the
   body is refused — call helper functions *inside* the arrow instead, which the test
   suite does pervasively.
3. **Closures see the caller's program, reduced to reads.** Because the call is
   synchronous, generated closures borrow the caller's captured values by reference for
   exactly the call's duration. The checker enforces the other half of that bargain: a
   closure may read captured state freely, may declare and mutate its own locals freely,
   but may not write captured state (`CP3902`) — with one blessed exception, the indexed
   write through `parallel.for`'s own induction variable described on the [`parallel.for`
   page](./for.md). Results must be *returned*.

The induction variable shared by `parallel.for` and `parallel.reduce` is the signed index
width (`isize`, lowered to a native 64-bit integer): expect to cast it, as in `(i as
f64)`, whenever you do arithmetic with it. Ranges are half-open — `start..end` includes
`start` and excludes `end` — and an empty range (`0..0`, `9..9`) is legal: `parallel.for`
runs nothing, `parallel.reduce` returns its initial value.

Finally, the scheduling shape. `parallel.for` and `parallel.reduce` split the range into
balanced contiguous chunks: the scheduler aims for several chunks per worker (the
runtime's current default is eight per worker, with a minimum grain of 1024 elements per
chunk, so tiny ranges collapse to a single chunk and run inline on the calling thread
rather than paying dispatch costs for nothing). `parallel.run` does not chunk a range at
all — its tasks are exactly the closures you wrote, one task per closure. In both cases
the *execution order of chunks is unspecified*: whichever pool thread becomes free takes
the next chunk. What is specified — and what your code may rely on — is the *result*
order, which each page pins down precisely.

## The safety contract, in one place

Every `parallel.*` closure, whichever spelling, obeys the same contract. It is enforced by
the checker, not by convention, so violations are compile errors with the codes below —
read the code, fix the shape, and the pool becomes boring to use, which is the goal.

| Rule | Diagnostic | The legal shape |
| --- | --- | --- |
| Closures are synchronous | `CP3912` if `async` | Do the awaiting first, on a loop; hand the pool finished values to compute over |
| Captured variables are read-only | `CP3902` on reassignment, `++`, compound assignment, `.push`, field writes | Return values and combine them on the calling thread; mutate only closure-local state |
| Indexed writes to captured arrays must be provably disjoint | `CP3901` otherwise | `a[i] = …` inside `parallel.for` with `i` its own index — and nowhere else |
| `parallel.run` closures are nullary, non-generic, same-kind | `CP3912` (parameter/generic), `CP3904` (mixed returns) | `() => …` arrows, every one returning the same type |
| The `parallel.reduce` accumulator is a value type | `CP3913` for class instances, handles, promises, functions | A number, string, bool, array, record, enum, or union of those |
| Every closure argument is an inline arrow; ranges where ranges belong | `CP3401` / `CP3403` / `CP3305` | Arrows at the call site, `start..end` ranges, the three documented members only |

The error documents for `CP3901`–`CP3913` live with the [concurrency error
codes](../../../api-reference/error-codes/90-concurrency/cp3901.md); the canonical
signature table is on the [concurrency reference
page](../../../api-reference/standard-library/concurrency.md). (The old language-apis
`parallel` address now forwards there; this subchapter is the teaching layer above that
reference.)

## When the pool earns its keep — and when a plain loop wins

Parallel dispatch is not free. Handing work to other threads, waking them, keeping the
calling thread parked, and joining the results all cost time and complexity before a
single element is computed. The pool pays that cost back only when the computation per
piece of work is heavy enough that running pieces side by side recovers it many times
over.

Think about it as a break-even, in deliberately abstract units — illustrative arithmetic,
not a measurement:

- Let `W` be the compute time for one independent piece of work, `P` the number of pool
  workers that can genuinely run beside each other, and `D` the dispatch-plus-join
  overhead of one `parallel.*` call.
- Run serially, the pieces cost roughly `N × W` for `N` pieces.
- Run on the pool, they cost roughly `ceil(N / P) × W + D`, plus whatever the calling
  thread spends combining results.
- The pool wins only when `N × W` is comfortably larger than `D` *and* `ceil(N / P) × W`
  is the dominant term — that is, when each piece does enough arithmetic to dwarf the
  handoff.

Three practical corollaries:

1. **Tiny work never wins.** `parallel.run(() => 1 + 1, () => 2 + 2)` is a fine teaching
   example and a silly production call: the dispatch costs more than the arithmetic by
   orders of magnitude. The runtime already refuses to dispatch absurdly small *ranges*
   (the 1024-element grain collapses them to one inline chunk), but it cannot save you
   from writing a hundred trivial closures by hand. If the plain loop reads instantly,
   write the plain loop.
2. **The middle is where the pool belongs:** a range large enough to split into many
   chunks, each chunk doing real arithmetic — summing a million elements, scoring a frame
   of pixels, evaluating a model over a dataset already in memory. There, `W` is large,
   `N` is large, and `D` is rounding error.
3. **Amdahl's law is the ceiling.** The serial fraction — the part that stays on the
   calling thread, including result combination — caps your speedup no matter how wide the
   pool is. [`parallel.reduce`](./reduce.md) exists largely to keep that serial fraction
   from quietly becoming the whole computation. Measure before believing: if a handler
   profile shows the loop saturated by *computation*, that is the pool's evidence; "it
   feels slow" is not.

A related trap: `parallel.*` blocks the calling thread, so on an event-loop thread the
burst is charged against that loop's latency. Short bursts are a feature (the loop resumes
with the answer in hand); long bursts inside a request handler are a design smell — move
the work, split it, or put it in a worker (see [Choosing the right
tool](../05-choosing-a-tool.md)).

## Nested calls and the oversubscription question

A natural worry: what happens when a pool closure itself calls `parallel.*`? Naive thread
pools deadlock or explode here (outer tasks occupy every worker while inner tasks queue
behind them). CP3's runtime sidesteps the trap by collapsing nesting: a `parallel.*` call
made from inside a pool task runs *inline on the calling (pool) thread* as a single chunk,
never touching the scheduler. It is correct — the test suite exercises `parallel.run`
inside a closure called from another `parallel.run`, and `parallel.reduce` inside a
`parallel.for` body — but it buys no extra parallelism: you get the outer width you
already had, executed serially inside it.

Treat nesting accordingly: legal, useful for code structure (a helper that happens to use
the pool), and useless as a way to multiply threads. If you find yourself nesting for
speed, restructure into one flat call instead.

## Learning map

Read the three spelling pages in order; each assumes the contract above and adds exactly
one new idea.

1. [`parallel.run`](./run.md) — a fixed list of named, independent tasks; each closure
   returns a value; results arrive in the order you wrote the closures. Start here: it is
   the smallest surface, and its rules (nullary closures, one return kind, results in
   argument order) are the ones the other two spellings build on.
2. [`parallel.reduce`](./reduce.md) — a range folded into one answer by a combining
   closure. The page works through the latency arithmetic honestly: what chunked folding
   and ordered combining actually cost, why floating-point addition order matters, what
   the initial value really promises, and the shapes (order-sensitive concatenation,
   dependent recurrences) where `reduce` is the wrong tool.
3. [`parallel.for`](./for.md) — a range of side-effecting iterations with no combined
   answer: each iteration writes its own preallocated slot, or does its own independent
   work. The page covers the one legal captured write, how the range is chunked and
   scheduled, load-balance caveats, and when `for` beats `run` (and vice versa).

The [concurrency reference page](../../../api-reference/standard-library/concurrency.md)
is the lookup companion — signatures in table form. [Workers: file and
inline entries](../02-workers.md) places the pool beside the worker construct, and
[Choosing the right tool](../05-choosing-a-tool.md) is the design-time decision guide for
the whole chapter.

## Common pitfalls

1. **Reaching for the pool to fix waiting.** If the profile says the loop is waiting on
   I/O, the pool changes nothing except adding blocked threads. Fix the await, or move the
   *program* to a worker; reserve the pool for arithmetic.
2. **Writing a shared counter inside closures.** `total = total + 1` captured from outside
   is `CP3902` — not a race you must debug, a compile error you cannot ship. Return
   per-task values and combine them on the calling thread, or fold with
   [`parallel.reduce`](./reduce.md).
3. **Expecting `async` closures to work "if the body doesn't really await".** The shape is
   refused wholesale (`CP3912`): an `async` arrow has no driver on a pool thread, so the
   compiler will not let it start. Make the closure synchronous; do async work before the
   call.
4. **Aliasing the import.** `parallel as p` is unrecognised and fails with cascading
   errors that never say why. Spell `parallel` exactly, or import nothing.
5. **Assuming execution order where only result order is promised.** Chunks and tasks
   finish in whatever order the scheduler allows. Side effects that must happen in index
   order belong on the calling thread after the call, arranged from results — see the
   ordering guarantees on each spelling page.
6. **Parallelising trivia.** A handful of cheap closures, or a range of a few elements,
   pays full dispatch cost for no measurable gain. The grain guard protects ranges; it
   cannot protect hand-written task lists. Measure first.
7. **Nesting for speed.** Nested calls run inline on an already-busy pool thread: correct,
   but no wider. Flatten the call.

## Recap

1. `parallel.*` is a synchronous, bounded pool for CPU-bound, value-in/value-out
   computation. The calling thread blocks; results return on that thread; there is no
   promise and no handle.
2. It is not `async` (which interleaves waits on one thread), not a `Worker` (a whole
   program with its own loop and deep-copied messages), and not `SharedResource` (one live
   object on an owner thread). Computing vs waiting, values vs live objects, blocking vs
   suspending — those three questions pick the tool.
3. Closures are synchronous inline arrows; captures are read-only borrows (`CP3902`); the
   one legal captured write is `parallel.for`'s indexed write (`CP3901` otherwise);
   `async` closures are refused (`CP3912`).
4. Ranges chunk into balanced pieces scheduled in unspecified order; result order is
   defined per spelling and never depends on finish order.
5. The pool pays only when per-piece arithmetic dwarfs dispatch cost. Small work belongs
   in a plain loop; nested calls run inline and multiply nothing.

Atomic shared memory addresses independent integer updates across workers, and channels carry communication between worker lifetimes. See [Shared arrays and atomic operations](../07-atomics.md) and [Message ports and broadcast channels](../08-message-ports.md).

## Next step

[`parallel.run`](./run.md) — the discrete-tasks spelling: how to write the closures, what "same kind" really checks, why results land in argument order no matter who finishes first, and what happens when a task throws.
