// =============================================================================
// cp3/std/concurrency.hpp - `std/concurrency` module entry (P0 consolidation).
//
// OWNERSHIP: the std/concurrency family (src/std/concurrency/**). This module
// does not implement new concurrency machinery: it consolidates the two
// surfaces that already exist as ambient language constructs - `Worker` and
// `parallel.*` - behind one importable specifier, `std/concurrency`, with
// exactly their existing names, semantics and backends.
//
// -----------------------------------------------------------------------------
// WHAT THE IMPORT GIVES YOU (named imports only; there is no default export)
// -----------------------------------------------------------------------------
//   import { Worker, Thread, parallel, SharedResource } from "std/concurrency";
//
//   * `Worker` - a constructor-value name: `new Worker("./impl.cp3")` (file
//     form) or `new Worker((thread: Thread<In, Out>) => { ... })` (inline
//     form). The handle surface is `postMessage(v)`, `on("message", l)`,
//     `on("error", l)`, `await request(v)` and `terminate()`; the worker side
//     uses `thread.on("message", l)` / `thread.postMessage(v)`. The channel
//     types come from the worker entry's single `Thread<In, Out>` annotation
//     (`In` main->worker, `Out` worker->main; `undefined` means no values
//     travel that way). Payloads are deep-copied value types (numbers,
//     strings, booleans, arrays, records, enums, unions/options of those);
//     handles and functions cannot cross.
//   * `Thread` - the worker-side channel type name, used only inside the
//     `Thread<In, Out>` annotation. It is a type name, not a runtime value.
//   * `parallel` - NOT a value, a function or a namespace object. It is a
//     compiler construct spelled `parallel.for(range, body)`,
//     `parallel.reduce(range, init, body)` and `parallel.run(f1, ..., fN)`,
//     recognised by name in sema/codegen (isParallelRoot / emitParallelCall).
//     These calls are synchronous (the calling thread blocks), closures may
//     not be async and may not write captured state, and the bodies run on a
//     thread pool. Importing the name `parallel` keeps the constructor
//     spelling working because the imported binding is named `parallel`;
//     it does not create a callable object, and no wrapper is provided.
//
//   * `SharedResource` - the owner-thread shared-resource registry
//     (`SharedResource.create(factory, methods?)` for an independent
//     resource, `SharedResource.getOrCreate(key, factory, methods?)` for
//     the one instance shared by (package, type, key); T is inferred from
//     the factory). The compiler slice is src/std/concurrency/sema.cpp +
//     codegen.cpp; the runtime is cp3/parallel/shared_resource.hpp. The
//     handle's `release()` drops this acquisition (the last release
//     destroys the resource on its owner thread), T methods forward to
//     the owner thread, and an optional `methods` adapters object adds
//     or overrides worker-local handle methods. See sema.cpp for the v1
//     shareable-T restriction and forwarding boundary.
//
// Because both constructs are keyed by the compiler on the exact local
// names `Worker` and `parallel`, the names must be imported unaliased.
// Aliased imports are a NO-GO (pinned by the std_concurrency_aliased_*
// cases under tests/areas/executions/cases/concurrency/): they do not silently
// misbehave, they are rejected at the frontend - `new W(...)` for
// `Worker as W` is CP3401 "only a class or a typed-array family
// constructor can be constructed with 'new' (got 'unknown')", and
// `p.run(...)` / `p.reduce(...)` for `parallel as p` are not recognised
// as parallel calls (CP3401 "'run' is not a method of this value", resp.
// a CP3401 on the closure body's cast) - with cascading member errors,
// exit code 1, in both `check` and `run`. The diagnostics never mention
// aliasing, so import these names exactly as spelled. An exact-name
// import shadows the ambient binding of the same name and behaves
// identically to it (that is the import-vs-ambient shadowing case, and
// it works). The ambient spellings (`new Worker(...)`,
// `parallel.for(...)` with no import at all) keep working unchanged -
// the import is a door to the same constructs. (Collections are a
// different case: `import { Map } from "std/collections"` is the only
// spelling there, because collection names are not ambient.)
// Making aliased imports work would need binding-aware
// recognition in sema/codegen - a separate compiler slice, not this one.
//
// ISOLATED-WORKER MODEL: a worker is a separate OS thread with its own
// event loop and its own module state (the file form) or a synthesized
// entry unit with no enclosing locals (the inline form). Nothing is shared
// between the sides: every value crosses by deep copy, delivery is FIFO,
// queued messages wait for a listener, a throw inside the worker surfaces
// as an `"error"` event rather than a crash, and `terminate()` is
// idempotent. There is no shared memory and there are no locks exposed.
//
// `std/worker` is registered as a compatibility alias specifier for the
// worker half (`{ Worker, Thread }`). Note: no `std/worker` specifier
// existed before this module (it was CP3601 "cannot find module"); the
// pre-existing path was, and remains, the ambient `Worker` construct.
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT (unchanged by this module)
// -----------------------------------------------------------------------------
// Generated code does NOT include this header. Codegen already keys the
// includes off construct use, not off imports:
//   `new Worker(...)`     -> #include "cp3/parallel/worker.hpp"
//                            (needsWorker_ in module_writer.cpp / program.cpp)
//   `parallel.*` call     -> #include "cp3/parallel/parallel.hpp"
//                            (needsParallel_, same places)
// and the backends are selected by generated-text markers, not by this
// import: eventloop.cpp (the worker runtime) matches `cp3/parallel/`,
// parallel.cpp matches `cp3/parallel/parallel.hpp`, and the oneTBB link
// lines come from the core/parallel native row (native_parallel.hpp),
// selected when generated code names parallel.hpp. This header exists as
// the canonical C++-side entry for the module (native interop, future
// phases); including it pulls in both real backends and nothing else.
//
// -----------------------------------------------------------------------------
// ROADMAP - NOT EXISTING API (do not use; nothing here is stubbed)
// -----------------------------------------------------------------------------
// Future concurrency phases are expected to add, in some order:
// SharedArrayBuffer shared-memory semantics with Atomics, MessagePort
// (transferable ports beyond the worker's fixed channel) and
// BroadcastChannel. None of these is a worker/parallel API today: worker
// messages deep-copy, `parallel.*` borrows synchronously for the duration
// of one call, and the `SharedArrayBuffer` typed-array name that already
// exists (src/language/typed-arrays) is an ArrayBuffer-identical,
// non-shared buffer - it shares nothing with a worker.
// =============================================================================
#pragma once

#include "cp3/parallel/parallel.hpp"
#include "cp3/parallel/shared_resource.hpp"
#include "cp3/parallel/worker.hpp"
