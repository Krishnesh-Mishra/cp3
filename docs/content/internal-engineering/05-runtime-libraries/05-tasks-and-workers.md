---
title: "Tasks and workers"
---

## Parallel work

The driver selects oneTBB 2023.1.0 (Apache-2.0) when generated C++ uses `parallel.*` or `Array.parallelSort`. The static scheduler archives cover Windows and Linux x64. The package links `libtbb` alone. The vendored `libtbbmalloc` archive is unused. The [vendoring manifest](https://github.com/Krishnesh-Mishra/cp3/blob/master/vendor/third_party/MANIFEST.md) records the caveat about upstream support for static linking.

`parallel.for` and eligible reductions split the work into chunks. The scheduler targets eight chunks per worker with at least 1,024 elements per chunk when splitting. One chunk, one available worker or a nested region runs inline. A reduction still has to preserve the result required by the operation.

`parallelSort` first tries counting sort. Otherwise, eligible scalar and string arrays use parallel chunk sorting and merging when there is room for at least two chunks of 8,192 elements and the arena has enough workers. Packed booleans and composite values stay on the calling thread. This avoids concurrent writes to shared storage words.

See `src/runtime/src/parallel/parallel.cpp`, `src/language/typed-arrays/include/cp3/array_parallel_sort.hpp` and the [parallelism inventory](../06-optimization-inventory/10-async-and-io/03-workers-and-parallelism.md).

## Queues and message delivery

The event loop's incoming task queue and `std/collections`'s `Queue<T>` use moodycamel concurrentqueue 1.0.4 (BSD-2-Clause). The user queue caches the head for `peek` and protects the handoff to `dequeue` with a mutex. A separate count includes the cached head. It is exact when no operations are in flight. Concurrent pushes can temporarily count items before publication. FIFO ordering holds per producer.

Worker ports use Rigtorp SPSCQueue 2.0.1 (MIT) for a bounded single-producer, single-consumer ring. When it fills, messages spill into a FIFO under the port mutex. Later messages cannot overtake the spill. A worker alone does not select oneTBB.

See `src/runtime/src/async/eventloop.cpp`, `src/std/collections/include/cp3/std/collections.hpp`, `src/runtime/include/cp3/parallel/worker_channel.hpp` and the `collection-operations.cp3` case.

## Promise callbacks

`Promise.withResolvers()` returns plain callable structs. Each holds a shared handle to the promise state, so a direct call can settle the promise inline. The runtime includes the Function2 4.2.5 header (BSL-1.0), but the resolver implementation in `src/runtime/include/cp3/async/promise_combinators.hpp` does not instantiate `fu2::function`. The generated function-value path uses `std::function`. Header availability alone does not establish a runtime use.
