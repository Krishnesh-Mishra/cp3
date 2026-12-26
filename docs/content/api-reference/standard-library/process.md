---
title: Process
---
A process is a running program. `std/process` exposes the current program's arguments, environment, working directory, lifecycle and standard streams, and provides child-process execution.

Import it as a default import; the binding name is `process`:

```ts
import process from "std/process";
```

The namespace is closed: an unsupported member is a compile-time diagnostic. The full treatment is in the [process guide](/standard-library/03-process/); this page is a lookup table. Widths: process IDs are `u32`, exit codes are `i32`, memory-size fields are `u64`, `uptime()` returns `f64`, and `hrtime()` returns `[i64, i64]`.

## The program at a glance

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `process.argv` | `process.argv: string[]` | — | `string[]` | The command-line arguments the program was started with; the first item is the program's own name. |
| `process.env` | `process.env: Map<string, string>` | — | `Map<string, string>` | This process's settings as a lookup table (use `.get()`/`.set()` — no bracket spelling). Empty operating-system values start out absent; see [env](./env.md). |
| `process.exit` | `process.exit(code: i32): undefined` | The exit code to report | `undefined` | Flushes output, then stops the program with that code. Nothing after it runs. |
| `process.exitCode` | `process.exitCode: i32` | — | `i32` | The stored exit code (starts at 0). Setting it changes the code the program will report when it ends normally — it does not stop anything by itself. |
| `process.cwd` | `process.cwd(): string` | — | `string` | The folder the program is currently working in. |
| `process.chdir` | `process.chdir(path: string): undefined` | A folder path | `undefined` | Moves the working folder there. Throws on failure. |
| `process.pid` | `process.pid: u32` | — | `u32` | This program's own process id (a number the operating system assigns). This identifier is a `u32`. |
| `process.ppid` | `process.ppid: u32` | — | `u32` | The id of the program that started this one (its parent). |
| `process.uptime` | `process.uptime(): f64` | — | `f64` | Seconds since the program started, measured steadily (clock changes do not affect it). |
| `process.memoryUsage` | `process.memoryUsage(): MemoryUsage` | — | `MemoryUsage` | A record `{ rss, heapTotal, heapUsed, external, arrayBuffers }`. Only `rss` (the real memory in use, in bytes) is meaningful; the four heap fields are always 0 in CP3. |
| `process.hrtime` | `process.hrtime(): [i64, i64]` | — | `[i64, i64]` | A high-resolution steady timestamp as `[seconds, nanoseconds]` since an unspecified starting point — use differences between two readings, not the absolute value. |
| `process.platform` | `process.platform: string` | — | `string` | `"win32"`, `"darwin"` or `"linux"` — the kind of operating system running the program. |
| `process.arch` | `process.arch: string` | — | `string` | `"x64"` or `"arm64"` — the processor kind. |
| `process.version` | `process.version: string` | — | `string` | The CP3 runtime version string. |
| `process.nextTick` | `process.nextTick(callback: () => undefined): undefined` | A function taking no arguments | `undefined` | Queues the callback to run before timers and promise continuations, in order. The earliest "run this soon" available. |
| `process.onShutdown` | `process.onShutdown(listener: (code: i32) => undefined): undefined` | A function taking the exit code | `undefined` | Shorthand for listening to `"exit"` once: runs exactly once, in registration order, when the program is ending. |
| `process.on` | `process.on(event: "SIGINT" \| "SIGTERM" \| "exit" \| "unhandledRejection", listener: (value: string) => undefined): undefined` | An event name (string literal) and a listener | `undefined` | Registers a lifecycle listener (payloads in the table below). Listeners run synchronously, in registration order; a listener may also take no parameter. |

## Running other programs (child processes)

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `process.exec` | `process.exec(cmd: string, args: string[], options?: { env?: Map<string, string>, cwd?: string, timeout?: f64, signal?: AbortSignal }): Promise<ExecResult>` | The program to run, its arguments as a list, and an optional options object (fields below) | `Promise<ExecResult>` | Runs a program start-to-finish and waits. The result holds its full `stdout` text, `stderr` text and `exitCode`. It only rejects when the program cannot even be *started* (including an invalid `cwd`, or a `signal` already aborted at launch) — a program that runs and fails still resolves, so check `exitCode`; a timeout or a later abort likewise kills the child's tree and then resolves with the captured output and `exitCode`. All output is buffered in memory. |
| `process.spawn` | `process.spawn(cmd: string, args: string[], options?: { env?: Map<string, string>, cwd?: string, timeout?: f64, signal?: AbortSignal }): SpawnHandle` | The program, its arguments, and an optional options object (fields below) | `SpawnHandle` | Starts a program and hands back a handle immediately; outcomes arrive as events (below). A program that cannot be started (including an invalid `cwd`, or a `signal` already aborted at launch) throws right away. There is no shell parsing — pass arguments separately, never glue them into one string. |

The shared `spawn`/`exec` options object — every field optional:

| Option | Type | What it does |
| --- | --- | --- |
| `env` | `Map<string, string>` | The child's environment, starting from the contents of the `process.env` Map with these entries overlaid; a value of `""` deletes that variable. Omitting `env` gives the child the `process.env` Map contents. |
| `cwd` | `string` | The child's working directory. An invalid `cwd` is a launch failure: `spawn` throws, `exec` rejects. |
| `timeout` | `f64` | Milliseconds before the child's tree is killed. `<= 0` or omitted means no timeout. |
| `signal` | `AbortSignal` | If already aborted at launch, `spawn` throws and `exec` rejects; aborting it later kills the child's tree. |

A spawned child is driven through its handle — listen for these announcements, and register listeners immediately:

| Announcement | Payload | Meaning |
| --- | --- | --- |
| `"data"` | `string` | A chunk of the child's normal output arrived. |
| `"stderr"` | `string` | A chunk of the child's error output arrived. |
| `"exit"` | `i32` | The child has finished; the payload is its exit status. |

The `SpawnHandle` members:

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `write` | `write(text: string): undefined` | Text to send | `undefined` | Sends text to the child's input. Writing after the child closed its input does nothing. |
| `write` | `write(buffer: Buffer): undefined` | Raw bytes to send | `undefined` | Sends raw bytes to the child's input. Writing after the child closed its input does nothing. |
| `closeStdin` | `closeStdin(): undefined` | — | `undefined` | Signals end-of-file on the child's input, so a child reading until EOF can finish. Idempotent; later writes are no-ops. |
| `wait` | `wait(): Promise<i32>` | — | `Promise<i32>` | The child's exit code — the same payload as the `"exit"` announcement. Repeatable, and resolves immediately if the child has already exited. |
| `kill` | `kill(): undefined` | — | `undefined` | Asks the child itself to stop; it then reports `"exit"` with a platform-dependent non-zero code. |
| `kill` | `kill(options?: { tree: bool }): undefined` | `{ tree: true }` for the whole descendant tree; `{ tree: false }` for the child only | `undefined` | With `tree: true`, terminates the child and its descendants (a descendant walk on Windows, the child's process group on POSIX); with `tree: false`, the child only. |

Callbacks arrive as ordinary event-loop tasks.

## Lifecycle announcements and signals

`process.on(event, listener)` — the runtime dispatches exactly these names; other names are quietly ignored:

| Announcement | Payload | Meaning |
| --- | --- | --- |
| `"SIGINT"` | `string` (the signal name) | Someone pressed Ctrl+C (or sent the same signal). Listeners run on the event-loop thread, then shutdown hooks run, and the program ends with code 130. |
| `"SIGTERM"` | `string` (the signal name) | The operating system asked the program to stop politely. Same flow, ending code 143. |
| `"exit"` | `i32` (the final exit code) | The program is ending: `process.exitCode` on the normal path, or 128 + signal number on the signal path. Runs exactly once — via an `atexit` handler, on signals, and on normal finish — and a throwing listener does not stop the remaining ones. |
| `"unhandledRejection"` | `string` | A promise failed with nobody watching; the payload is the failure's text. (Unhandled failures are still fatal — see [Promise](../language-apis/promise.md).) |

Listeners run synchronously, in registration order. When a listener takes a payload, the announcement name must be written as a string literal.

## The three standard streams

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `process.stdout` | `process.stdout: StdioStream` | — | `StdioStream` | The normal output side — members below. No newline is ever appended by `write`/`writev`. |
| `process.stderr` | `process.stderr: StdioStream` | — | `StdioStream` | The error output side — the full `StdioStream` surface, exactly as `process.stdout`. |
| `process.stdin` | `process.stdin: StdinStream` | — | `StdinStream` | The keyboard/pipe input side — members below. |

`process.stdout` and `process.stderr` are both `StdioStream` — each carries the full surface:

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `write` | `write(text: string): undefined` | A string (no newline is appended) | `undefined` | Writes the text exactly as given and flushes it straight away. |
| `write` | `write(buffer: Buffer): undefined` | Raw bytes | `undefined` | Writes the bytes exactly as given (no encoding conversion, no newline) and flushes. |
| `writev` | `writev(buffers: Buffer[]): undefined` | A list of buffers | `undefined` | Writes the buffers in order, with one flush at the end. An empty list is a no-op. |
| `flush` | `flush(): undefined` | — | `undefined` | Flushes the underlying stream. |
| `isTTY` | `isTTY: bool` | — | `bool` | `true` when the stream is attached to a terminal; `false` when piped or redirected. |
| `columns` | `columns: f64` | — | `f64` | The terminal's current width when attached to one; `0` when piped or redirected. |
| `rows` | `rows: f64` | — | `f64` | The terminal's current height when attached to one; `0` when piped or redirected. |

`process.stdin` members (all of them settle normally at end-of-input; none ever reject):

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `readAll` | `readAll(): Promise<string>` | — | `Promise<string>` | Everything until end-of-input, as one text. |
| `readLines` | `readLines(): Promise<string[]>` | — | `Promise<string[]>` | Every remaining line as a list, line endings removed (`\r\n` counts as one ending). |
| `readLine` | `readLine(): Promise<string>` | — | `Promise<string>` | The next line, ending removed; `""` at end-of-input. Calling repeatedly never loses bytes between calls. |
| `read` | `read(): Promise<Buffer>` | — | `Promise<Buffer>` | The next raw chunk of bytes; an empty `Buffer` at end-of-input. |
| `readInto` | `readInto(buffer: Buffer): Promise<f64>` | A buffer to copy into (at offset 0) | `Promise<f64>` | Copies up to `buffer.length` bytes and resolves with the count copied; `0` at end-of-input. |
| `setRawMode` | `setRawMode(enabled: bool): undefined` | `true` for raw mode, `false` to restore | `undefined` | Raw terminal mode, for reading individual keystrokes. A no-op when stdin is not a TTY (pipes and files). |
| `on` | `on(event: "line" \| "close", listener: (value: string) => undefined): undefined` | `"line"` or `"close"`, and a function | `undefined` | Listens in the background: `"line"` per completed line, `"close"` once at end-of-input with `""`. Listening does not steal lines from a pending `readLine()` — both see the same stream. |
| `close` | `close(): undefined` | — | `undefined` | Stops accepting new reads; reads already pending still settle normally. |

Do not mix the raw reads (`read()`/`readInto()`) with the line reads (`readLine()`/`readLines()`) in one program: they draw on the same pump with separate consumption, so bytes taken one way are not seen the other way.

The `console` family's input helpers (`console.input()`, `readKey()`) run their own reader on the same keyboard stream — mixing the two in one program makes them race. Use one input method per program (see also [`std/readline`](./readline.md)).

Behavior details: [process guide](/standard-library/03-process/)
