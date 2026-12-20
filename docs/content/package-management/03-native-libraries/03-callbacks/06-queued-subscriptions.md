---
title: "Queued subscriptions"
---

## A callback with a context

Some SDKs take a **context**, a private value that C passes back with each event. When the SDK has a matching stop operation, the binding can supply this context and hold events until you ask to process them.

```c
typedef void (*Handler)(int value, void *context);
/** @cp3 queued_callback stop */
void start(Handler handler, void *context);
void stop(void *context);
int emit_from_thread(int value);
```

```ts
const subscription = sdk.start((value: i32): undefined => {
  console.log(value);
  return undefined;
});
try {
  sdk.emit_from_thread(23);
  const delivered = subscription.dispatch();
  console.log(delivered);
} finally {
  subscription.close();
}
```

The annotation names the C function `stop`. The CP3 listener receives the payload, in this case an integer. The binding supplies the final `void *` context. A listener can take supported scalar or C string payloads and must return `void` to C. The library must copy any information it needs from the context before it stops using it.

## Delivering the batch

Here `emit_from_thread` returns after one notification has been queued. Calling `dispatch()` on the registering thread runs the listener, which prints `23`. The dispatch call returns the number of events delivered, so the second log prints `1`. For a continuous stream, arrange repeated dispatch calls while the subscription is open.

## Closing the subscription

`close()` calls the declared stop operation and discards pending events. The stop operation must wait for all native invocations to finish. If you need a final batch, first make sure the producer has finished, then dispatch and close on the registering thread.

The queue holds up to 1,024 pending events. A full queue or a listener exception is reported during dispatch. Drain frequently enough for the SDK's event rate. For a stream with sustained backpressure, choose a protocol with a pause or flow-control operation.

Use [io.fromCallback](../04-async-native-io/03-from-callback.md) when one event should complete a promise. An explicitly queued subscription still requires a dispatch call.

## Next step

[Functions supplied by C](./07-sdk-functions.md) — Call a function pointer from the SDK or pass it back unchanged.
