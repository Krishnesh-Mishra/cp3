---
title: Readline
---
`std/readline` reads lines from standard input. Each read resolves rather than rejecting: end-of-input is the normal termination condition and is reported as an empty string or an empty list. A `\r\n` sequence counts as a single line terminator; a trailing `\r` is stripped.

Bring it in with a default import — there are no named exports, so `import { readLine } from "std/readline"` is rejected:

```ts
import readline from "std/readline";
```

All reads share the buffered line queue used by [`process.stdin`](./process.md), so no input is lost between consumers. The full treatment is in the [readline guide](/standard-library/22-readline); this page is a lookup table.

## Members

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `readline.readLine` | `readLine(): Promise<string>` | — | `Promise<string>` | The next line, ending removed. `""` at end-of-input instead of rejecting. Successive calls never lose bytes. |
| `readline.readLines` | `readLines(): Promise<string[]>` | — | `Promise<string[]>` | Every remaining line up to end-of-input. Resolves only at the end — and keeps the event loop alive while pending, so your program waits for the input to finish. |
| `readline.readAll` | `readAll(): Promise<string>` | — | `Promise<string>` | All remaining input as one text. Never rejects. |
| `readline.createReader` | `createReader(): LineReader` | — | `LineReader` | A detachable reader over the same stdin, for listening to lines as they arrive (below). |

## `LineReader` — a detachable listener

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `reader.readLine` | `readLine(): Promise<string>` | — | `Promise<string>` | The next line — or `""` at end-of-input, or immediately once this reader is closed. |
| `reader.readLines` | `readLines(): Promise<string[]>` | — | `Promise<string[]>` | Every remaining line — an empty list once this reader is closed. |
| `reader.on` | `on(event: "line" \| "close", listener: (value: string) => undefined): undefined` | `"line"` or `"close"`, and a function (which may take no parameter) | `undefined` | Listens in the background: `"line"` per completed line (ending removed), `"close"` once at end-of-input with `""`. Listening is a *tap* — it never consumes a line that a pending `readLine()` also sees. |
| `reader.close` | `close(): undefined` | — | `undefined` | Detaches this reader: its listeners stop firing and its later reads resolve immediately. Stdin itself stays open for other consumers. The reader handle is copyable, and copies share the closed flag. |

One input method per program: `console.input()`/`readKey()` run their own reader on the same keyboard stream, and racing them against readline gives undefined output. This module offers no line editing, history, completion or backpressure — and remember `readLines()` only resolves at end-of-input.

Behavior details: [readline guide](/standard-library/22-readline)
