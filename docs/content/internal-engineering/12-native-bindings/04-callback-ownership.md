---
title: Callback ownership
---

The installer recognizes a function pointer from its prototype and calling convention. The lifetime is a separate property. A synchronous annotation selects a call-scoped bridge. A validated retain and release pair selects a group. An unannotated callback parameter selects manual registration for a CP3 closure. A null argument and a compatible function pointer supplied by C need no CP3 closure.

## Type checking

Manual calls produce a registration parameterized by the original return type. The registration exposes a read-only result for a value-returning function. A statement that discards the registration is diagnosed. The block check follows local aliases by declaration ID and checks releases, direct transfers, branches and cleanup blocks. A local function returning a registration publishes the inferred result to subsequent callers.

This check is conservative. It is not an interprocedural proof of resource management. In particular, a store into an object transfers responsibility to that object. The checker cannot inspect future C calls, arbitrary container operations, exceptional exits from every expression or the behavior of a callback after another thread leaves the program.

## Callback addresses

An ordinary C function pointer carries no user context. The runtime reserves a table of 128 entry points per retained signature. Only the small address-specific entry point varies. Delivery acquires a reference to the bridge under the table lock and releases the lock before invoking user code. Slots return to the table on release. Failure to allocate a slot raises a CP3 error.

The registration owns the bridges associated with a call. Argument preparation rolls back uncommitted bridges. A group holds registrations on the registering thread until the SDK's matching termination function returns. Release detaches all bridges before rethrowing a recorded exception. The SDK must guarantee quiescence before a slot can be reused. Without that guarantee, an old pointer could invoke a later registration.

## Event delivery

An owner-thread call can return a result immediately. A foreign thread can post a void notification with scalar values and copied C strings. The event loop producer keeps the loop available until release. Pending tasks hold the bridge, so a task delivered after detachment finds no listener. A foreign-thread invocation that needs an immediate result or carries a borrowed pointer records an error and returns a default result. Such APIs need an adapter.

The context-based queued callback protocol remains separate. It supplies a private pointer and lets the caller control draining through `dispatch()` and termination through `close()`.
