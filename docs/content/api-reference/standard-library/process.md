---
title: Process
---
A process is a running program. `std/process` exposes the current program's arguments, environment, working directory, lifecycle and standard streams, and provides child-process execution.

Import it as a default import; the binding name is `process`:

```ts
import process from "std/process";
```

The namespace is closed: an unsupported member is a compile-time diagnostic. The full treatment is in the [process guide](/standard-library/03-process/); this page is a lookup table. Numeric widths: in a `"typescript"` project numbers are `number`; in a `"native"` project the widths on this page become exact (`pid`/`ppid` are `u32`, exit codes — including `ExecResult.exitCode` and the `"exit"` payload — are `i32`, `memoryUsage()` fields are `u64`, `uptime()` is `f64`, `hrtime()` is `[i64, i64]`).

## The program at a glance

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `process.argv` | `process.argv: string[]` | — | `string[]` | The command-line arguments the program was started with; the first item is the program's own name. |
| `process.env` | `process.env: Map<string, string>` | — | `Map<string, string>` | This process's settings as a lookup table (use `.get()`/`.set()` — no bracket spelling). Empty operating-system values start out absent; see [env](./env.md). |
| `process.exit` | `process.exit(code: number): void` | The exit code to report | `void` | Flushes output, then stops the program with that code. Nothing after it runs. |
| `process.exitCode` | `process.exitCode: number` | — | `number` | The stored exit code (starts at 0). Setting it changes the code the program will report when it ends normally — it does not stop anything by itself. |
| `process.cwd` | `process.cwd(): string` | — | `string` | The folder the program is currently working in. |
| `process.chdir` | `process.chdir(path: string): void` | A folder path | `void` | Moves the working folder there. Throws on failure. |
| `process.pid` | `process.pid: number` | — | `number` | This program's own process id (a number the operating system assigns). `u32` in a `"native"` project. |
| `process.ppid` | `process.ppid: number` | — | `number` | The id of the program that started this one (its parent). |
| `process.uptime` | `process.uptime(): number` | — | `number` | Seconds since the program started, measured steadily (clock changes do not affect it). |
| `process.memoryUsage` | `process.memoryUsage(): MemoryUsage` | — | `MemoryUsage` | A record `{ rss, heapTotal, heapUsed, external, arrayBuffers }`. Only `rss` (the real memory in use, in bytes) is meaningful; the four heap fields are always 0 in CP3. |
| `process.hrtime` | `process.hrtime(): [number, number]` | — | `[number, number]` | A high-resolution steady timestamp as `[seconds, nanoseconds]` since an unspecified starting point — use differences between two readings, not the absolute value. |
| `process.platform` | `process.platform: string` | — | `string` | `"win32"`, `"darwin"` or `"linux"` — the kind of operating system running the program. |
| `process.arch` | `process.arch: string` | — | `string` | `"x64"` or `"arm64"` — the processor kind. |
| `process.version` | `process.version: string` | — | `string` | The CP3 runtime version string. |
| `process.nextTick` | `process.nextTick(callback: () => void): void` | A function taking no arguments | `void` | Queues the callback to run before timers and promise continuations, in order. The earliest "run this soon" available. |
| `process.onShutdown` | `process.onShutdown(listener: (code: number) => void): void` | A function taking the exit code | `void` | Shorthand for listening to `"exit"` once: runs exactly once, in registration order, when the program is ending. |
| `process.on` | `process.on(event: "SIGINT" \| "SIGTERM" \| "exit" \| "unhandledRejection", listener: (value: string) => void): void` | An event name (string literal) and a listener | `void` | Registers a lifecycle listener (payloads in the table below). Listeners run synchronously, in registration order; a listener may also take no parameter. |

## Running other programs (child processes)

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `process.exec` | `process.exec(cmd: string, args: string[]): Promise<ExecResult>` | The program to run, and its arguments as a list | `Promise<ExecResult>` | Runs a program start-to-finish and waits. The result holds its full `stdout` text, `stderr` text and `exitCode`. It only rejects when the program cannot even be *started* — a program that runs and fails still resolves, so check `exitCode`. All output is buffered in memory. |
| `process.spawn` | `process.spawn(cmd: string, args: string[]): SpawnHandle` | The program, and its arguments | `SpawnHandle` | Starts a program and hands back a handle immediately; outcomes arrive as events (below). A program that cannot be started throws right away. There is no shell parsing — pass arguments separately, never glue them into one string. |

A spawned child is driven through its handle — listen for these announcements, and register listeners immediately:

| Announcement | Payload | Meaning |
| --- | --- | --- |
| `"data"` | `string` | A chunk of the child's normal output arrived. |
| `"stderr"` | `string` | A chunk of the child's error output arrived. |
| `"exit"` | `number` | The child has finished; the payload is its exit status. |

The handle also offers `write(text: string): void` (sends text to the child's input; writing after the child closed its input does nothing), and `kill(): void` (asks the child to stop; it then reports `"exit"` with a platform-dependent non-zero code, and grandchildren are not guaranteed to stop). Callbacks arrive as ordinary event-loop tasks.

## Lifecycle announcements and signals

`process.on(event, listener)` — the runtime dispatches exactly these names; other names are quietly ignored:

| Announcement | Payload | Meaning |
| --- | --- | --- |
| `"SIGINT"` | `string` (the signal name) | Someone pressed Ctrl+C (or sent the same signal). Listeners run on the event-loop thread, then shutdown hooks run, and the program ends with code 130. |
| `"SIGTERM"` | `string` (the signal name) | The operating system asked the program to stop politely. Same flow, ending code 143. |
| `"exit"` | `number` (the final exit code) | The program is ending: `process.exitCode` on the normal path, or 128 + signal number on the signal path. Runs exactly once — via an `atexit` handler, on signals, and on normal finish — and a throwing listener does not stop the remaining ones. |
| `"unhandledRejection"` | `string` | A promise failed with nobody watching; the payload is the failure's text. (Unhandled failures are still fatal — see [Promise](../language-apis/promise.md).) |

Listeners run synchronously, in registration order. When a listener takes a payload, the announcement name must be written as a string literal.

## The three standard streams

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `process.stdout` | `process.stdout.write(text: string): void` | A string (`string` only; no newline is appended) | `void` | Writes the text exactly as given to the normal output and flushes it straight away. |
| `process.stderr` | `process.stderr.write(text: string): void` | A string (`string` only; no newline is appended) | `void` | Same, to the error output. |
| `process.stdin` | `process.stdin: StdinStream` | — | `StdinStream` | The keyboard/pipe input side — members below. |

`process.stdin` members (all of them settle normally at end-of-input; none ever reject):

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `readAll` | `readAll(): Promise<string>` | — | `Promise<string>` | Everything until end-of-input, as one text. |
| `readLines` | `readLines(): Promise<string[]>` | — | `Promise<string[]>` | Every remaining line as a list, line endings removed (`\r\n` counts as one ending). |
| `readLine` | `readLine(): Promise<string>` | — | `Promise<string>` | The next line, ending removed; `""` at end-of-input. Calling repeatedly never loses bytes between calls. |
| `on` | `on(event: "line" \| "close", listener: (value: string) => void): void` | `"line"` or `"close"`, and a function | `void` | Listens in the background: `"line"` per completed line, `"close"` once at end-of-input with `""`. Listening does not steal lines from a pending `readLine()` — both see the same stream. |
| `close` | `close(): void` | — | `void` | Stops accepting new reads; reads already pending still settle normally. |

The `console` family's input helpers (`console.input()`, `readKey()`) run their own reader on the same keyboard stream — mixing the two in one program makes them race. Use one input method per program (see also [`std/readline`](./readline.md)).

Behavior details: [process guide](/standard-library/03-process/)
