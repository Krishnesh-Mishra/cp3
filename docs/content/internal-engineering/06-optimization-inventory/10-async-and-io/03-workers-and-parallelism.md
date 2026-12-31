---
title: "Workers and parallel work"
---

## Fresh message ownership transfer

Ordinary channel sends clone the transferable payload. A compiler proof can select a fresh-send operation for a newly constructed supported graph without surviving sender aliases. Constructor escapes and unsupported representations reject the path. The runtime retains transferability backstops.

The compiler emits `postMessageFresh` or `requestFresh` at eligible sites, and `ChannelPort::sendFresh` performs the transfer. FIFO delivery and the receiving representation are preserved.

## Shared resource calls

For a generated method call, `beginDispatch()` reads the value and entry together under the handle cell's mutex. It releases the mutex before pinning the entry with an operation guard. The task holds both the value and the guard across dispatch to the owner loop.

For shared resource methods with ordinary value parameters, the compiler evaluates arguments into temporaries, moves them into the owner loop's task and moves the captured values into the method call. Reference and rest parameters are outside this path.

Argument evaluation can release an alias of the handle. Once the task is constructed, `postPinnedCall()` checks the handle again before retaining the caller's loop. If enqueueing throws, it releases that retain and the generated call rejects the reply.

When the method returns a promise, `forwardSharedResourceResult` registers one settlement continuation on the owner loop. It holds the operation guard until it posts the value or rejection to the caller's loop. The source promise stays on the owner loop. The caller settles its own promise and releases the external loop reference on either outcome.

Source: `src/std/concurrency/codegen.cpp` and `src/runtime/include/cp3/parallel/shared_resource.hpp`.

## Delivery and task scheduling

| Implemented | Scope |
| --- | --- |
| Worker delivery coalescing | Worker ports publish listener lists copy-on-write (no per-message listener-vector copy), post at most one drain task at a time however many messages burst, and size the fast-path ring to 64 slots. FIFO order preserved. |
| Worker message queue | A Rigtorp SPSC ring handles the fast path. FIFO overflow storage keeps order when the ring fills. |

The concurrent standard-library Queue uses moodycamel with explicit size bookkeeping and a cached head for peek. Explicit numeric parallel kernels use oneTBB, with a length/worker/grain chunking policy and inline execution for small work. The checker verifies admitted captures, writes and reduction shapes. Nested parallel execution has a serial fallback. Padded reduction slots limit false sharing.

Source: `src/codegen/src/emit/worker/worker_handles.cpp` (`isProvablyFreshPayload`), `src/runtime/include/cp3/parallel/worker_channel.hpp`, `src/runtime/src/parallel/parallel.cpp` and `src/sema/src/checks/stmt/parallel_check.cpp`.

## Submitting CPU work and collecting typed results

The generated blocking path passes closures directly to the range kernels or
stores references in a fixed tuple. Each `run` callback constructs its own
typed result slot. The runtime allocates the aggregate error only on failure.
Wait for every slot before moving successful values or returning partial results.

Async submission moves the kernel inputs into oneTBB work and retains referenced
array storage until the owner loop receives completion. Borrow accounting runs
on that loop at job boundaries. Disjoint index writes avoid a lock in the inner
loop. Blocking calls check for overlapping inputs and outstanding writers
at entry without registering another job. In worker programs, closures bind
module data on the submitting loop before oneTBB dispatches them. This keeps
each worker's local storage visible to the kernel. When a mapped output uses packed boolean storage, neighbouring bits can
share a word, so the map uses a serial fill. Unknown reduction shapes retain the
ordered fold. Small ranges and nested calls retain the single-chunk path.

Worker pools dispatch only to ready workers and retire idle capacity in bounded
steps. The owner loop owns queue operations and counters. Each worker owns its
handler closures and processes one job at a time. Missing capacity queues work
until startup or completion. Reuse must preserve per-request replies and
must never replay a failed job automatically.

Regression cases live in `executions/cases/concurrency/parallel`,
`executions/cases/concurrency/workers/worker-protocol` and
`executions/cases/concurrency/workers/worker-pool`. The concurrency error suite
covers aliasing, cross-slot reads, incomplete joins and duplicate replies.

## Parallel range storage and scheduling

Each reduction chunk owns one aligned record containing the partial value
and its prefix checks. For a double addition at 160 chunks the records take
10 KiB instead of three separate 10 KiB vectors. Integer additions use the
same layout. The combine still runs in index order. A failed exactness or
overflow check replays the ordered fold.

Arithmetic `map` kernels hoist the input and newly allocated output pointers
so the native compiler can vectorize consecutive loads and stores when legal.
Other element types use the generic callback path. Packed boolean results keep
the serial fill. No fast-math flags or fixed CPU instruction set are required.

The oneTBB scheduler keeps adaptive partitioning for small kernels, mixed core
types and unknown topology. For repeated widths of at least 16 chunks and at
least the scheduler concurrency on a homogeneous multi-node machine, each
submitting thread can reuse one affinity partitioner. A width change resets
its hints. These are scheduling preferences, with no thread pinning or extra
copies of the data. The range bounds and merge order stay identical.

See `executions/cases/concurrency/parallel` for numeric, empty, boolean and
string maps and `executions/cases/perf-parallel` for checked sums, products,
scheduling, nested ranges and ordered fallback.
