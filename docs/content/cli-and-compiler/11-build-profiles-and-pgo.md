---
title: Build profiles and PGO
---
A **build profile** is a named set of choices for the C++ compiler: the optimization level, whether debug information is retained, and whether previously cached objects may be reused. CP3 has three profiles. Commands select a default profile before any flags are supplied:

- `cp3c build` → **release** (optimized, clean rebuild);
- `cp3c run`, `cp3c dev` → **incremental** (cached);
- `cp3c warm` → **incremental**, forcibly (it overrides even `--release`).

Record the profile with every timing measurement or defect report. Measurements from different profiles concern different programs.

## The three profiles

| Profile | Flag | What Clang is told | Cache |
| --- | --- | --- | --- |
| Incremental (default for `run`/`dev`/`warm`) | `--incremental` | `-O0`, no LTO, no native-ISA flag, no unrolling, no math-errno removal, no PGO. Per-module translation units, a shared header, and a precompiled header. | Reused across runs (see [How reuse decides](./09-project-settings-and-cache/03-how-reuse-decides.md)) |
| Debug | `--debug` | `-O0 -g` (optimisation off, debug symbols on). No section garbage-collection at link, so the debugger sees everything. | Reused incrementally |
| Release (default for `build`) | `--release` | `-O3`, `-flto`, `-march=native` (or `-mcpu=native` on ARM), `-funroll-loops`, `-fno-math-errno`, `-ffunction-sections -fdata-sections`, `-fno-plt` on Linux; linker gets `--gc-sections`. | **Ignored**: `.cp3/build` and `.cp3/cache` are wiped, everything recompiles |

All compiles use `-std=c++23`. The release profile is a clean rebuild, always: it never reuses cached objects and never carries a stale cache into the binary.

At most one profile flag may be given. `--release --debug` together is a usage error (exit `2`).

## Release flags

| Flag | Default in release | Effect when given |
| --- | --- | --- |
| `--no-lto` | LTO on | Drop `-flto` from compile and link. |
| `--no-native` | native ISA on | Drop `-march=native`/`-mcpu=native`. The binary is less optimized for the build machine and is portable; use it when the binary must run on a different CPU than the build machine. |
| `--no-unroll` | unrolling on | Drop `-funroll-loops`. |
| `--strict-fp` | errno-dropping on | Keep `-fno-math-errno` off, preserving the traditional `errno`-setting behaviour of math functions. Exactness is preferred over speed. |
| `--opt-level <0-3\|s\|z>` | `3` | Override the `-O` level. `s`/`z` favour size. **Release only in effect**: incremental builds ignore it (hard-wired `-O0`), and debug builds ignore it (`-O0 -g` fixed). |
| `--no-pgo` | auto-profile on | Disable automatic use of `.cp3/pgo/default.profdata` (below). |
| `--max-memory <MB\|N%>` | 70% of RAM | Cap code-generation memory. Accepts megabytes or a percentage of total physical memory. Shared by all profiles. |
| `--pgo <file.profdata>` | auto-detect | Consume this Clang profile instead of the auto-detected one. |

Common pitfall: supplying release flags on an incremental build and expecting an effect. `--no-lto` on the default `run` profile is parsed and ignored; those flags are effective only in release. To obtain their effect, `--release` must also be supplied.

## Incremental builds

Incremental builds split the program into per-module units under a shared header, compile them independently (a precompiled header covers the always-included headers), and reuse objects whose keys still match. A link stamp omits relinking when no linked input has changed. The development loop therefore consists of `-O0` code generation with maximal reuse. Do not compare its timings with an optimized release binary from another language; workloads and contracts differ.

## Debug builds

`--debug` emits `-O0 -g` and retains every function and data section at link time (`--gc-sections` omitted), so debuggers observe the source program. It exists for source-level debugging. Do not measure performance with it, and do not distribute binaries built with it.

## Profile-guided optimisation (PGO)

**PGO** permits the C++ compiler to optimize using *observed* behaviour: build once with instrumentation, run a representative workload, and then rebuild with the collected profile so that frequently executed paths receive aggressive optimization. Two explicit phases are required:

```sh
cp3c build --pgo-generate=/path/to/raw
# ...run the instrumented binary on representative input...
cp3c build --pgo /path/to/default.profdata
```

1. **Instrument** — `--pgo-generate[=<dir>]` (release profile required). With a directory, raw profiles are written there as `default_%m_%p.profraw` files; without a directory, they are written to `.cp3/pgo/raw/`. Exercise the binary with representative input and merge the raw profiles into a `.profdata` file with the toolchain profiling tool (`llvm-profdata`).
2. **Consume** — rebuild with `--pgo <file.profdata>`, or place the merged profile at `.cp3/pgo/default.profdata` so that release builds use it automatically.

The following rules apply:

- `--pgo-generate` requires the release profile; the CLI rejects it otherwise (`--pgo-generate requires the release profile (use --release)`), naming the fix.
- `--pgo` and `--pgo-generate` are mutually exclusive.
- `--pgo-generate=` with an empty directory is a usage error.
- Release builds **automatically** use `.cp3/pgo/default.profdata` when it exists — unless `--no-pgo` is passed or an explicit `--pgo` wins. A `--pgo` path that does not exist fails immediately with `PGO profile not found` (exit `2`) before any compilation.
- On Windows/MinGW targets the instrumented link requires the Clang profile runtime (`libclang_rt.profile.a`); when it is missing, the build reports the deficiency before compiling all inputs and identifies the supported alternative (consume an existing profile with `--pgo`).
- PGO cannot make an unsafe transformation correct and does not replace semantic analysis. It tunes native decisions with observed data. Train on representative input; otherwise the binary is tuned for a workload that is never executed.

Common pitfall: profiling a minimal input and concluding that PGO "does not work" for the actual workload. The profile is only as representative as the run that produced it.

## Profile selection

| Situation | Profile |
| --- | --- |
| Edit, rebuild, restart loop | incremental (default for `run`/`dev`) |
| Distribution binary and release checks | release (default for `build`) |
| Source-level debugging | debug |
| Timing comparisons and benchmarks | release, identical flags, identical machine; state all three |

## Benchmark requirements

Both sides of any comparison must use the same profile, toolchain, machine, and workload, with verified output. Repeat measurements sufficiently to observe variation; report the median and spread, not only the best run; state whether timing includes startup, compilation, or steady state only. A single fast run is not a median, and a median is not proof. Measurement requirements are given in [Tests and verification](./08-tests-and-verification.md); verification that a transformation occurred is described in [Generated C++ inspection](./10-generated-cpp-inspection.md).

## Flag placement in compile and link steps

The same optimization settings are passed to **both** the compile and link steps, because with LTO the principal code generation occurs at link time; `-flto` at compile alone would not be honored at link. Linking also adds `--gc-sections` (outside debug), prefers `ld.lld` when present beside the compiler, links statically on Windows (with explicit `winpthread`), and on bundled Linux toolchains adds static libstdc++/libgcc. None of this is adjustable beyond the flags described above; it is recorded here so that `--verbose` output is interpretable.

## Related pages

- [Run, build, and warm](./01-cli-commands/01-run-build-and-warm.md)
- [Native toolchains](./05-native-toolchains.md)
- [Project settings and build cache](./09-project-settings-and-cache/index.md)
- [Tests and verification](./08-tests-and-verification.md)
