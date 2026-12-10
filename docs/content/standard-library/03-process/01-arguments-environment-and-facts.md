---
title: Arguments, environment, and your own facts
---
## Definition

When someone launches your program they may attach three gifts: **words** ("run in fast mode"), **settings** (the environment notebook), and **a place to stand** (the working directory). This chapter teaches you to receive all three, plus the two remaining facts about yourself: your numeric identity, and the number you will leave behind when you exit.

## Step 1: the words on the command line — `process.argv`

```ts
const args = process.argv;
console.log("argument count:", args.length);

let i = 0;
while (i < args.length) {
  console.log(i, args[i]);
  i = i + 1;
}
```

Step by step:

1. `process.argv` is a `string[]` — a list of texts, filled in by the generated program entry point before your code runs.
2. **Element 0 is the executable's own name**, matching the runtime's Node-like convention. So `mytool build` yields `["mytool", "build"]`: your real arguments start at index 1.
3. If a program never imports `std/process`, the runtime fallback is a one-element vector containing `"cp3"`. Do not infer deployment behavior from that fallback — it exists only so the argument vector is never empty.

Reading defensively, the safe idiom:

```ts
const mode = process.argv.length > 1 ? process.argv[1] : "serve";
console.log("mode:", mode);
```

`process.argv.length > 1` asks "was anything actually typed after the program name?" If not, default to `"serve"`. Two warnings:

- Arguments are **always strings**. `"8080"` is text; converting it to a number is your job (deliberately — see [env](../02-env.md) for how conversion failures behave when they do happen).
- Treat arguments as **untrusted input**, exactly as if a stranger typed them — because effectively, one did. Validate before use, especially before passing them to child processes (chapter 02).

Exact values depend on how the executable was launched (wrappers and launchers may add or reshape words), so never hard-code assumptions beyond "element 0 is the launcher-given program path/name".

## Step 2: the settings notebook — `process.env`

`process.env` is a `Map<string, string>` — a proper map object with `get`/`has`/`set` methods:

```ts
const env = process.env;
if (env.has("APP_MODE")) {
  const mode = env.get("APP_MODE"); // string | undefined
  console.log("mode:", mode);
}
```

Step by step:

1. `process.env.get(key)` returns the text value, or `undefined` when the key is absent — note: `undefined`, not a throw. (Contrast with `env.get` in [std/env](../02-env.md), which throws when required. Both read the same notebook; they differ in policy: this raw map reports, the helper enforces.)
2. The map is created on first use and **seeded from the operating-system environment**. Seeding rule to memorize: a present-but-**empty** OS variable is treated as absent when the map is built (this is the same rule `env.has` exposes; see the [environment chapter](../02-env.md)).
3. **There is no bracket access.** `process.env.NAME` is not CP3 — use `env.get("NAME")`. Node habits end here, on purpose.

### Writing to the notebook

```ts
process.env.set("APP_MODE", "production");
```

This edits **your program's in-memory copy only**. It does not call any operating-system environment API, does not change your shell, and — important for chapter 02 — **child processes inherit the OS environment, not your later edits**. If you edit the notebook and then `exec` a child, the child sees the OS values as the operating system holds them, not your `set` calls. For typed reads, defaults, required checks, and `.env` loading, use [`std/env`](../02-env.md), which is this same map wearing a safety harness.

## Step 3: leaving behind a number — `exit` and `exitCode`

When a program finishes, it leaves an **exit code**: `0` for success by convention, non-zero for failure. Scripts, CI systems, and parent programs read this number to decide what happened. Two members control it:

```ts
if (process.argv.length < 2) {
  console.error("missing command");
  process.exit(2);
}
```

1. **`process.exit(code)`** flushes the standard output streams and terminates the process *now*, with `code` as its exit status (converted to the platform exit status). Code after the call does not run. Cleanup callbacks you hoped would run are not guaranteed on this path — prefer returning normally when orderly cleanup matters (see [lifecycle](./03-lifecycle.md) for which hooks do run).
2. **`process.exitCode`** is a plain stored number (default `0`). Assigning it — `process.exitCode = 3;` — records the code you *intend* to leave with, but does **not** exit. The process ends when your program finishes naturally, carrying the stored code. This is the gentle path: set the code, let cleanup run, end.

Common pitfall: treating `process.exitCode = 1` as a stop button and expecting the next line to be skipped. It records the intended status and is read at termination.

## Step 4: where you are standing — `cwd()` and `chdir(path)`

The **working directory** is the folder your program considers "here": relative paths everywhere else in the standard library ([fs](../04-fs/), [path](../05-path.md)) are measured from it.

```ts
process.cwd();        // string — the current working directory
process.chdir("sub"); // move "here" into sub/; throws if it cannot be entered
```

1. `cwd()` answers "where am I standing?" — a string path.
2. `chdir(path)` moves the standing spot. On failure (missing folder, no permission) it **throws** a catchable error — there is no silent stay-put. Relative arguments to `chdir` are measured from the *current* spot, so `chdir("a")` then `chdir("b")` lands in `a/b`.

## Step 5: your id badge and machine — `pid`, `ppid`, `platform`, `arch`, `version`

```ts
process.pid;      // your process id (u32 in native mode)
process.ppid;     // your parent's process id
process.platform; // "win32" | "darwin" | "linux"
process.arch;     // "x64" | "arm64"
process.version;  // the CP3 runtime version string
```

In plain words: `pid` is your numeric name tag in the operating system's process list; `ppid` names the program that launched you (your parent). `platform` and `arch` describe the machine family and CPU kind your binary runs on — useful for small honest branches, not for guessing. `version` spells the runtime version.

**Watch out - `ppid` is `0`:** on some systems a parentless process reports `ppid` as `0`. That is a real operating-system convention ("no parent we can name"), not a failed read — and pid `0` is never a process you can signal. Code branching on "parent alive?" must handle the zero case or misread orphans.

## How it works underneath

The generated entry point fills `argv` before your first statement. The environment map is a runtime map seeded once from the OS environment (empty OS values dropped at seed time) — which is why `env.load` writes and `process.env.set` writes are visible to `has` even when empty, while untouched empty OS variables are not. `exit` flushes stdio then terminates via the OS; `exitCode` is a stored integer consulted at natural termination (and by the exit hooks in [lifecycle](./03-lifecycle.md)). `chdir` calls the operating system's change-directory, so its errors are the OS's errors, rethrown catchably. `pid`/`ppid` read the OS process table; `platform`/`arch`/`version` are compile-time/runtime constants.

**Numeric widths:** in a `"typescript"` package `pid`/`ppid` are `number` and exit codes are `number`. In a `"native"` package the exact widths apply: `pid`/`ppid` are `u32`, `exit`/`exitCode` are `i32` — an exit status never passes through a float in native mode.

## The notebook's two faces

1. **Seeded once, edited privately.** The map snapshots the OS environment on first use; later OS-level changes (another process editing *its* environment — impossible; a *new* launch — a different process) do not retroactively appear. Treat the map as "environment as of my first read, plus my edits".
2. **Children never see your edits.** `exec`/`spawn` launch children with the OS environment. If a child must see `APP_MODE=production` that exists only in your edited map, that value must reach the child by another route (arguments, a file, or an OS-environment-setting API this module deliberately does not expose). Design child launches accordingly.
3. **`argv[0]` is launcher-supplied.** Wrappers may set it to anything. Use it for display, never for trust decisions.

## API summary

| Member | Type | In one sentence |
| --- | --- | --- |
| `argv` | `string[]` | Command-line words; element 0 is the executable name |
| `env` | `Map<string, string>` | The settings notebook: `get` (→ `undefined` if absent), `has`, `set` |
| `exit(code)` | `void` | Flush stdio and terminate now with `code` |
| `exitCode` | `number` (`i32` native) | Stored exit code (default `0`); assigning does not exit |
| `cwd()` | `string` | Current working directory |
| `chdir(path)` | `void` | Move the working directory; throws on failure |
| `pid` / `ppid` | `number` (`u32` native) | Your id / your parent's id (`0` = no named parent) |
| `platform` | `string` | `"win32"`, `"darwin"`, or `"linux"` |
| `arch` | `string` | `"x64"` or `"arm64"` |
| `version` | `string` | CP3 runtime version |

## Recap

1. `argv[0]` is the program name; real arguments follow; everything is text and untrusted.
2. `process.env` is the raw `Map` notebook: `get` returns `undefined` when absent; empty OS values seed as absent; your `set` edits stay private to your process (and invisible to children).
3. `exit(code)` stops now (flushing stdio); `exitCode = n` only records the intention.
4. `cwd()`/`chdir()` manage where "here" is; `chdir` throws when it cannot move.
5. `pid`/`ppid` are your OS id badges — with `ppid == 0` meaning "no named parent".

Next: [Child processes and streams](./02-child-processes-and-streams.md).
