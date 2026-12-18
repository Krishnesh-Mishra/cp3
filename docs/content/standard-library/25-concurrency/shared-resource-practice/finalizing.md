---
title: "Release and owner cleanup"
---

Resources such as connection pools and child processes need protocol-level cleanup when their final user leaves. `SharedResource` can run a cleanup callback on the owner thread after every handle has released and every forwarded operation has completed.

## The two callbacks

The factory creates the underlying resource. The cleanup callback receives that same underlying object and closes it. The runtime chooses when it can safely execute cleanup.

```ts
import { SharedResource } from "std/concurrency";
import console from "std/console";

class Service {
  async ping(): Promise<string> { return "PONG"; }
  async stop(): Promise<undefined> {
    // Close connections and await protocol shutdown here.
    return undefined;
  }
}

const service = await SharedResource.getOrCreate(
  "service",
  () => new Service(),
  undefined,
  async (resource: Service): Promise<undefined> => {
    await resource.stop();
    return undefined;
  },
);

console.log(await service.ping());
service.release();
```

The third argument is the optional methods object. Pass `undefined` to omit adapters when supplying cleanup, or provide adapters followed by cleanup. The independent-resource form takes the same roles in a shorter argument list.

| Call | Arguments |
| --- | --- |
| `SharedResource.create` | `factory, methods?, cleanup?` |
| `SharedResource.getOrCreate` | `key, factory, methods?, cleanup?` |

Cleanup can also be synchronous if the underlying object's disposal needs no asynchronous work. Its single parameter is the resource type `T`. It executes on the same owner thread as the factory and the forwarded methods.

## Lifetime with several callers

1. A worker releases its handle. That handle stops accepting forwarded calls.
2. The owner continues serving other handles. Pending operations keep the resource alive.
3. When the final handle and final pending operation are gone, cleanup starts once.
4. The runtime waits for an asynchronous cleanup to settle and then disposes of the resource. Even if cleanup throws or rejects, the runtime completes disposal.

`release()` returns immediately. Callers that need confirmation from an external service should observe the external state or use an explicit administrative operation while a valid handle is still held.

An earlier factory rejection has different semantics. Since no resource has been published, the runtime cannot pass a successfully created `T` to cleanup. A factory that has already opened something before it rejects must close that partial resource itself before rejecting.

## Choosing a package's `close` behavior

The adapter `close: (handle) => handle.release()` gives users a familiar release operation. Add an owner cleanup that closes the actual pool. This permits each worker to close its own handle independently and guarantees that the final relinquished reference triggers pool shutdown.

For connections, close the sockets, deregister callbacks, and stop timers on the owner thread. For a child process, close its input, await an exit within a deadline, and terminate the child tree if needed. Test that a second worker still succeeds after the first worker releases its handle, and that the underlying service observes teardown after the final handle and operation are gone.
