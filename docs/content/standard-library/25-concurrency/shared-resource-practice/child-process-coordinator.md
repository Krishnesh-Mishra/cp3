---
title: "One child process, many workers"
---
## Definition

Some resources are not connections you can pool. They are **singletons**: one external process that loads a large model into memory, holds the only seat on a licensed broker, owns a single-writer file or device, or speaks a session protocol that exists exactly once. Twenty workers all need it. This page is the pattern for that case *without writing a package*: a coordinator class that owns the one child process and a job queue, wrapped in `SharedResource` so every worker reaches it through its own handle while the child, the queue, and every `child.write` stay on one owner thread.

The child-process primitives are `std/process`'s, from [Child processes and streams](../../03-process/02-child-processes-and-streams.md) and the [process reference page](../../../api-reference/standard-library/process.md), and they are worth restating precisely because the design hangs on their exact failure shapes:

| Primitive | Shape | Failure shape |
| --- | --- | --- |
| `process.spawn(cmd, args, options?)` | Starts the child **now**, returns a `SpawnHandle` immediately; output and exit arrive as `"data"` / `"stderr"` / `"exit"` events | Launch failure (no such program, invalid `cwd`, already-aborted signal) **throws synchronously** — there is no handle |
| `process.exec(cmd, args, options?)` | Buffered: one promise resolving after exit with `{ stdout, stderr, exitCode }` | Rejects **only** on launch failure; a non-zero exit still resolves — check `exitCode` yourself |
| `child.write(string \| Buffer)` | Sends bytes to the child's stdin; no-op after input closed | — |
| `child.closeStdin()` | Child sees EOF; idempotent; later writes are no-ops | — |
| `child.wait()` | `Promise<i32>` exit code; repeatable; resolves immediately if already exited | — |
| `child.kill()` / `child.kill({ tree: true })` | Terminate the child, or the whole descendant tree | The `"exit"` event still fires, with a platform non-zero code |
| options `{ env, cwd, timeout, signal }` | `env` overlays the `process.env` Map (`""` deletes); `timeout` ms kills the tree on expiry; aborting `signal` later kills the tree | Invalid `cwd` / already-aborted signal = launch failure above |

Child I/O runs on reader threads that **post results back to the calling thread's event loop** — the loop that called `spawn`. Spawn the child from a worker loop and its output lands on that loop; spawn it inside a `SharedResource` factory and its output lands on the **owner loop**, which is exactly where the coordinator's queue must live. That one sentence is the whole architecture.

## Why not the alternatives

**Why not spawn-per-worker?** Because the child is the scarce thing. A model process loads weights once (hundreds of MB to GB); twenty copies is twenty loads, twenty warm-ups, and likely a machine that cannot hold them. A licensed broker seat, a port, a single-writer store file: N workers × 1 child each either fails outright or silently multiplies cost and contention. Spawn-per-worker is the right answer only when the child is cheap, stateless, and isolation is the point — that is `process.exec` per job, no coordinator needed.

**Why not share one child handle across threads/loops directly?** The same law as the [TCP page](./custom-tcp.md): the handle is loop-affine. Its events are posted to the loop that spawned it, and its writes must be issued from that loop's thread. Handing a `SpawnHandle` from loop to loop through a global or a captured variable puts unsynchronised multi-loop access on a single-threaded pipe — wedges, lost or interleaved lines, and crashes of exactly the foreign-loop family. There is no careful spelling of it. `SharedResource` is the careful spelling: the spawn happens on the owner thread, all writes happen there, and workers only ever hold handles.

**Why not one `exec` per job, awaited by each worker?** That *is* spawn-per-job with one worker — correct when the child is a short batch tool with small output. It fails for a long-lived interactive child (a model server reading jobs from stdin), where the process must stay up across jobs, and it reintroduces per-worker process multiplication for the singleton case.

## Architecture

| Piece | Job |
| --- | --- |
| `ToolCoordinator` (the shared `T`) | Owns the child handle, the pending-job map, the output accumulator, stderr tail, and the dead flag. Every method runs on the owner thread. |
| `submit(job)` (forwarded method) | Enqueues a pending entry, writes the job line synchronously, awaits its matched reply. Completion routes home by the runtime. |
| Data handler (registered once, in the constructor) | Splits stdout into lines, matches replies to pending jobs by id, drops late replies, fails everything on `"exit"`. |
| `stop()` (forwarded method, exposed as the `quit` adapter) | Orderly child shutdown: close stdin, wait briefly, kill the tree if needed. |
| Worker code | `await coordinator.submit(job)` through its own handle; `close()` (release) when done. Workers never see the child. |

### The job protocol (design yours explicitly)

A coordinator needs a tiny protocol over the child's stdin/stdout, and "lines" are usually enough:

- Worker submits a payload string. The coordinator frames it as one stdin line: `<id>\t<payload>\n`, where `<id>` is an owner-side counter (`"1"`, `"2"`, …). Payloads containing `\n` or `\t` at the edges are **rejected at submit** — framing honesty at the boundary beats clever escaping.
- The child replies per job on stdout: `<id>\t<result>\n`. (If your child cannot echo an id, drop the id and match strictly FIFO — one in-flight job at a time, reply order = job order. That is a protocol property of the child; know which one you have.)
- The child's stderr is diagnostics, not protocol: keep a bounded tail for error messages, never parse results out of it.
- A first stdout line of `READY` is a common handshake; the async-factory variant below waits for it.

### The coordinator sketch

One typing fact shapes the sketch: the spawn handle has **no annotation spelling** in CP3 source today (the return type exists as an internal marker type, not a name you can write in a field declaration). The verified workaround below keeps the handle in a constructor-local variable and stores small closures over it as typed fields (`(line: string) => undefined` and friends). Those fields are plain functions — the child's *state* (queue, accumulator, dead flag) lives in ordinary typed fields beside them. Treat that as a typing gap with a clean workaround, not as a style recommendation.

```ts
import process from "std/process";
import { SharedResource } from "std/concurrency";

const MAX_QUEUE: f64 = 256;
const MAX_JOB_BYTES: f64 = 65536;

class PendingJob {
  promise: Promise<string>;
  resolveJob: (value: string) => undefined;
  rejectJob: (reason: string) => undefined;
  constructor() {
    const r = Promise.withResolvers<string>();
    this.promise = r.promise;
    this.resolveJob = r.resolve;
    this.rejectJob = r.reject;
  }
}

class ToolCoordinator {
  sendLine: (line: string) => undefined;
  closeStdinPipe: () => undefined;
  killTree: () => undefined;
  waitExit: () => Promise<i32>;
  pending: Map<string, PendingJob> = new Map<string, PendingJob>();
  nextId: f64 = 0;
  dead: bool = false;
  exitCode: i32 = 0;
  stderrTail: string = "";
  stdoutBuffer: string = "";

  constructor(cmd: string, args: string[]) {
    // Spawned here, on the owner thread (the factory runs there), so
    // child events are posted to the owner loop. A launch failure
    // throws out of the constructor -> the factory fails -> every
    // waiter on this identity rejects, and the next call retries.
    const child = process.spawn(cmd, args);
    this.sendLine = (line: string): undefined => {
      child.write(line);
      return undefined;
    };
    this.closeStdinPipe = (): undefined => {
      child.closeStdin();
      return undefined;
    };
    this.killTree = (): undefined => {
      child.kill({ tree: true });
      return undefined;
    };
    this.waitExit = (): Promise<i32> => child.wait();

    child.on("data", (chunk: string): undefined => {
      this.stdoutBuffer = this.stdoutBuffer + chunk;
      let cut = this.stdoutBuffer.indexOf("\n");
      while (cut >= 0) {
        const line = this.stdoutBuffer.slice(0, cut);
        this.stdoutBuffer = this.stdoutBuffer.slice(cut + 1);
        this.onReplyLine(line);
        cut = this.stdoutBuffer.indexOf("\n");
      }
      return undefined;
    });
    child.on("stderr", (chunk: string): undefined => {
      this.stderrTail = (this.stderrTail + chunk).slice(-4096);
      return undefined;
    });
    child.on("exit", (code: i32): undefined => {
      this.exitCode = code;
      this.failAll(`tool exited (${code}): ${this.stderrTail}`);
      return undefined;
    });
  }

  async submit(job: string): Promise<string> {
    if (this.dead) {
      throw new Error(`coordinator is dead (exit ${this.exitCode})`);
    }
    if (job.indexOf("\n") >= 0 || parseTo<f64>(job.length) > MAX_JOB_BYTES) {
      throw new Error("job payload violates the line protocol");
    }
    if (parseTo<f64>(this.pending.size) >= MAX_QUEUE) {
      throw new Error("coordinator queue full");
    }
    this.nextId = this.nextId + 1;
    const id = `${this.nextId}`;
    const entry = new PendingJob();
    this.pending.set(id, entry);
    this.sendLine(id + "\t" + job + "\n");   // enqueue + write, one stretch
    return await entry.promise;
  }

  onReplyLine(line: string): undefined {
    const tab = line.indexOf("\t");
    if (tab < 0) { return undefined; }        // e.g. a READY/banner line
    const id = line.slice(0, tab);
    const entry = this.pending.get(id);
    if (entry === undefined) {
      return undefined;                        // late reply: dropped, not misdelivered
    }
    this.pending.delete(id);
    entry.resolveJob(line.slice(tab + 1));
    return undefined;
  }

  failAll(reason: string): undefined {
    if (this.dead) { return undefined; }
    this.dead = true;
    this.pending.forEach((entry: PendingJob) => {
      entry.rejectJob(new Error(reason));
    });
    this.pending.clear();
    return undefined;
  }

  async stop(): Promise<undefined> {
    if (!this.dead) {
      this.closeStdinPipe();
      const killTimer = setTimeout(() => { this.killTree(); }, 2000);
      await this.waitExit();
      clearTimeout(killTimer);
    }
    this.failAll("coordinator stopped");
    return undefined;
  }
}
```

(`clearTimeout` pairs with `setTimeout`; `Map.size`/`forEach`/`clear` and string `indexOf`/`slice` are the standard collection/string surfaces used throughout the guides. `setTimeout` schedules on the *owner* loop here, because `stop()` runs there — the grace timer is owner-thread work like everything else.)

And the door workers actually use — note `getOrCreate` with the tool's identity as the key, so twenty workers converge on one coordinator, while `create` stays available for a private instance:

```ts
const toolArgs: string[] = ["--serve"];
const key = "tool://model-server --serve";
const coordinator = await SharedResource.getOrCreate(
  key,
  () => new ToolCoordinator("model-server", toolArgs),
  {
    close: (resource) => resource.release(),
    quit: (resource) => resource.stop(),
  },
  async (resource: ToolCoordinator): Promise<undefined> => {
    await resource.stop();
    return undefined;
  },
);

const reply = await coordinator.submit("classify: image-17");
await coordinator.quit();   // pool-wide goodbye: stops the one child for everyone
coordinator.close();        // this handle's release
```

Key contents follow the standing rule: command, arguments, working directory, and any env that changes *which* tool this is belong in the key; queue bounds and timeouts (tuning) stay out. First-wins applies: the first caller's factory configuration is the shared coordinator everyone gets.

### Dispatch choices you must make (and write down)

The sketch writes jobs through immediately (pipelined), bounded by `MAX_QUEUE`, and matches by id. The alternatives are legitimate — what is not legitimate is drifting into one by accident:

| Choice | Pipelined write-through (sketch) | One-in-flight pump |
| --- | --- | --- |
| When | Child handles concurrent/queued jobs itself and replies carry ids (or in order) | Child is strictly serial and a second job line while busy corrupts its state |
| Shape | `submit` enqueues + writes; replies resolve by id/FIFO | `submit` enqueues only; a `pump()` writes the head job when the previous reply lands |
| Backpressure | `MAX_QUEUE` on pending entries | `MAX_QUEUE` on waiting jobs |
| Risk if misjudged | Child buffer/state overrun under load | Throughput capped at one job per round-trip |

Either way, the queue bound is **yours to design**: reject fast with a legible error when full ("coordinator queue full" beats an unbounded array that becomes unbounded memory), and size it from the child's real capacity, not from optimism. The same goes for per-job payload caps and the stderr tail cap (the sketch keeps the last 4096 characters — enough for the exit reason, bounded forever).

## Lifecycle: startup failure, death mid-job, shutdown

### Startup failure → reject everyone, retry next time

`process.spawn` throws synchronously when the child cannot start. Inside the factory, that throw fails the entry: **all** concurrent waiters reject with the launch failure, nothing is retained, no destroyer runs, and the *next* `getOrCreate` for the identity retries the factory from scratch. Two consequences worth designing around:

- A transient failure (tool not yet installed, port briefly taken) does not poison the identity for the process lifetime — but it also means a startup thundering herd all observe the same failure, which is correct: there was exactly one spawn attempt.
- If readiness means more than "process started" (the tool prints `READY` after loading a model), use an **async factory**: construct the coordinator, then `await` its ready promise (resolved by the `READY` line in `onReplyLine`, rejected by the `"exit"` handler) before returning it. Handles are then handed out only against a proven-ready child, and a tool that starts but never becomes ready fails creation like any other factory failure. Bound that wait with your own deadline — a model load has a sane maximum, and an unbounded handshake holds every waiter.

### Child death mid-job → fail the queue, drop late replies, never misdeliver

When the child exits, the `"exit"` handler fails every pending job with the exit code and the stderr tail, and marks the coordinator dead. From then on, `submit` fails fast instead of queueing into a void. Three properties to preserve in your own version:

1. **Late replies are dropped, not misdelivered.** A reply line whose id has no pending entry (timed out, already failed, duplicate) is discarded by `onReplyLine`. Matching is by id/position owned by the coordinator — never by which worker happens to be waiting — so a reply can never land with the wrong caller.
2. **Worker death does not corrupt matching.** If a worker is terminated while its job is in flight, the job's pending entry stays in the coordinator (its reply, when it comes, resolves a promise whose caller loop is gone — the runtime's completion routing to a dead loop is memory-safe and simply never settles there). The queue advances correctly for everyone else. The one caveat is the standing v1 limitation: a thread that exits *holding handles* leaks those claims until process exit, so terminate-then-recreate cycles should still `release()`/`close()` before exit where the worker's own code controls it.
3. **Death is sticky.** A dead coordinator does not silently respawn mid-flight (jobs already written to the dead child's stdin are gone; guessing which ones the child processed is how you get wrong answers). Respawn policy is deliberate: either the application releases its handles and re-creates (fresh entry, fresh spawn), or the coordinator builds an explicit, tested restart path that fails all in-flight jobs first. The sketch chooses fail-fast; document whichever you choose.

### Per-job timeouts

A job that never replies needs a policy, and the honest options are:

- **Reject-by-id (requires ids):** a timer deletes the pending entry and rejects it; the child's late reply arrives later and is dropped by token-miss. Safe only if the child tolerates the next job arriving while it may still be working on the timed-out one — for a serial child, that means the timeout just discovered your pump assumption was wrong.
- **Restart-on-timeout:** treat a timed-out job as a wedged child: kill the tree, fail **all** pending jobs, mark dead (or respawn deliberately). Expensive, but correct for single-threaded tools whose state after a timeout is unknowable.

Pick per child semantics, not per taste. What you must not do is reject one job on timeout and quietly continue the queue on a FIFO child: the late reply then resolves the *next* job, and the failure mode is wrong answers served confidently.

## Shutdown: explicit stop now, last-release honesty

Orderly shutdown of the shared child is a forwarded method — the sketch's `stop()`: close stdin (the child sees EOF and can finish or exit), wait a bounded grace period, kill the tree if it overruns, then fail anything still pending with "coordinator stopped". Exposed as the `quit` adapter, its meaning is pool-wide: it stops the one child **for every holder**. Offer `quit` on a shared coordinator only when that goodbye is the intended semantics (a single-owner application, or an operator stop); multi-tenant shared use usually exposes `close` alone and treats child shutdown as an explicit administrative act.

Supply an owner cleanup callback for final-release teardown. Each worker can release its own handle independently, and the last release (once all forwarded submissions have settled) invokes `stop()` on the owner. If `stop()` is async, disposal waits until the child has exited or the bounded shutdown has finished.

Use an explicit administrative stop only when the caller intends to end the child for every holder. Ordinary shared callers can just close their own handle. See [Release and owner cleanup](./finalizing.md).

## create vs getOrCreate for a coordinator

| Call | Use when |
| --- | --- |
| `SharedResource.getOrCreate(toolKey, ...)` | All workers must converge on the one child — the pattern of this page. Identity = cmd + args + cwd + env-that-changes-identity. |
| `SharedResource.create(...)` | This caller wants a private child (a per-request sandbox tool, a test instance). Every call spawns fresh; no convergence, no waiting. |

## Testing the coordinator

1. **Spawn-once counting.** Use a test child (a tiny script is fine) that records each start (e.g. appends a line to a counter file, or your coordinator exposes a spawn counter in tests). W workers submit concurrently with `shared` identity: assert exactly **one** spawn. This catches a wrong key and an accidental `create`.
2. **Token hammer.** W workers × many jobs, each payload embedding a unique token; the test child echoes `<id>` plus the payload. Assert every worker receives **its own** token — matching bugs (FIFO drift, id reuse) surface only under concurrency and coalesced/split stdout chunks. Ids must never repeat while pending.
3. **Worker termination mid-job.** Terminate a worker with jobs in flight. Assert: survivors complete with correct tokens; the dead worker's job settles nowhere and misdelivers to no one; the child keeps running (one worker's death is not the coordinator's).
4. **Child death mid-job.** Kill the test child (or have it exit on a poison payload). Assert: every pending job rejects with the exit code/stderr tail; new submits fail fast with the dead reason; no caller hangs.
5. **Startup failure then retry.** Point the identity at a nonexistent command: creation rejects for all waiters. Fix the path/config, call again: a fresh spawn succeeds — failure was not cached.
6. **Backpressure.** Fill the queue against a child that sleeps: submits beyond the bound reject immediately with the queue-full error (fast, legible), and accepted jobs still complete in order once the child wakes.
7. **Shutdown.** `quit` stops the child exactly once even if called by two holders sequentially (second is a no-op via the dead flag); `close` alone does not stop it (assert the child is still alive while another handle remains — see the honesty note above).

## Common pitfalls

1. **Spawning per worker "for simplicity".** Multiplies the scarce resource by W — startup cost, memory, ports, licences. The coordinator exists precisely because the child is a singleton.
2. **Sharing the spawn handle between loops.** Loop-affine handle, foreign-loop writes, wedges/crashes. Spawn on the owner; workers hold `SharedResource` handles only.
3. **Queueing into a dead child.** After `"exit"`, fail fast. A submit that enqueues happily behind a dead flag turns a clean rejection into a hang.
4. **Timeout-and-continue on a FIFO child.** The late reply resolves the next job. Timeout ⇒ teardown/restart, or adopt ids and prove the child tolerates overlap.
5. **Unbounded queue / unbounded stderr retention.** Both convert a wedged child into unbounded memory. Bound jobs, payload bytes, and the stderr tail.
6. **Assuming last-release kills the child.** No cp3 destructor/destroyer hook in v1 — shutdown is an explicit `stop()`/`quit`, or process-exit cleanup you register and test.
7. **Parsing results from stderr.** Stderr is diagnostics (the exit-reason tail); stdout lines are the protocol. Mixed roles make failures unreadable.
8. **`exec` where `spawn` was needed (or vice versa).** `exec` buffers everything and resolves per run — wrong for an interactive long-lived child. `spawn` gives a live handle — wrong tool for a one-shot batch job with small output; use `exec` and check `exitCode`.
9. **Shell-glued commands.** `spawn` takes argv words, no shell parsing: `process.spawn("tool", ["--serve"])`, never one glued string, and never user-derived `cmd`.

## Recap

1. One child, one owner thread, one queue: spawn inside the factory/coordinator on the owner loop; workers submit through handles; all `child.write` calls are owner-thread work.
2. Design the line/id protocol, the dispatch policy (pipelined vs one-in-flight), the queue bound, and the timeout policy explicitly — each is a decision, documented.
3. Startup failure fails all waiters and retries next time; child death fails the queue and sticks; late replies drop by token-miss; worker death never misdelivers.
4. Shutdown is explicit (`stop()`/`quit`, close-stdin → grace → tree-kill). No v1 destructor will do it for you at last release — don't pretend otherwise.

## Next step

[Offering `shared: true` in your package](./package-authoring.md) — when the coordinator/pool above *is* your package: the decision checklist, key rules, factory and adapter design, and the testing/publishing gates before other people's twenty workers depend on it.
