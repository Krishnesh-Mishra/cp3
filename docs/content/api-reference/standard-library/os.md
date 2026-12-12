---
title: Operating system
---
`std/os` reports information about the host machine: platform, host name, home and temporary directories, processor count, memory and network interfaces. Values describe the machine executing the program, not the machine that compiled it.

Bring it in with a default import:

```ts
import os from "std/os";
```

The full treatment is in the [os guide](/standard-library/06-os); this page is a lookup table. Numeric widths: a `"typescript"` project keeps `number`; a `"native"` project uses exact widths (`cpus()` is `usize`, memory readings are `u64`, `loadavg()` is `[f64, f64, f64]`).

## Members

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `platform` | `platform(): string` | — | `string` | Which operating system this is: `"windows"`, `"macos"` or `"linux"`. |
| `hostname` | `hostname(): string` | — | `string` | The machine's host name (useful in logs and diagnostics; not proof of identity). |
| `homedir` | `homedir(): string` | — | `string` | The current user's home folder path. |
| `tmpdir` | `tmpdir(): string` | — | `string` | The system temporary folder path. |
| `cpus` | `cpus(): number` | — | `number` | How many logical processors the machine has, at least 1 (a hint for sizing work, not a guarantee — container and scheduler limits can allow far fewer). |
| `totalMemory` | `totalMemory(): number` | — | `number` | Total physical memory on the machine, in bytes. |
| `freeMemory` | `freeMemory(): number` | — | `number` | Free physical memory right now, in bytes (a snapshot — it can change immediately). |
| `totalmem` | `totalmem(): number` | — | `number` | The Node-style second name for `totalMemory()`. |
| `freemem` | `freemem(): number` | — | `number` | The Node-style second name for `freeMemory()`. |
| `loadavg` | `loadavg(): [number, number, number]` | — | `[number, number, number]` | The 1-, 5- and 15-minute average load. Platforms without load averages report zeroes. |
| `networkInterfaces` | `networkInterfaces(): Array<[string, string, string, boolean]>` | — | `Array<[string, string, string, boolean]>` | One record per network interface: `[name, address, family, internal]`, where `family` is `"IPv4"` or `"IPv6"` and `internal` marks loopback-only (this-machine-only) interfaces. |

That is the whole surface — there is intentionally no `type`, `release`, `arch`, `userInfo` or `EOL` here (`arch` lives on [`process`](./process.md)). Memory readings are snapshots, not reservations. The environment-backed answers (`homedir`/`tmpdir`/`hostname`) always return a non-empty string: they fall back to `"."`/`"localhost"` when the usual environment variables are unset or empty, so treat the values as the environment's claim, not as proof. To build file paths out of `homedir()`/`tmpdir()`, use [`std/path`](./path.md); remember a temporary path can collide with someone else's file, so create unique names inside it.

Behavior details: [os guide](/standard-library/06-os)
