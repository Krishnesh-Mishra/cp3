---
title: Readline
---
## Definition

When you run a program in a terminal and it asks *"What is your name?"*, you type letters and press Enter. Your program receives one **line** of text — everything you typed, up to (but not including) the Enter.

That is all this module does, and it does it three ways:

1. **Ask for one line** and wait for it (`readLine`).
2. **Collect every line** until the input ends (`readLines`, `readAll`).
3. **Listen as lines arrive**, one by one, the moment each is completed (`createReader`).

Two words to define before code:

- **Standard input** (often written `stdin`) is the program's incoming pipe: the keyboard in a terminal, or a file/pipe redirected into the program (`program < names.txt`). Programs are expected to read it; when it runs out, that is called **end-of-file** (EOF) — in plain words, "the pipe is empty and nobody is adding more".
- **Line terminator** is the invisible marker ending a line. On pressing Enter you produce `\n` (or `\r\n` on Windows). Readers in this module hand you the line *without* its terminator, so you never see those markers.

The governing rule of this chapter: **end-of-file is normal, not an error.** Every read here *resolves* (finishes successfully) at EOF with a sensible empty answer. A program reading a keyboard user who walks away, or a file that ends mid-list, gets `""` or `[]` — never a crash. Common pitfall: writing code that loops forever on `""` expecting more input; treat `""` as "nobody is speaking anymore".

## Step 1: bring in the module

```ts
import readline from "std/readline";

const line = await readline.readLine();
```

Default namespace import, no named exports. Using `import { readLine } from "std/readline"` is rejected — the module-level helpers are reached as `readline.readLine()` etc. The closed member list is `readLine`, `readLines`, `readAll`, `createReader`.

### The one-consumer rule (read this before mixing modules)

All reads here delegate to the same stdin pump that [`process.stdin`](./03-process/) uses: one shared, buffered line queue. That means `readline.readLine()` and `process.stdin.readLine()` can be mixed safely — successive calls continue where the last left off, no bytes lost.

The exception, and it matters: [`console.input()` / `console.readKey()`](./01-console/) run their *own separate* stdin pump. Mixing the console family with readline in one program races on the same raw input (`fd 0`) and lines can be stolen by the other pump. **Rule: one stdin consumer family per program.** Pick `std/readline` (+ `process.stdin`) *or* the console input helpers, never both.

## Step 2: one line at a time — `readLine()`

```ts
const name = await readline.readLine(); // next line, terminator removed; "" at EOF
```

Step by step:

1. The promise waits until a full line has arrived (or EOF).
2. It resolves with that line, terminator stripped (`\r\n` counts as one terminator — a trailing `\r` is removed).
3. Successive calls continue from exactly where the previous one stopped. Bytes are never lost between calls.

Lines are split on `\n` with a trailing `\r` stripped — the same rule Windows text needs.

## Step 3: everything that remains — `readLines()` and `readAll()`

```ts
const lines = await readline.readLines(); // string[] — all remaining lines
const everything = await readline.readAll(); // string — all remaining bytes as one text
```

1. `readLines()` reads to EOF and resolves with every remaining line, terminators removed. It resolves **only at EOF** — so awaiting it keeps your program running until stdin closes. Honest consequence: piping a never-ending stream into stdin means this point is never reached. There is no backpressure story in this module; `readLines` is a "collect the whole input" tool, not a streaming one.
2. `readAll()` reads to EOF and resolves with every remaining byte as one string. Never rejects.

Common pitfall: calling `readLines()` when you actually wanted interactive one-at-a-time reading, then wondering why the program "hangs" — it is correctly waiting for EOF from a terminal that will never send it until you press Ctrl+Z/Ctrl+D (or close the pipe). Interactive programs use `readLine()` in a loop.

## Step 4: listening as lines arrive — `createReader()`

Sometimes you do not want to *ask* for lines; you want to be *told* about each one the moment it completes, while other work goes on. `createReader()` creates a `LineReader` over stdin:

```ts
const reader = readline.createReader();
reader.on("line", (line) => {
  console.log("got:", line);
});
const all = await reader.readLines(); // still available, same contract
```

The reader has four members:

1. **`reader.on(event, listener)`** — observe, do not consume. The listener is a pure *tap*: it sees every completed line but never steals one from a pending `readLine()` — both the pending read *and* the listener observe the same line. Events are the string literals `"line"` (payload: the line text, terminator removed) and `"close"` (payload: `""`, fired exactly once when stdin reaches EOF). A listener may declare the string payload or take no parameter at all.
2. **`reader.readLine()`** — next line, same contract as the module-level helper, scoped to this reader.
3. **`reader.readLines()`** — all remaining lines to EOF, scoped to this reader.
4. **`reader.close()`** — detach *this reader*: its listeners stop firing and its later reads resolve immediately (`readLine()` → `""`, `readLines()` → `[]`). Crucially, `close()` does **not** close stdin itself — other consumers keep reading happily. The reader value is copyable (copies share the closed flag), so closing one alias closes the reader for all of them.

### A complete interactive loop

```ts
import console from "std/console";
import readline from "std/readline";

async function main(): Promise<void> {
  const name = await readline.readLine();
  if (name === "") {
    console.log("No input — goodbye.");
    return;
  }
  console.log("hello,", name);
  const rest = await readline.readLines();
  console.log("remaining lines:", rest.length);
}

await main();
```

With input `ada` then EOF, expected output:

```text
hello, ada
remaining lines: 0
```

## How it works underneath

One pump thread owns `fd 0`: it reads raw bytes, splits them into lines (`\n` terminators, trailing `\r` stripped), and posts completed lines to the event loop, where the shared line queue serves every consumer in this module and [`process.stdin`](./03-process/). Waiting for a line never blocks other async work, because the reading happens on that pump thread and only the *delivery* touches your task. The module-level helpers are thin delegates over this one queue — which is why mixing them with `process.stdin` is safe, and mixing them with the console pump is not.

## What readline is not

1. **Not a line editor.** No editing keys, no history, no completion — despite the module's name, inherited from Node's `readline`. It reads lines; it does not help a human type them. (Single-key reading lives in [`console.readKey()`](./01-console/).)
2. **The constructor of `LineReader` is not public surface** — readers are born only from `createReader()`, and reading after `close()` resolves immediately instead of erroring. That resolve-immediately-after-close behavior is deliberate: shutdown paths racing active readers settle gently rather than crashing.
3. **Taps see everything completed while registered.** Registering `on("line", ...)` late means earlier lines are gone — the tap observes the future, it does not replay the past. If you need the past, `readLines()`/`readAll()` are the replay buttons.

## API summary

| Member | Signature | In one sentence |
| --- | --- | --- |
| `readline.readLine` | `readLine(): Promise<string>` | Next line, terminator removed; `""` at EOF; never rejects |
| `readline.readLines` | `readLines(): Promise<string[]>` | All remaining lines to EOF; resolves only at EOF |
| `readline.readAll` | `readAll(): Promise<string>` | All remaining input as one string; never rejects |
| `readline.createReader` | `createReader(): LineReader` | A line reader over stdin |
| `reader.on` | `on(event: "line" \| "close", listener): undefined` | Observe lines/close without consuming them |
| `reader.readLine` | `readLine(): Promise<string>` | `""` at EOF or after this reader is closed |
| `reader.readLines` | `readLines(): Promise<string[]>` | All remaining lines; empty array after close |
| `reader.close` | `close(): undefined` | Detach this reader only; stdin stays open for others |

## Recap

1. Reading lines from standard input: one (`readLine`), all (`readLines`/`readAll`), or as-they-arrive (`createReader` + `on`).
2. EOF is a normal ending everywhere here: reads resolve empty, never reject.
3. `\r\n` is one terminator; lines arrive terminator-free; successive reads never lose bytes.
4. One stdin family per program: readline + `process.stdin` share a pump; the console input helpers run their own and race with it.
5. `close()` on a reader detaches only that reader — stdin itself keeps serving everyone else.

Next: [Checksums](./23-hash.md) — fast fingerprints that answer "did it change?".
