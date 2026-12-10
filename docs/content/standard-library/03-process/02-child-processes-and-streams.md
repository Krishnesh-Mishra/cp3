---
title: Child processes and streams
---
## Definition

A **child process** is another program your program starts. Three jobs come with every child:

1. **Launching** — telling the operating system which program to run, with which argument words.
2. **Talking** — the child writes to its own **stdout** (normal output) and **stderr** (error output) channels, and may read from its **stdin** (its input channel). Your program catches those words.
3. **Collecting the verdict** — when the child finishes, it leaves an **exit code**: `0` for success, non-zero for failure. Your program checks it.

Two channels and one more word, defined once: a **stream** is a flowing connection for data — bytes in sequence, as opposed to one complete value. When this chapter says "stream", picture water through a hose rather than a bucket.

`std/process` gives you two launching styles, and choosing between them is the main decision of the chapter:

- **`exec`** — fire-and-forget *with a receipt*: run the child, collect everything it ever said, hand you one result when it exits. Best for short commands with small output.
- **`spawn`** — a live handle: start the child and watch its words arrive chunk by chunk while it runs; you can also write to its stdin or ask it to stop. Best for long-running or talkative children.

And the streams of *your own* process (`process.stdout`, `process.stderr`, `process.stdin`) are taught at the end, because children and self share the same channel vocabulary.

## Step 1: `exec` — run to completion, collect everything

```ts
const result = await process.exec("git", ["status", "--short"]);
console.log(result.stdout);

if (result.stderr.length > 0) {
  console.error(result.stderr);
}

if (result.exitCode !== 0) {
  console.error("git exited with", result.exitCode);
}
```

Step by step:

1. `process.exec(cmd, args)` starts the executable named by `cmd`, passing `args` as a separate word list — **there is no shell**: no string is parsed for quotes, pipes, or redirects. `["status", "--short"]` are two argument words, delivered exactly.
2. It returns a promise that resolves **after the child exits**, with an `ExecResult`:

| Field | Type | Meaning |
| --- | --- | --- |
| `stdout` | `string` | Everything the child wrote to its normal channel |
| `stderr` | `string` | Everything the child wrote to its error channel |
| `exitCode` | `number` | The child's exit status (`i32` in a native package) |

Two points to watch out for, both critical:

- **A non-zero exit still resolves.** The promise does not reject merely because the child failed; *failure to launch* is the only rejection ([Step 3](#step-3-the-two-ways-exec-can-fail)). You must check `result.exitCode` yourself — the single most common child-process bug in every language is skipping this check.
- **`exec` buffers everything in memory.** A chatty child that emits gigabytes will consume them all before resolving. For such children, redirect or use `spawn` (below) and handle chunks as they flow.

Security, stated once plainly: arguments are passed **without a shell**, so there is no automatic escaping and no injected interpretation — but there is also no automatic safety. Never build `cmd` from user text, and validate user-derived argument words before handing them over. Keep executable selection under your application's control.

## Step 2: `spawn` — watch a child while it runs

```ts
const child = process.spawn("tool", ["--watch"]);

child.on("data", (chunk: string): undefined => {
  console.log("out:", chunk);
});

child.on("stderr", (chunk: string): undefined => {
  console.error("err:", chunk);
});

child.on("exit", (code: number): undefined => {
  console.log("finished with", code);
});
```

Step by step:

1. `process.spawn(cmd, args)` starts the child and **returns a handle immediately** — a `SpawnHandle` you hold while the child runs.
2. Register listeners with `child.on(event, listener)`. Three events exist:

| Event | Callback value | Meaning |
| --- | --- | --- |
| `"data"` | `string` chunk | Words read from the child's stdout channel |
| `"stderr"` | `string` chunk | Words read from the child's error channel |
| `"exit"` | `number` exit code | The child has terminated (`i32` in a native package) |

3. **Register listeners immediately.** Output may arrive before a late-registered listener exists; events are delivered through the CP3 event loop as tasks, so the loop must be allowed to drain for callbacks to run. A child that cannot be started **throws synchronously** from `spawn` — it does not hand you a handle that later reports an ordinary exit.

The event name should be a string literal when your callback accepts the payload, because the payload type depends on the event (`"exit"` → `number`, the others → `string`). A parameterless callback is fine when you only need "it happened".

### Writing to the child's stdin — `child.write(text)`

```ts
const child = process.spawn("tool", []);
child.write("input line\n");
```

`write` sends a string into the child's input channel. It is text-only (no `Buffer` overload), and writing after the child has closed its input is currently a **no-op**. There is no separate typed close-stdin method on the handle: coordinate the child's input protocol (for example, the child reads until EOF on its own terms) instead of relying on an unavailable stream API.

### Stopping a child — `child.kill()`

`kill()` *requests* termination. The child still reports an `"exit"` event, typically with a non-zero, platform-dependent code. Honest limit: `kill` targets the child itself — descendants the child launched are the child's responsibility (define a shutdown protocol with the child application; do not assume a whole process tree dies).

## Step 3: the two ways `exec` can fail

Keep these apart and half of child-process debugging disappears:

1. **The child ran and failed** (exit code non-zero): the promise *resolves* with `exitCode !== 0` and whatever output was captured. Your code decides what failure means.
2. **The child could not be launched at all** (no such executable, permission denied): the promise *rejects*. Handle with `try`/`await` + `catch`, exactly as with any async failure. (`spawn` differs: launch failure throws synchronously instead — there is no promise to reject.)

## Step 4: your own channels — `stdout`, `stderr`, `stdin`

Your process has the same three channels, exposed as stream objects:

### Writing without the newline — `process.stdout.write(s)` / `process.stderr.write(s)`

```ts
process.stdout.write("hello");
process.stdout.write(" world\n");
process.stderr.write("warning: outdated config\n");
```

`write(text)` emits exactly `text` — **no newline appended** — and flushes immediately, on both the stdout stream and its stderr twin. It takes a `string` only (no `Buffer` overload). Reach for the streams when you must write partial lines (progress dots, prompts); `console.log` remains the simplest way to print complete lines.

### Reading your stdin — `process.stdin`

```ts
const line = await process.stdin.readLine();
console.log("got:", line);
```

`process.stdin` is a `StdinStream`. Its reads all settle at EOF and never reject — EOF is the normal end, not an error:

| Member | Meaning |
| --- | --- |
| `readAll(): Promise<string>` | Every remaining byte of stdin, as one string |
| `readLines(): Promise<string[]>` | Every remaining line, terminators removed (`\r\n` counts as one) |
| `readLine(): Promise<string>` | The next line, terminator removed; `""` at EOF; successive calls never lose bytes |
| `on("line" \| "close", listener)` | Observe each completed line, or EOF once (payload `""`). A tap: never consumes a line a pending `readLine` also sees |
| `close(): void` | Stop accepting new reads; already-pending reads settle normally |

**The one-pump warning, repeated because it bites:** one pump thread reads OS stdin and posts lines to the event loop; [`std/readline`](../22-readline.md) shares this pump and queue, so mixing `process.stdin` with readline is safe. The console family (`console.input()`/`readKey()`/`on`) runs its **own separate** pump — mixing those with `process.stdin` in one program races on `fd 0`. One stdin family per program.

## Step 5: one combined example

```ts
import console from "std/console";
import process from "std/process";

const child = process.spawn("grep", ["error", "app.log"]);
child.on("data", (chunk: string): undefined => {
  console.log("match:", chunk);
  return undefined;
});
child.on("exit", (code: number): undefined => {
  console.log("grep finished, code", code, "(1 = no matches)");
  return undefined;
});
```

Expected output shape (chunks vary with `app.log` content and OS buffering):

```text
match: <chunk of matching lines>
grep finished, code 0 (1 = no matches)
```

## How it works underneath

Child I/O runs **away from your calling thread**: reader threads drain the child's pipes and post results/events back to your thread's CP3 event loop. That is why `exec` does not freeze your language while waiting — `await` coordinates the promise, and `spawn` callbacks arrive as loop tasks, never as synchronous OS callbacks. The loop must stay alive while you expect child results; a program that ends its async work early abandons pending child events. `exec`'s memory cost is the child's full output retained for the result; `spawn`'s per-chunk cost is one pipe read.

## Choosing exec vs spawn (and Node translation)

1. **Bounded output → `exec`.** Short tool, small output, one verdict: `exec` plus an `exitCode` check is the whole program.
2. **Unbounded or interactive → `spawn`.** Long-running watchers, streaming logs, children you feed via `write`: handle chunks as they flow and bound what you retain.
3. **Node translation table** (CP3 deliberately differs):

| Node expectation | CP3 equivalent |
| --- | --- |
| `process.env.NAME` | `process.env.get("NAME")` or [`std/env`](../02-env.md) |
| `process.stdout.write(x)` | Supported — `string` only, no newline, flushes |
| `child_process.exec(cmdString)` | `process.exec(cmd, args[])` — no shell string |
| `ChildProcess` events | `SpawnHandle` with `on("data" \| "stderr" \| "exit")`, `write`, `kill` |

Do not port Node code by swapping only the import path: identify which behavior (shell parsing, streams, env inheritance) the original relied on, then choose the supported CP3 shape or provide explicit native integration.

## API summary

| Member | Returns | In one sentence |
| --- | --- | --- |
| `exec(cmd, args)` | `Promise<ExecResult>` | Run, capture all output, resolve with `{stdout, stderr, exitCode}`; rejects only on launch failure |
| `spawn(cmd, args)` | `SpawnHandle` | Start now; `on`/`write`/`kill`; launch failure throws |
| `child.on("data"\|"stderr"\|"exit", cb)` | `void` | Live output chunks / exit code |
| `child.write(text)` | `void` | Write a string to the child's stdin; no-op after close |
| `child.kill()` | `void` | Request termination; `"exit"` still fires |
| `stdout.write(s)` / `stderr.write(s)` | `void` | Emit `s` with no newline, then flush |
| `stdin.readAll()` / `readLines()` / `readLine()` | promises | Settle at EOF, never reject |
| `stdin.on("line"\|"close", cb)` / `stdin.close()` | `void` | Observe lines/EOF (tap); stop new reads |

## Recap

1. `exec(cmd, argsArray)`: no shell; resolves after exit with captured `stdout`/`stderr`/`exitCode`; non-zero exit is *your* check; only launch failure rejects; output is fully buffered.
2. `spawn(cmd, argsArray)`: immediate handle; register `on("data" \| "stderr" \| "exit")` at once; `write` feeds stdin (text only, no-op after close); `kill()` requests termination; launch failure throws.
3. `process.stdout/stderr.write` add no newline and flush; `process.stdin` reads settle cleanly at EOF and share a pump with `std/readline` — never mix with the console input pump.

Next: [Lifecycle events and signals](./03-lifecycle.md).
