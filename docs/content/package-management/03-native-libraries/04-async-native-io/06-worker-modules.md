---
title: "Worker modules and message queues"
---

## A worker with its own input

A blocking native call occupies the thread that calls it until it returns. Declaring its CP3 caller `async` leaves the native call on that thread. A file-based `Worker` runs on a separate thread. Put the binding import and blocking operation in that module, then send inputs to it through a typed message channel.

## Call the library on the worker

This example counts bytes in a file using the C standard library's blocking file API. Save the adapter as `scoring.hpp` at the project root. It returns a byte count or `-1` on failure.

```cpp
#pragma once
#include <climits>
#include <cstdio>

namespace scoring {
inline int scoreFile(const char* path) {
    std::FILE* file = std::fopen(path, "rb");
    if (file == nullptr) return -1;

    int count = 0;
    while (std::fgetc(file) != EOF) {
        if (count == INT_MAX) {
            std::fclose(file);
            return -1;
        }
        ++count;
    }

    const bool failed = std::ferror(file) != 0;
    std::fclose(file);
    return failed ? -1 : count;
}
}
```

From the project's root, install the adapter with `cp3c native-install ./scoring.hpp --name scoring`. Create `src/score-worker.cp3` in the same project.

```ts
import native "scoring" as scoring;

export default (thread: Thread<string, { ok: bool; score: i32; message: string }>) => {
  thread.on("message", (path) => {
    try {
      const score = scoring.scoreFile(path);
      if (score < 0) {
        thread.postMessage({ ok: false, score, message: "Could not read the file" });
      } else {
        thread.postMessage({ ok: true, score, message: "" });
      }
    } catch (err) {
      const score: i32 = 0;
      thread.postMessage({ ok: false, score, message: err.message });
    }
  });
};
```

This worker sends exactly one reply for each job. If the C API reports errors with a status code, check that status in the binding or worker and send a failure reply. A thrown worker error is delivered as an `"error"` event. It does not by itself reply to a pending `request()`, which is why expected per-job failures are represented in the reply.

## Queue jobs on the main thread

In `src/index.cp3`, queue the inputs and await one reply before sending the next job. Create `first.dat` and `second.dat` in the directory from which you run the application. Import `Queue` from `std/collections`. The worker types `Worker` and `Thread` are built in.

```ts
import console from "std/console";
import { Queue } from "std/collections";

async function drainJobs(): Promise<undefined> {
  const jobs = new Queue<string>();
  jobs.enqueue("first.dat");
  jobs.enqueue("second.dat");
  const worker = new Worker("./score-worker.cp3");
  try {
    while (true) {
      const path = jobs.dequeue();
      if (path === undefined) break;

      const reply = await worker.request(path);
      if (reply.ok) {
        console.log(`${path}: ${reply.score}`);
      } else {
        console.log(`${path}: ${reply.message}`);
      }
    }
  } finally {
    worker.terminate();
  }
}

const finished = drainJobs();
console.log("The main thread can continue while a job is in flight.");
await finished;
```

The main thread's queue controls which job goes next. `request()` sends the input over the worker channel and resolves with the next reply. While the main function awaits that reply, timers and other async work can continue. This example sends one job at a time. For an event-style channel, use `worker.postMessage(value)` and receive replies with `worker.on("message", listener)`. If you allow multiple outstanding jobs or messages that aren't replies, include an ID so the main thread can match a result to its job.

## Keep native resources on their owning thread

Worker messages copy values such as strings, numbers, arrays, and plain records. Open native connections or other handles in the worker that uses them, then send results or errors back as copyable values. Close those resources on the worker according to the library's rules. If a handle lives for several jobs, send a shutdown message and await the worker's acknowledgment before terminating it. Check whether the SDK permits background calls or requires a specific thread or context.

Close the worker after outstanding work is complete. `terminate()` stops its message loop and joins its thread. A native call that is already blocking may have to return before that join completes. If the library supplies a timeout or cancellation operation, use it at the native boundary.

See [Worker modules](/language/12-modules-and-imports/01-importing-and-exporting-modules/#worker-modules-a-specialised-module-form) for the channel types and [Queues](/standard-library/12-collections/04-queues-stacks-heaps-and-rings/) for the main-thread queue.

## Next step

[C++ libraries](../05-cpp/index.md) — Use classes, borrowed objects, containers and function templates.
