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

1. `process.exec(cmd, args, options?)` starts the executable named by `cmd`, passing `args` as a separate word list — **there is no shell**: no string is parsed for quotes, pipes, or redirects. `["status", "--short"]` are two argument words, delivered exactly. The optional `options` object is taught in Step 2, under "Launch options".
2. It returns a promise that resolves **after the child exits**, with an `ExecResult`:

| Field | Type | Meaning |
| --- | --- | --- |
| `stdout` | `string` | Everything the child wrote to its normal channel |
| `stderr` | `string` | Everything the child wrote to its error channel |
| `exitCode` | `i32` | The child's exit status |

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

child.on("exit", (code: i32): undefined => {
  console.log("finished with", code);
});
```

Step by step:

1. `process.spawn(cmd, args, options?)` starts the child and **returns a handle immediately** — a `SpawnHandle` you hold while the child runs.
2. Register listeners with `child.on(event, listener)`. Three events exist:

| Event | Callback value | Meaning |
| --- | --- | --- |
| `"data"` | `string` chunk | Words read from the child's stdout channel |
| `"stderr"` | `string` chunk | Words read from the child's error channel |
| `"exit"` | `i32` exit code | The child has terminated |

3. **Register listeners immediately.** Output may arrive before a late-registered listener exists; events are delivered through the CP3 event loop as tasks, so the loop must be allowed to drain for callbacks to run. A child that cannot be started **throws synchronously** from `spawn` — it does not hand you a handle that later reports an ordinary exit.

The event name should be a string literal when your callback accepts the payload, because the payload type depends on the event (`"exit"` → `i32`, the others → `string`). A parameterless callback is fine when you only need "it happened".

Prefer awaiting the verdict over listening for it? `child.wait(): Promise<i32>` resolves with the same exit code the `"exit"` event carries. It can be called repeatedly, and if the child has already exited it resolves immediately:

```ts
const code = await child.wait();
console.log("finished with", code);
```

### Launch options — `spawn(cmd, args, options?)` / `exec(cmd, args, options?)`

Both launchers take the same optional third argument: an options object literal in which every field is optional. Pass only the fields you need.

| Field | Type | Meaning |
| --- | --- | --- |
| `env` | `Map<string, string>` | The child's environment. It starts from the contents of your `process.env` Map, and the entries here overlay it. A value of `""` deletes that variable from the child's environment. Omitting `env` gives the child the `process.env` Map contents. |
| `cwd` | `string` | The child's working directory. An invalid `cwd` is a launch failure: `spawn` throws, `exec` rejects. |
| `timeout` | `f64` | Milliseconds before the child's tree is killed. `<= 0` or omitted means no timeout. |
| `signal` | `AbortSignal` | An abort signal. If it is already aborted at launch, `spawn` throws and `exec` rejects; aborting it later kills the child's tree. |

```ts
const result = await process.exec("tool", ["build"], {
  env: new Map<string, string>([
    ["APP_MODE", "production"],
    ["LEGACY_FLAG", ""],
  ]),
  cwd: "work",
  timeout: 5000,
});
```

Step by step:

1. Here the child starts from your `process.env` Map contents, with `APP_MODE` set and `LEGACY_FLAG` removed (the `""` value deletes it), runs in the `work` folder, and its tree is killed if it runs longer than 5000 milliseconds.
2. **For `exec`, a timeout or an abort is not a rejection.** The tree is killed, and the promise still resolves with the captured output and the child's `exitCode` — exactly like any other finished child. Only launch failure rejects (see Step 3).

### Writing to the child's stdin — `child.write(text)` / `child.write(buffer)`

```ts
const child = process.spawn("tool", []);
child.write("input line\n");
child.write(Buffer.from("raw bytes\n"));
child.closeStdin();
const code = await child.wait();
```

Step by step:

1. `write(string)` sends a string into the child's input channel, and `write(buffer: Buffer)` sends raw bytes — use the `Buffer` form when the child expects binary input.
2. `closeStdin(): undefined` signals end-of-file on the child's input: a child that reads until EOF now sees all the input you wrote, then the end of it. Calling it more than once is harmless (it is idempotent), and any `write` after it is a **no-op**.
3. `await child.wait()` then collects the exit code the child leaves after processing everything.

### Stopping a child — `child.kill()`

`kill()` *requests* termination of the child itself. The child still reports an `"exit"` event (and `wait()` still resolves), typically with a non-zero, platform-dependent code.

Need the whole family gone, not just the child? `kill({ tree: true })` terminates the child and its descendants — on Windows by walking the descendant tree, on POSIX via the child's process group — on both platforms. `kill({ tree: false })` is the direct-child form, the same target as plain `kill()`.

## Step 3: the two ways `exec` can fail

Keep these apart and half of child-process debugging disappears:

1. **The child ran and failed** (exit code non-zero): the promise *resolves* with `exitCode !== 0` and whatever output was captured. Your code decides what failure means. An `exec` whose `timeout` expires, or whose `signal` aborts after launch, belongs here too: the child's tree is killed, then the promise resolves with the captured output and its `exitCode`.
2. **The child could not be launched at all** (no such executable, permission denied, an invalid `cwd`, or a `signal` that was already aborted at launch): the promise *rejects*. Handle with `try`/`await` + `catch`, exactly as with any async failure. (`spawn` differs: launch failure throws synchronously instead — there is no promise to reject.)

## Step 4: your own channels — `stdout`, `stderr`, `stdin`

Your process has the same three channels, exposed as stream objects:

### Writing without the newline — `process.stdout` / `process.stderr`

Both streams (`StdioStream`) carry the full surface below — everything said here about `process.stdout` applies to `process.stderr` exactly.

```ts
process.stdout.write("hello");
process.stdout.write(" world\n");
process.stderr.write("warning: outdated config\n");
process.stdout.write(Buffer.from([0x00, 0xff]));
process.stdout.writev([Buffer.from("a"), Buffer.from("b")]);
process.stdout.flush();
```

Step by step:

1. `write(text)` emits exactly `text` — **no newline appended** — and flushes immediately. Reach for the streams when you must write partial lines (progress dots, prompts); `console.log` remains the simplest way to print complete lines.
2. `write(buffer: Buffer)` writes raw bytes, with no encoding conversion and no newline, and flushes.
3. `writev(buffers: Buffer[])` writes several buffers in order and flushes once at the end; an empty list is a no-op. Use it when you have many pieces but want a single flush.
4. `flush()` flushes the underlying stream on demand.

Whether you are attached to a terminal is part of the stream's surface: `isTTY: bool`, `columns: f64`, and `rows: f64`. When the stream is a terminal, `isTTY` is `true` and `columns`/`rows` are its current size; otherwise (piped or redirected — the usual case in tests and CI) `isTTY` is `false` and `columns`/`rows` are `0`.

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
| `read(): Promise<Buffer>` | The next raw chunk of bytes; an empty `Buffer` at EOF |
| `readInto(buffer: Buffer): Promise<f64>` | Copies up to `buffer.length` bytes into `buffer` at offset 0 and resolves with the count copied; `0` at EOF |
| `setRawMode(enabled: bool): undefined` | Raw terminal mode for individual keystrokes (`true` on, `false` restores); a no-op when stdin is not a TTY (pipes and files) |
| `on("line" \| "close", listener)` | Observe each completed line, or EOF once (payload `""`). A tap: never consumes a line a pending `readLine` also sees |
| `close(): undefined` | Stop accepting new reads; already-pending reads settle normally |

Reading raw bytes instead of lines — for binary input, or for reading into a buffer you reuse:

```ts
let chunk = await process.stdin.read();
while (chunk.length > 0) {
  // handle chunk
  chunk = await process.stdin.read();
}

const buf = Buffer.alloc(1024);
let copied = await process.stdin.readInto(buf);
while (copied > 0) {
  // buf[0..copied] now holds the bytes
  copied = await process.stdin.readInto(buf);
}
```

For keystroke-at-a-time input on a real terminal, `setRawMode(true)` puts stdin in raw mode and `setRawMode(false)` restores it afterwards:

```ts
process.stdin.setRawMode(true);
// ... read individual keystrokes ...
process.stdin.setRawMode(false);
```

**The one-pump warning, repeated because it bites:** one pump thread reads OS stdin and posts lines to the event loop; [`std/readline`](../22-readline.md) shares this pump and queue, so mixing `process.stdin` with readline is safe. The console family (`console.input()`/`readKey()`/`on`) runs its **own separate** pump — mixing those with `process.stdin` in one program races on `fd 0`. One stdin family per program.

**And one more rule for the raw reads:** do not mix the raw reads (`read()`/`readInto()`) with the line reads (`readLine()`/`readLines()`) in one program. They draw on the same pump but consume it separately, so bytes taken one way are not seen the other way. Pick raw or lines, not both.

## Step 5: one combined example

```ts
import console from "std/console";
import process from "std/process";

const child = process.spawn("grep", ["error", "app.log"]);
child.on("data", (chunk: string): undefined => {
  console.log("match:", chunk);
  return undefined;
});
child.on("exit", (code: i32): undefined => {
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
| `process.stdout.write(x)` / `process.stderr.write(x)` | Supported — `string` or `Buffer`, no newline, flushes; plus `writev` (one flush), `flush()`, `isTTY`, `columns`, `rows` |
| `child_process.exec(cmdString)` | `process.exec(cmd, args[], options?)` — no shell string; `env`/`cwd`/`timeout`/`signal` options |
| `ChildProcess` events | `SpawnHandle` with `on("data" \| "stderr" \| "exit")`, `write(string \| Buffer)`, `closeStdin()`, `wait()`, `kill()` / `kill({ tree: true })` |

Do not port Node code by swapping only the import path: identify which behavior (shell parsing, streams, env inheritance) the original relied on, then choose the supported CP3 shape or provide explicit native integration.

## API summary

| Member | Returns | In one sentence |
| --- | --- | --- |
| `exec(cmd, args, options?)` | `Promise<ExecResult>` | Run, capture all output, resolve with `{stdout, stderr, exitCode}`; rejects only on launch failure (timeout/abort resolve too) |
| `spawn(cmd, args, options?)` | `SpawnHandle` | Start now; `on`/`write`/`closeStdin`/`wait`/`kill`; launch failure throws |
| `options.env` / `cwd` / `timeout` / `signal` | — | Child env overlaid on `process.env` (`""` deletes); working directory; timeout in milliseconds kills the tree; `AbortSignal` kills the tree on abort |
| `child.on("data"\|"stderr"\|"exit", cb)` | `undefined` | Live output chunks / exit code |
| `child.wait()` | `Promise<i32>` | The exit code, awaitable and repeatable; immediate if already exited |
| `child.write(text)` / `child.write(buffer)` | `undefined` | Write a string or raw bytes to the child's stdin; no-op after close |
| `child.closeStdin()` | `undefined` | Signal EOF on the child's stdin; idempotent |
| `child.kill()` / `kill({tree})` | `undefined` | Request termination (direct child, or the whole tree with `{tree: true}`); `"exit"` still fires |
| `stdout.write(s)` / `stderr.write(s)` | `undefined` | Emit `s` with no newline, then flush |
| `stdout.write(buffer)` / `stderr.write(buffer)` | `undefined` | Emit raw bytes with no newline, then flush |
| `stdout.writev(buffers)` / `stderr.writev(buffers)` | `undefined` | Emit `Buffer[]` in order, one flush at the end; empty is a no-op |
| `stdout.flush()` / `stderr.flush()` | `undefined` | Flush the underlying stream |
| `stdout.isTTY` / `stderr.isTTY`; `columns`; `rows` | `bool`; `f64`; `f64` | Terminal facts: `false`/`0`/`0` when piped or redirected |
| `stdin.readAll()` / `readLines()` / `readLine()` | promises | Settle at EOF, never reject |
| `stdin.read()` | `Promise<Buffer>` | Next raw chunk; empty `Buffer` at EOF |
| `stdin.readInto(buffer)` | `Promise<f64>` | Copy up to `buffer.length` bytes at offset 0; resolves the count, `0` at EOF |
| `stdin.setRawMode(enabled)` | `undefined` | Raw terminal mode for keystrokes; no-op when stdin is not a TTY |
| `stdin.on("line"\|"close", cb)` / `stdin.close()` | `undefined` | Observe lines/EOF (tap); stop new reads |

## Recap

1. `exec(cmd, argsArray, options?)`: no shell; resolves after exit with captured `stdout`/`stderr`/`exitCode`; non-zero exit is *your* check; only launch failure rejects (a timeout or abort kills the tree and resolves with `exitCode`); output is fully buffered. `options` carries `env` (overlaid on `process.env`, `""` deletes), `cwd`, `timeout` in milliseconds, and `signal`.
2. `spawn(cmd, argsArray, options?)`: immediate handle; register `on("data" \| "stderr" \| "exit")` at once, or `await child.wait()` for the exit code; `write` feeds stdin as a string or raw `Buffer` bytes, `closeStdin()` signals EOF (idempotent, later writes are no-ops); `kill()` stops the child, `kill({ tree: true })` stops its whole descendant tree; launch failure throws.
3. `process.stdout`/`stderr` write strings or `Buffer` bytes with no newline and flush — plus `writev` (one flush), `flush()`, and `isTTY`/`columns`/`rows` (`false`/`0`/`0` when piped or redirected). `process.stdin` reads settle cleanly at EOF and share a pump with `std/readline` — never mix with the console input pump, and never mix its raw reads (`read`/`readInto`, plus `setRawMode` for keystrokes) with its line reads in one program.

Next: [Lifecycle events and signals](./03-lifecycle.md).
