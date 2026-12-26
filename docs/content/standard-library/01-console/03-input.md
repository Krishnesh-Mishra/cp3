---
title: Reading lines and keys
---
## Definition

Speaking is half the counter; listening is the other half. This chapter teaches the three ways a program hears the keyboard:

1. **Ask for a line** — the human types a whole sentence and presses Enter; the program receives the sentence.
2. **Ask for one key** — the program receives a single keypress the instant it happens, Enter or not.
3. **Listen continuously** — register interest once, and be told about every key or line as it arrives.

Two technical words, defined now:

- A **promise** is a placeholder for an answer that arrives later. `console.input()` returns one; `await` pauses your function until the answer lands. (Promises are taught with the language's async chapters; here you only need "await the call to get the value".)
- **EOF** (end-of-file) means the input stream has ended: the pipe is empty and closed for good. For `input`, EOF is not an error — the promise resolves with `""`.

## Step 1: one line — `console.input(prompt?)`

```ts
const name = await console.input("Name: ");
console.log("Hello,", name);
```

Step by step:

1. The optional `prompt` is written to the terminal first, so the human sees `Name: ` before typing.
2. The call waits for one complete line and resolves with it, **line terminator removed**.
3. At EOF it resolves with `""` — it never rejects. Common pitfall: treating `""` as "the user typed nothing and will type more". `""` normally means "input ended"; check for it and exit gracefully, as the example in the [readline chapter](../22-readline.md) shows.

Because the result is asynchronous, the call belongs inside an `async` function (or behind top-level `await`, as above). Forgetting `await` is the classic bug: you get a `Promise` object where you expected a string, and printing it shows the placeholder, not the typed text.

## Step 2: one key — `console.readKey()`

```ts
const key = await console.readKey();
console.log("Pressed", key);
```

`readKey()` resolves with a single keypress, using this vocabulary:

- Ordinary typed keys resolve with the character itself (`"a"`, `"7"`, `" "`).
- Named keys resolve with their names: `"Enter"`, `"Escape"`, `"Tab"`, `"Backspace"`, and the arrows `"ArrowUp"`, `"ArrowDown"`, `"ArrowLeft"`, `"ArrowRight"`.
- At EOF it resolves with `""`.

While a `readKey()` is pending, the terminal is temporarily placed in **raw mode** — in plain words, keys are delivered one-by-one instantly instead of being buffered until Enter. Raw mode is a loan, not a gift: the pump restores the terminal when the last pending read or listener goes away (see "underneath").

Common pitfall: expecting `readKey()` to return a line. For line-shaped questions ("what is your name?") use `input`; `readKey` is for menus, games, and single-stroke commands ("press Q to quit").

## Step 3: continuous listening — `console.on` / `console.off`

`on(event, listener)` registers a **listener** — a function called every time an event happens, for as long as it stays registered. Three events exist:

| Event | Fires | Payload |
| --- | --- | --- |
| `"keypress"` | Every keypress | The key, in `readKey` vocabulary |
| `"line"` | Every completed line | The line text, terminator removed |
| `"close"` | Once, when stdin reaches EOF | `""` |

```ts
const reportLine = (line: string): undefined => {
  console.log("input:", line);
};

console.on("line", reportLine);
```

1. Keep a **reference** to the exact function value you registered — here, the variable `reportLine`.
2. The listener's parameter may be omitted entirely if you do not need the payload (handy for `"close"`).

### Removing a listener — `console.off(event, listener)`

```ts
console.off("line", reportLine);
```

`off` removes the registration for that exact listener. Common pitfall: registering a *look-alike* function does not remove the original.

```ts
console.on("line", (line: string): undefined => { console.log(line); });
console.off("line", (line: string): undefined => { console.log(line); }); // does NOT remove the first!
```

These are two different function values even though their bodies match. Always keep the variable — `const reportLine = ...` — and pass that same variable to both `on` and `off`.

### Listeners are taps, not thieves

A listener **never consumes** an event that a pending `input()` or `readKey()` also sees. If a line arrives while both a pending `input()` and an `on("line", ...)` listener exist, both observe the same line. (This "fan-out" behavior is deliberate: observers observe; askers ask; nobody steals.) The practical flip side: registering a listener does not *replace* your pending read — if you only wanted the listener, do not also leave an `input()` outstanding.

## Step 4: one combined example

```ts
import console from "std/console";

const seen: string[] = [];
const watch = (line: string): undefined => {
  seen.push(line);
  return undefined;
};

console.on("line", watch);
const first = await console.input("first: ");
console.log("you asked, you got:", first);
console.log("the watcher also saw:", seen[0]);
console.off("line", watch);
```

With the user typing `ada` at the prompt, expected output:

```text
first: ada
you asked, you got: ada
the watcher also saw: ada
```

## How it works underneath

The console family runs its own stdin pump: a helper thread reads the terminal and posts each completed line/key to the event loop, which fans the event out to pending `input()`/`readKey()` promises *and* to matching listeners. The pump is **demand-driven**: it reads (and the terminal is in raw mode) only while at least one `input()`, `readKey()`, or listener is outstanding. When the last one goes away, reading stops and the terminal is restored — a program never pays for stdin machinery it is not using.

Two consequences to carry away:

1. **One stdin family per program.** This pump is *separate* from the pump behind [`std/readline`](../22-readline.md) and `process.stdin`. Mixing the console input helpers with those in one program races on raw `fd 0`: lines can be stolen by the other pump. Pick one family (see the [readline warnings](../22-readline.md)).
2. **Listener identity is by function value.** `off` matches the exact registered function; a fresh inline arrow with the same body is a different value and removes nothing (the C++ closure-type boundary documented in the runtime). Keep the variable.

## Raw mode and the demand-driven pump

1. **Raw mode is borrowed.** While any console read/listener is outstanding the terminal is raw: no line buffering, no echo surprises of your own making — your program owns the keystream. When the last consumer ends, the previous mode is restored. Code that spawns children while raw should expect the child to inherit whatever mode is current.
2. **Events post, never interrupt.** Pump events arrive as event-loop tasks; a busy synchronous stretch delays delivery but loses nothing — completed lines queue in order. (For line reading as the *primary* activity rather than as a console side-feature, [`std/readline`](../22-readline.md) is the purpose-built module.)
3. **`close` passes `""` exactly once per registration lifetime.** Re-registering after EOF does not replay the close.

## API summary

| Member | Result | Effect |
| --- | --- | --- |
| `input(prompt?)` | `Promise<string>` | Write prompt, read one line; `""` at EOF; never rejects |
| `readKey()` | `Promise<string>` | One keypress (named keys by name, others by character); `""` at EOF |
| `on(event, listener)` | `undefined` | Observe `"keypress"` / `"line"` / `"close"` without consuming |
| `off(event, listener)` | `undefined` | Remove that exact listener registration |

## Recap

1. `input` asks for a line (prompt first, terminator removed, `""` at EOF); `readKey` asks for one key (raw mode while pending).
2. `on` listeners are observation taps: they fan out with pending reads, never steal.
3. `off` needs the exact function value you registered — keep it in a variable.
4. The console pump is demand-driven and separate from `std/readline`/`process.stdin`: one input family per program.

Next: [Terminal controls](./04-terminal-controls.md).
