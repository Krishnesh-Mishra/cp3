---
title: "os-probe"
description: "Operating-system surface workload, identical in all five participating languages. Each iteration queries the same five facts:"
---
Operating-system surface workload, identical in all five participating
languages. Each iteration queries the same five facts:

1. platform name (`windows` / `macos` / `linux`)
2. logical CPU count
3. home directory
4. temp directory
5. hostname

The platform maps to `1`/`2`/`3` and becomes a "documented platform" boolean;
the CPU count and the three strings become non-empty/positive booleans. Fold
only those booleans, weighted `16/8/4/2/1`:

```text
term     = platform_ok * 16 + cpu_ok * 8 + home_ok * 4 + temp_ok * 2 + host_ok
checksum = (checksum * 31 + term) % 1000003
```

One line, one integer: `208981`.

No path, hostname or core count is folded, so the checksum is identical on
every machine and every supported OS. The task measures the repeated probe
cost, not the machine's identity.

## Language notes

- cpp: `std::thread::hardware_concurrency`, `std::getenv` for
  `USERPROFILE`/`HOME`, `TEMP`/`TMP` and `COMPUTERNAME`/`HOSTNAME`.
- go: `runtime.GOOS`, `runtime.NumCPU`, `os.UserHomeDir`, `os.TempDir`,
  `os.Hostname`.
- js: `node:os` `platform`, `availableParallelism`, `homedir`, `tmpdir`,
  `hostname`.
- python: `sys.platform`, `os.cpu_count`, `os.path.expanduser`,
  `tempfile.gettempdir`, `socket.gethostname`.
- cp3: `std/os` `platform`, `cpus`, `homedir`, `tmpdir`, `hostname`.
- rust: **omitted** - Rust `std` has no hostname/platform probe without
  `libc` or a crate; hand-rolling the bindings would compare dependencies.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o os-probe.exe main.cpp
./os-probe.exe

# go
go build -o os-probe.exe main.go
./os-probe.exe

# js
node main.mjs

# python
python main.py

# cp3
build/bin/cp3c.exe build benchmarks/cases/os-probe/cp3/src/index.cp3
build/bin/cp3c.exe run benchmarks/cases/os-probe/cp3/src/index.cp3
```

The oracle value is re-derived by `../../runner/oracle.py` (`os_probe_checksum`):

```bash
python benchmarks/runner/oracle.py
```

Rerun the tier with `python benchmarks/runner/run_benchmark.py --only os-probe`.

## Results

_Updated 2026-12-03T23:46:40 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ os-probe  expected = 208981 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  java        188.3    183.0   211.0   4.4  1.27x faster     43.4        2
  cp3         239.8    233.6   403.7  23.4      baseline      9.0      740
  cpp         241.3    238.8   313.1   9.1  1.01x slower      4.3       24
  go          495.2    489.8   901.4  23.8  2.07x slower     11.9     1758
  python      680.1    658.3   722.4   3.0  2.84x slower     14.2        -
  js         2019.4   1976.8  2107.7   2.4  8.42x slower     42.3        -
    ✓  output verified: 6/6 match oracle '208981'

gate: BIG WARN (fix this): os-probe: cp3 240 ms is 1.27x java (188 ms), tripwire 1.00x
```
