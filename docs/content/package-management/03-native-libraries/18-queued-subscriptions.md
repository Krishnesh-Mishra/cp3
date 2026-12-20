---
title: Drain a queued subscription
---

Some C libraries accept a private context alongside the callback and give it back on each invocation. An adapter can use this pattern to deliver events when the CP3 application explicitly requests them.

```c
typedef void (*Handler)(int value, void *context);
/** @cp3 queued_callback stop */
void start(Handler handler, void *context);
void stop(void *context);
```

```ts
const subscription = sdk.start((value: i32): undefined => {
    console.log(value);
});
try {
    const delivered = subscription.dispatch();
    console.log(delivered);
} finally {
    subscription.close();
}
```

The binding supplies the context. The callback receives the payload arguments. Calling `dispatch()` on the owner thread delivers pending events and returns the number delivered. Schedule it whenever your application is ready for the next batch.

## Closing the subscription

`close()` calls the declared stop operation and discards pending events. The stop operation must wait for all native invocations to finish. Dispatch before closing when you need the final batch.

The queue holds up to 1,024 pending events. A full queue or a listener exception is reported during dispatch. Drain frequently enough for the SDK's event rate. For a stream with sustained backpressure, choose a protocol with a pause or flow-control operation.
