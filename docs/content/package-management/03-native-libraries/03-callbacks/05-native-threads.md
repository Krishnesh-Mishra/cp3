---
title: "Events from native threads"
---

## Where the listener runs

A library may start a thread of its own. When it calls a retained listener on that thread, CP3 can deliver a notification to the **event loop** on the thread that registered the listener. That loop runs callbacks one at a time.

```c
void watch_text(void (*notify)(const char *));
int post_text(void);
void unwatch_text(void);
```

Suppose `post_text` starts a thread that sends two messages, then waits for the thread to finish before returning `1`. A negative result indicates that the thread could not start. `unwatch_text` stops further notifications.

```ts
import io from "std/io";

const messages: string[] = [];
const listener = sdk.watch_text((text: string) => {
  messages.push(text);
});
try {
  if (sdk.post_text() !== 1) throw new Error("Could not send messages");
  await io.waitUntil({
    check: (): bool => messages.length >= 2,
    interval: 5,
    timeout: 1000
  });
  console.log(messages[0], messages[1]);
} finally {
  sdk.unwatch_text();
  listener.release();
}
```

In this example C finishes sending before `post_text` returns. The loop still needs time to deliver the two events. The [status wait](../04-async-native-io/04-wait-until.md) lets other work proceed and checks how many messages have arrived. It supplies a timeout in case the expected messages never arrive. Cleanup is safe because of the SDK's stop guarantee.

## Which values can cross threads?

A retained `void` callback can post supported scalar and read-only C string arguments from a native thread. The text is copied before the notifying call returns to C. That allows C to reuse its text storage. On the registering thread, a retained callback runs immediately.

If several native threads send events, each competes to post the next event. The CP3 loop delivers them sequentially. Use a sequence number when your application must reconstruct an order specified by the SDK. Releasing a listener can discard notifications still awaiting delivery.

## When C requires an answer

A function returning an integer may need the answer before it can continue. Imagine that `post_text` waits for its thread to finish while that thread waits for CP3 to calculate a return value. Neither side can advance. Use a native adapter for a reply required on a foreign thread or for a temporary pointer that would expire before delivery.

## Next step

[Queued subscriptions](./06-queued-subscriptions.md) — Deliver a batch on demand and close the subscription.
