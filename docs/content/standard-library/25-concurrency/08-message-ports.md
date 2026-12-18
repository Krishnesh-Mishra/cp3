---
title: "Message ports and broadcast channels"
---

Use a MessageChannel for a pair of directly connected endpoints, for example two independently launched workers that need to exchange typed messages. Use a BroadcastChannel when several workers subscribe to the same named group and each receiver should receive a separate copy of an announcement.

## MessageChannel and MessagePort

```ts
import { MessageChannel } from "std/concurrency";
import console from "std/console";

const channel = new MessageChannel<string>();
channel.port2.on("message", (value) => {
  console.log(value);
});
channel.port1.postMessage("ready");
```

`new MessageChannel<In, Out>()` creates `port1: MessagePort<In, Out>` and `port2: MessagePort<Out, In>`. The one-type shorthand uses the same payload type in both directions. `In` describes incoming values and `Out` describes outgoing values. Payloads are delivered in send order for one sender.

Ports expose the following operations:

| Operation | Meaning |
| --- | --- |
| `on("message", listener)` | Registers the message listener. |
| `on("error", listener)` | Registers a listener receiving an error string. |
| `postMessage(value): bool` | Sends a value to the opposite endpoint. |
| `close(): undefined` | Closes the endpoint. |
| `transfer(): MessagePort<In, Out>` | Prepares an endpoint for delivery through a Worker message and invalidates sender aliases. |

Each endpoint accepts one callback per event. When moving a port to another worker, use the explicit `transfer()` operation and give up use of the old endpoint. This keeps one endpoint's callbacks under one worker's control. Transfer invalidates all local aliases and retains messages already queued for that endpoint.

## BroadcastChannel

```ts
import { BroadcastChannel } from "std/concurrency";
import console from "std/console";

const subscriber = new BroadcastChannel<string>("cache-events");
const publisher = new BroadcastChannel<string>("cache-events");
subscriber.on("message", (value) => {
  console.log(value);
});
publisher.postMessage("invalidate:products");
```

`new BroadcastChannel<T>(name)` joins a named process-local group. `postMessage(value)` copies a value to other open endpoints of the same group. The sending endpoint does not receive its own announcement. Messages from any one sender are delivered in order. There is no total ordering guarantee across independent senders.

Use `on("message", listener)`, `on("error", listener)`, and `close()` as with a port. Broadcast messages carry copied payloads, so a receiver can handle an announcement without modifying another worker's value. Port transfer belongs to point-to-point Worker messaging.
