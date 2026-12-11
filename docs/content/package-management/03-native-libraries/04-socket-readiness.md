---
title: Wait for a native socket with std/io
---

Use `std/io` when a native library provides an existing socket descriptor and an operation you can advance without blocking. The library owns the socket and protocol. CP3 waits for readiness and tells your code when to advance the library again.

Suppose a connection takes a network round trip. The native library takes a step, reports that it needs to read or write, and returns quickly. At that point wait. Readiness means the next step can try to make progress, even if a full reply has not arrived.

```ts
import io from "std/io";

await io.waitReadable(fd);
await io.waitWritable(fd);
```

Each call suspends only the awaiting function. On POSIX use the socket descriptor. On Windows use the socket value supplied by the library. The API takes a `number`, so the descriptor must fit in its exact-integer range.

## Drive the library until it finishes

Give `pollUntilDone` two CP3 functions. One fetches the current socket. The other performs a single step and maps the library's status to one of the constants below.

```ts
import io from "std/io";

async function finishConnection(
  currentSocket: () => number,
  advance: () => number
): Promise<void> {
  await io.pollUntilDone(currentSocket, advance);
}
```

Call it with the functions supplied by your package, for example `await finishConnection(() => client.socket(), () => client.connectStep());`. In this example `connectStep()` already translates the library's status. Keep the connection alive while the operation is pending. Fetch the descriptor when asked because connecting can replace the socket between steps.

| Step result | Value | What happens |
| --- | --- | --- |
| `io.POLL_READING` | `1` | Fetch the current descriptor, wait for readable, and take another step. |
| `io.POLL_WRITING` | `2` | Fetch the current descriptor, wait for writable, and take another step. |
| `io.POLL_DONE` | `0` | Resolve the operation. |
| `io.POLL_FAILED` | `-1` | Reject the operation. |

An unknown step result also rejects. The descriptor waits can reject on polling errors, invalid descriptors, hangup, or closure while waiting. A timeout implemented by racing promises does not cancel the underlying descriptor wait. The current interface has no cancellation argument.

## Choose the waiting strategy

Some libraries provide a socket and separate progress calls. Others provide only a blocking operation such as `query()`. A socket descriptor alone cannot make that operation nonblocking. Use the library's nonblocking mode where it provides one. For blocking operations that must run while the main event loop stays responsive, [run them on a worker](./05-blocking-libraries-and-workers.md).
