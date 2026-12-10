---
title: "subprocess-streaming"
description: "Windows-suite-machine workload (the children are spelled through cmd /c and ping). Identical tokens, batching, fold definitions and output line in every participating language:"
---
Windows-suite-machine workload (the children are spelled through `cmd /c`
and `ping`). Identical tokens, batching, fold definitions and output line in
every participating language:

- **6 batches x 16 concurrent children = 96 children.** All 16 children of a
  batch are launched before any is awaited; the next batch starts only after
  every child of the current batch has exited and both of its streams have
  been fully consumed.
- **Per child index `g` (0..95) the token is `tok<g>`:**
  - even `g`: `cmd /c echo tok<g>` - token on **stdout**, exit 0;
  - odd `g`: token on **stderr**, exit 3.
- **Streaming fold.** stdout and stderr are consumed asynchronously as the
  bytes arrive (never buffered whole, never read after exit). Per stream:
  `bytes += chunk length`; per byte: `byte_fold += byte` for every byte
  except the CR/LF line terminator `cmd echo` appends (13/10 are counted in
  the byte totals but are not token bytes). Folding per byte makes both
  totals independent of chunk boundaries.
- **Then one sleeper**, killed after 50 ms (below). Only the boolean
  `killed_nonzero = (sleeper exit code != 0)` is folded - the raw killed
  exit code is platform-specific and is never folded, and the sleeper's
  stdout is discarded, never folded.
- **Output (one line):**

```text
stdout_bytes=331 stderr_bytes=331 byte_fold=41634 exit3_count=48 killed_nonzero=1
```

## Expected values, derived from the token definitions

`cmd /c echo tok<g>` emits exactly `tok<g>` + CRLF on the chosen stream
(see the spelling note below - this had to be *established*, not assumed).

- Token characters: `tok` = 116+111+107 = 334 per token.
  Even `g` (0,2,...,94) and odd `g` (1,3,...,95) each have five 4-character
  tokens (`tok0`..`tok9` range) and forty-three 5-character tokens:
  5*4 + 43*5 = **235 token characters per stream**.
  Plus 48 CRLF terminators (2 bytes each): 235 + 96 = **331 bytes per
  stream**, so `stdout_bytes = stderr_bytes = 331`.
- `byte_fold` (token characters only, CR/LF excluded): the `tok` prefix
  contributes 334*96 = 32064. The digit characters of `tok0`..`tok95`
  contribute 9570 (by tens group: 525 + 1015 + 1025 + 1035 + 1045 + 1055 +
  1065 + 1075 + 1085 + 645 = 9570). Total **41634**.
- `exit3_count`: the 48 odd children exit 3 by construction. **48**.
- `killed_nonzero`: the sleeper is a 30-count `ping` killed at 50 ms; it
  cannot have finished, and a killed process reports a non-zero termination
  code on Windows. **1** (the raw code itself is never printed or folded).

## Two spelling findings (probe-proven on this machine)

1. **cmd echo trailing spaces.** The obvious odd-child spelling
   `echo tok<g> 1>&2 & exit 3` does *not* emit a clean token: depending on
   whether the compound string reaches `cmd /c` quoted or split, stderr
   arrives as `tok<g>  \r\n` or `tok<g> \r\n` (one or two trailing spaces),
   which would make the byte totals quoting-path-dependent. The spelling
   used here - no space before the redirection or the `&`:
   `echo tok<g>&2&exit 3` - emits exactly `tok<g>\r\n` on stderr with exit
   3 in quoted, split and partially-quoted command-line forms alike
   (verified directly against `cmd /c` before authoring the entries).
2. **cp3 quoted-compound hang.** Through cp3's `process.spawn`/`exec`, the
   single-string form (`["/c", "echo tok0"]`, which cp3's Windows quoting
   renders as `cmd /c "echo tok0"`) **hangs**: bounded probes timed out at
   15 s for both `spawn` and `exec`, and the first full cp3 entry run hung
   with no output (killed after ~198 s). The *split* argv form
   (`["/c", "echo", "tok0"]`, unquoted command line) exits immediately -
   as does `exec("git", ["--version"])`, so the runtime machinery itself
   works. The cp3 entry therefore uses split argv for every token child
   (`["/c", "echo", "tok<g>&2&exit", "3"]` for odd children, which still
   yields exactly `tok<g>\r\n` + exit 3). Other languages use the single
   compound string, which their quoting stacks render in forms verified
   above to produce the identical bytes.

## The sleeper, and why it is not `cmd /c ping`

The sleeper workload is `ping -n 30 127.0.0.1` with output discarded,
killed after 50 ms, awaited in all paths. Every entry spawns the **`ping`
executable directly** rather than `cmd /c ping ...`: killing a `cmd`
process does not kill its `ping` grandchild in any of these standard
libraries (cp3's `kill()` is a direct-child `TerminateProcess`; Go/JS/
Rust/Python `kill` likewise signals only the direct child), so the
`cmd /c` spelling would orphan a ~29-second `ping` (holding the inherited
stdout pipe) after every run. `ping` is an external executable, so no
shell is needed to spawn it; the kill-at-50ms behaviour, the discarded
output and the folded `killed_nonzero` boolean are identical. Token
children keep the `cmd /c` spelling because `echo`/`exit 3`/redirection
are cmd builtins (and those children spawn no grandchildren). No entry
leaves an orphan: every failure path kills already-launched children and
awaits them before returning.

## Mechanism per language

| language | launch | streaming consumption | batch join | sleeper kill |
|---|---|---|---|---|
| cpp | `CreateProcessA` + anonymous pipes (C++ stdlib has no process surface; WinAPI) | one `std::thread` reader per stream, `ReadFile` chunks | `WaitForSingleObject` per child, then join readers | `TerminateProcess` after 50 ms sleep, then wait |
| rust | `std::process::Command`, piped stdio | one reader thread per stream (`Read`), returns per-stream totals | `Child::wait`, then join reader threads | `Child::kill` after 50 ms thread sleep, then wait |
| go | `os/exec`, folding writer as `Cmd.Stdout`/`Stderr` | exec's own copying goroutines call `Write` per chunk as it arrives | `Cmd.Wait` (returns only after copying completes) | `Process.Kill` after 50 ms, then `Wait` |
| js | `node:child_process` `spawn`, stdio pipes | `data` events on stdout/stderr streams | per-child promise resolved on `close` (after stdio EOF), `Promise.all` | `child.kill()` after a 50 ms `setTimeout` promise |
| python | `subprocess.Popen`, pipes, `DEVNULL` stdin | one `threading.Thread` reader per stream, raw `os.read` chunks (plain objects, no `__slots__`) | join reader threads, then `wait()` for exit codes | `Popen.kill()` after `time.sleep(0.05)`, then `wait()` in `finally` |
| java | `ProcessBuilder`, piped streams | one reader thread per stream, `InputStream.read` chunks | `waitFor()`, then join reader threads | `destroyForcibly()` after `Thread.sleep(50)`, `waitFor()` in `finally` |
| cp3 | `process.spawn` (reader threads pump both pipes and post `exit`, per the runtime) | `on("data")` / `on("stderr")` listeners fold each chunk | poll the exited counter with `await sleep(1)` (the timer-density join) | no timeout option exists: `await sleep(50)`, then `handle.kill()`, then poll the exit listener |

### cp3 notes

- **The spawn handle must be bound with `let`.** A `const`-bound handle's
  `.on()` hits a C++ const bug (probe-proven in the originating probe);
  every handle here is `let child = process.spawn(...)`.
- There is no timeout option on cp3 spawn, so the 50 ms kill is the manual
  `await sleep(50)` + `kill()` race above. The sleeper registers no data
  listeners: cp3's reader threads still drain its pipes and nothing is
  folded from them.
- Listeners are registered synchronously right after each spawn and only
  capture the module-level counters, so no chunk can be missed and there
  is no per-iteration capture to go wrong.
- The split-argv deviation is documented under "spelling findings" (2).

### Goose: omitted

Inspected rather than assumed: the vendored goose stdlib
(`benchmarks/runner/goose/stdlib/`) contains `base64, binary, csv,
dictionary, exception, json, math, os, regex, std, vec` - and
`os.goose` covers only files, directories, stdio, argv/env and time. There
is no `process` module and no spawn/pipe surface. A natural probe
(`import process;` + spawn) fails to check with:

```text
error: cannot find the module process, looked for
    .../subprocess-streaming/goose/process.goose
    .../benchmarks/runner/goose/stdlib/process.goose
```

So goose is omitted in `runner.py` (`omit`) with that reason, and no
goose entry is authored. Rust is **not** omitted: `std::process` is real
and the entry is verified below.

## Run one by hand

From this case folder (`benchmarks/custom/stdlib/subprocess-streaming/`):

```bash
# cpp (Windows-only entry: cmd/ping spellings)
g++ -std=c++20 -O3 -o subprocess-streaming.exe cpp/main.cpp && ./subprocess-streaming.exe

# rust (benchlib uses the GNU target automatically on this machine, which
# has no link.exe for the default MSVC target)
rustc -C opt-level=3 --target x86_64-pc-windows-gnu -o subprocess-streaming.exe rust/main.rs && ./subprocess-streaming.exe

# go
go build -o subprocess-streaming.exe go/main.go && ./subprocess-streaming.exe

# js
node js/main.mjs

# python
python python/main.py

# java
javac -d out java/Main.java && java -cp out Main

# cp3 (from the cp3/ folder, with cp3c on PATH or by absolute path)
cp3c build src/index.cp3 && ./.cp3/out/index.exe
```

The 6x16 spawn overhead dominates every row (~97 process creations), so these
are launch-cost numbers, not throughput numbers. Batch counts were kept at
6x16: the slowest observed language (go) is well under the ~20 s/run
adjustment threshold, and no language is anywhere near the \<100 ms floor.

## Standalone verification (this machine, during authoring)

Each entry was built (where applicable) and run **once**, standalone -
exact stdout match against the expected line, exit 0, and no orphan
`ping.exe` afterwards (`tasklist` checked after every run; the machine
runs other unrelated processes, which were left untouched):

| language | result | wall |
|---|---|---|
| cpp | exact match | 3279 ms |
| rust | exact match | 3692 ms |
| go | exact match | 11194 ms (14.4 s on a rerun under parallel load) |
| js | exact match | 5486 ms |
| python | exact match | 1960 ms |
| java | exact match | 4242 ms |
| cp3 | exact match (after the split-argv fix above; the quoted-compound form hung - see findings) | 2452 ms |
| goose | omitted (no process module - probe error above) | - |

## Results

_Updated 2026-12-10T09:41:32 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * subprocess-streaming  expected = stdout_bytes=331 stderr_bytes=331 byte_fold=41634 exit3_count=48 killed_nonzero=1 | cross-..
  lang    median ms  best ms   p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  js         1680.1   1680.1   1680.1    -  2.35x faster     45.7        -
  cpp        1864.2   1864.2   1864.2    -  2.11x faster      5.6       28
  rust       2552.8   2552.8   2552.8    -  1.54x faster      6.2      861
  java       2807.4   2807.4   2807.4    -  1.40x faster     47.8        4
  python     2922.8   2922.8   2922.8    -  1.35x faster     14.3        -
  cp3        3940.1   3940.1   3940.1    -      baseline     14.5     1603
  go        18664.6  18664.6  18664.6    -  4.74x slower     14.1     2140
    +  output verified: 7/7 match oracle 'stdout_bytes=331 stderr_bytes=331 byte_fold=41634 exit3_count=48 killed_nonzero=1'

gate: BIG WARN (fix this): subprocess-streaming: cp3 3940 ms is 2.11x cpp (1864 ms), tripwire 1.20x
gate: BIG WARN (fix this): subprocess-streaming: cp3 3940 ms is 1.54x rust (2553 ms), tripwire 1.20x
gate: BIG WARN (fix this): subprocess-streaming: cp3 3940 ms is 2.35x js (1680 ms), tripwire 1.00x
gate: BIG WARN (fix this): subprocess-streaming: cp3 3940 ms is 1.35x python (2923 ms), tripwire 1.00x
gate: BIG WARN (fix this): subprocess-streaming: cp3 3940 ms is 1.40x java (2807 ms), tripwire 1.00x
```
