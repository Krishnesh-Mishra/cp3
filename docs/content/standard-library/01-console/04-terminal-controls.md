---
title: Terminal controls
---
## Definition

So far the console has spoken and listened. This short chapter covers two stage tricks: **wiping the stage clean** (`clear`) and **hiding the whole stage** (`hide`/`show`). They are small verbs, but each has a platform quirk worth knowing before it surprises you in front of a user.

## Step 1: `console.clear()` — wipe the screen

```ts
console.clear();
console.log("fresh start");
```

`clear()` sends the terminal's clear-screen control sequence (clear + home cursor), so the visible screen empties and subsequent output starts at the top. It writes no printable text of its own and returns nothing.

Honest expectations:

- On a real terminal this visibly wipes scrollback *view* (scroll history behavior depends on your terminal emulator).
- In redirected output (piped to a file), you may see the raw escape bytes instead of a wiped screen — that is the sequence traveling as data. Common pitfall: using `clear()` in programs whose output is logged to files and then wondering about the junk bytes. Reserve `clear()` for interactive screens.

## Step 2: `console.hide()` and `console.show()` — the vanishing window

```ts
console.hide(); // on Windows: the console window vanishes; the program keeps running
// ... invisible work ...
console.show(); // the window reappears
```

Step by step, platform by platform:

1. **On Windows**, `hide()` hides the process's own console window; the program keeps running in the background, and printing continues into the hidden buffer. `show()` restores the window.
2. **Everywhere else** — and on Windows when there is no console window to hide (piped output, a background service) — both calls are **documented no-ops**: they do nothing, throw nothing, and return nothing.

In other words: these verbs are safe to call anywhere, useful only where a window exists. Common pitfall: building "headless mode" logic on `hide()` on Linux/macOS and expecting an invisible UI — there is no window to hide there, by design, not by bug.

## Step 3: one combined example

```ts
import console from "std/console";

console.log("old screen content");
console.clear();
console.log("clean screen");
console.hide();
console.log("this line goes into the hidden buffer (Windows)");
console.show();
console.log("visible again");
```

Expected behavior: on Windows the screen clears, the window vanishes for the hidden line, then returns for the last line. On other platforms: the clear sequence is emitted, `hide`/`show` do nothing, and every line appears.

## How it works underneath

`clear()` emits the ANSI clear-screen-and-home escape sequence through the same stdout path as other output. `hide()`/`show()` ask the operating system for the process's console window (Windows: `GetConsoleWindow` + `ShowWindow`) and toggle its visibility; the event loop keeps running throughout, and output continues into the hidden buffer. No threads, no exceptions — failures to find a window degrade silently to no-ops.

## What does not exist here

1. **There is no `console.stdout.write`.** The console surface deliberately offers complete one-shot calls (`log`, `warn`, ...), not writable stream objects. Streaming writes without newlines belong to [`process.stdout`/`process.stderr`](../03-process/02-child-processes-and-streams.md).
2. **No ANSI styling helpers** (colors, cursor movement beyond `clear`) are defined by this module. If your program needs styled terminal output, that is an explicit, separate choice — not something to smuggle in expecting `log` to interpret markup.
3. **Hidden ≠ stopped.** A hidden Windows console process still runs, still prints (into the buffer), still consumes CPU. `hide()` is presentation, not suspension.

## API summary

| Member | Effect |
| --- | --- |
| `clear()` | Emit clear-screen + home sequence |
| `hide()` | Windows: hide own console window (process keeps running); elsewhere no-op |
| `show()` | Windows: restore the window; elsewhere no-op |

## Recap

1. `clear()` wipes the interactive screen; in redirected output it appears as escape bytes.
2. `hide()`/`show()` toggle the Windows console window only; elsewhere they are safe no-ops, and hiding never stops the program.
3. The console has no stream object and no styling helpers — complete calls only; streams live in [process](../03-process/).

Back to the [console landing page](./index.md), or continue the course with [Environment variables](../02-env.md).
