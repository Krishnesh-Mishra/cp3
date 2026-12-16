---
title: Process
---
## Definition

A **process** is a program while it is running: code loaded in memory, executing, with an identity, a set of settings, and a connection to the terminal. This chapter is about the process *you are* — its name on the command line, its notebook of settings, its id badge — and about the **child processes** you can start from it: other programs launched by yours, whose output you collect and whose lifetimes you supervise.

The members of this module fall into five groups:

- The running program itself: its process id (`process.pid`), its parent (`process.ppid`), and its working directory (`process.cwd()`).
- **Arguments**: the words supplied after the program name on the command line; `mytool build --fast` yields `["mytool", "build", "--fast"]`.
- The **environment**: the key-value settings map documented in the [environment chapter](../02-env.md), in its raw `Map` form.
- **Child processes**: programs launched with `exec` or `spawn` (with `env`/`cwd`/`timeout`/`signal` launch options), which receive their own arguments, inherit your `process.env` Map contents, and report captured output and an exit status — writable and closable stdin, an awaitable `wait()`, and direct or whole-tree `kill()` included.
- The **exit code**: the status reported at termination. `0` denotes success; any other value denotes failure, with the specific value chosen by the program. Scripts and parent programs read this number to determine the outcome.

`std/process` exposes exactly these groups; the surface is deliberately small and closed. It is not a Node.js compatibility layer for arbitrary `process.*` properties: anything not listed in these chapters is a compile-time error, and Node idioms such as `process.env.NAME` bracket access do not exist (the environment is a `Map` with `get`/`set` methods).

## Step 0: Import

```ts
import process from "std/process";
```

Default import. For typed environment reads and `.env` files, see [std/env](../02-env.md) — it sits on top of the same notebook taught here.

## The four chapters

1. [Arguments, environment, and your own facts](./01-arguments-environment-and-facts.md) — `argv`, `env`, `exit`/`exitCode`, `cwd`/`chdir`, `pid`/`ppid`, `platform`/`arch`/`version`.
2. [Child processes: exec and spawn](./02-child-processes-and-streams.md) — run a child to completion, or watch one live; plus `process.stdout`/`stderr`/`stdin` streams, raw `Buffer` writes and reads included.
3. [Lifecycle events and signals](./03-lifecycle.md) — `process.on(...)`, `onShutdown`, and `nextTick`.
4. [Uptime, memory, and high-resolution time](./04-info-and-timing.md) — `uptime()`, `memoryUsage()`, `hrtime()`.

## Combined example

```ts
import console from "std/console";
import process from "std/process";

console.log("you are pid", process.pid, "in", process.cwd());
const result = await process.exec("git", ["status", "--short"]);
if (result.exitCode !== 0) {
  console.error(result.stderr);
  process.exit(1);
}
console.log(result.stdout);
```

Expected shape (values of pid/cwd/git output vary):

```text
you are pid 12345 in /home/ada/project
<git status output>
```

## Recap and next step

1. A process is the running program: arguments, environment notebook, id badge, working directory, exit code.
2. Children are other programs *you* start; they report captured output and an exit status.
3. The surface is closed and small — Node habits must be translated, not renamed (each chapter shows the CP3 spelling).

Next: [Arguments, environment, and your own facts](./01-arguments-environment-and-facts.md).
