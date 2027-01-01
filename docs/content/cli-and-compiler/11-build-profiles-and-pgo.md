---
title: Build profiles and PGO
---
A **build profile** is a named set of choices for the C++ compiler: the optimization level, whether debug information is retained, and whether previously cached objects may be reused. CP3 has three built-in profiles. Commands select a default profile before any flags are supplied:

- `cp3c build` → **release** (optimized, clean rebuild);
- `cp3c run`, `cp3c dev` → **incremental** (cached);
- `cp3c warm` → **incremental**, forcibly (it overrides even `--release`).

Record the profile with every timing measurement or defect report. Measurements from different profiles concern different programs.

## Configure a build

Change only the settings you need in `config/build.json`. The following project uses portable release settings except on Apple silicon and offers a smaller distribution profile.

```json
{
  "build": "release",
  "run": "incremental",
  "compiler": { "jobs": "auto", "maxMemory": "70%" },
  "output": { "name": "readings", "directory": ".cp3/out", "bundleNativeLibraries": true },
  "profiles": {
    "release": {
      "nativeCPU": false,
      "targets": {
        "windows": { "output": { "bundleNativeLibraries": true } },
        "linux": { "pgo": false },
        "macos-arm64": { "nativeCPU": true }
      }
    },
    "small": {
      "extends": "release",
      "optimization": "z",
      "output": { "directory": "dist" }
    }
  }
}
```

```sh
cp3c config check
cp3c config show --profile small
cp3c config show --profile release --no-lto --opt-level z
cp3c build --profile small
```

Built-ins exist even with an empty file. A custom profile inherits release unless it names a parent with `extends`. Cycles and missing parents are errors. CP3 applies global settings, then each parent and finally the selected profile. At each level it applies the common fields, then the host OS and finally the OS and architecture together. Explicit CLI flags win. Targets customize the host build. They do not select a cross-compiler.

| Setting | Effect |
| --- | --- |
| `compiler` | Set `maxMemory` in MB or as a percentage, `jobs` to a positive integer or `"auto"`, and `allowPerfCost` to [acknowledged costs](./09-project-settings-and-cache/01-manifest-fields.md). |
| `output` | Choose a file stem, project-relative directory and whether to copy native libraries. |
| `diagnostics` | Set `warningsAsErrors` or list warning codes in `suppress`. Suppression applies first. |
| Profile options | `cache` controls object reuse. `debugSymbols` emits debugging information. Disable `strip` to keep it in the binary. |
| Optimization | Use `optimization` (0 to 3, `"s"` or `"z"`), `lto`, `nativeCPU`, `unrollLoops` and `strictFP`. |
| `pgo` | `"auto"` looks for the default profile, `true` requires it, `false` disables it and a file path selects merged data. |

Compiler, output and diagnostic fields can be set globally, per profile or per target. Objects merge by field. Arrays replace inherited arrays. For packages, `files`, `cacheBinary` and `bundleDependencies` belong at the top of the build file.

## The three profiles

| Profile | Flag | Native build settings | Cache |
| --- | --- | --- | --- |
| Incremental (default for `run`/`dev`/`warm`) | `--incremental` | `-O0`, no LTO, no native-ISA flag, no unrolling, no math-errno removal, no PGO. | Reused across runs (see [How reuse decides](/internal-engineering/11-build-cache/03-how-reuse-decides/)) |
| Debug | `--debug` | `-O0 -g` (optimisation off, debug symbols on). No section garbage-collection at link, so the debugger sees everything. | Reused incrementally |
| Release (default for `build`) | `--release` | `-O3`, `-flto`, `-march=native` (or `-mcpu=native` on ARM), `-funroll-loops`, `-fno-math-errno`, `-ffunction-sections -fdata-sections`, `-fno-plt` on Linux; linker gets `--gc-sections`. | **Ignored**: `.cp3/build` and `.cp3/cache` are wiped, everything recompiles |

The built-in release profile defaults to a clean rebuild.

The generated release profile enables `strip`. To keep symbols for debugging an optimized build, set `debugSymbols` to true and `strip` to false in that profile. At most one profile flag may be given. `--release --debug` together is a usage error (exit `2`).

## Release flags

| Flag | Default in release | Effect when given |
| --- | --- | --- |
| `--no-lto` | LTO on | Drop `-flto` from compile and link. |
| `--no-native` | native ISA on | Drop `-march=native`/`-mcpu=native`. The binary is less optimized for the build machine and is portable; use it when the binary must run on a different CPU than the build machine. |
| `--no-unroll` | unrolling on | Drop `-funroll-loops`. |
| `--strict-fp` | errno-dropping on | Keep `-fno-math-errno` off, preserving the traditional `errno`-setting behaviour of math functions. Exactness is preferred over speed. |
| `--opt-level <0-3\|s\|z>` | `3` | Override the `-O` level. `s`/`z` favour size. Project profiles can override their default level. |
| `--no-pgo` | auto-profile on | Disable automatic use of `.cp3/pgo/default.profdata` (below). |
| `--max-memory <MB\|N%>` | 70% of RAM | Limit the memory used during the build. Accepts megabytes or a percentage of total physical memory. Shared by all profiles. |
| `--pgo <file.profdata>` | auto-detect | Consume this merged profile instead of the auto-detected one. |

Common pitfall: supplying release flags on an incremental build and expecting an effect. `--no-lto` on the default `run` profile is parsed and ignored; those flags are effective only in release. To obtain their effect, `--release` must also be supplied.

## Incremental builds

Incremental builds reuse previously built output that is still current, and rebuild only what has changed. The development loop therefore consists of `-O0` code with maximal reuse. Do not compare its timings with an optimised release binary from another language; workloads and contracts differ. How reuse is decided is described in [Build cache and reuse](/internal-engineering/11-build-cache/).

## Debug builds

`--debug` emits `-O0 -g` and retains every function and data section at link time (`--gc-sections` omitted), so debuggers observe the source program. It exists for source-level debugging. Do not measure performance with it, and do not distribute binaries built with it.

## Profile-guided optimisation (PGO)

**PGO** permits the C++ compiler to optimize using *observed* behaviour: build once with instrumentation, run a representative workload, and then rebuild with the collected profile so that frequently executed paths receive aggressive optimization. Two explicit phases are required:

```sh
cp3c build --pgo-generate=/path/to/raw
# ...run the instrumented binary on representative input...
cp3c build --pgo /path/to/default.profdata
```

1. **Instrument** — `--pgo-generate[=<dir>]` (release profile required). Raw profiles are written to the given directory, or to `.cp3/pgo/raw/` when no directory is given. Exercise the binary with representative input and merge the raw profiles into a `.profdata` file with the toolchain profiling tool (`llvm-profdata`).
2. **Consume** — rebuild with `--pgo <file.profdata>`, or place the merged profile at `.cp3/pgo/default.profdata` so that release builds use it automatically.

The following rules apply:

- `--pgo-generate` requires the release profile; the CLI rejects it otherwise (`--pgo-generate requires the release profile (use --release)`), naming the fix.
- `--pgo` and `--pgo-generate` are mutually exclusive.
- `--pgo-generate=` with an empty directory is a usage error.
- Release builds **automatically** use `.cp3/pgo/default.profdata` when it exists — unless `--no-pgo` is passed or an explicit `--pgo` wins. A `--pgo` path that does not exist fails immediately with `PGO profile not found` (exit `2`) before any compilation.
- On Windows/MinGW targets, an instrumented build requires the merged profile runtime. When it is missing, the build reports the problem before compiling and identifies the alternative: consume an existing profile with `--pgo`.
- Train on representative input; otherwise the binary is tuned for a workload that is never executed. Profiling a minimal input and concluding that PGO has no effect on the actual workload is a common error.

## Profile selection

| Situation | Profile |
| --- | --- |
| Edit, rebuild, restart loop | incremental (default for `run`/`dev`) |
| Distribution binary and release checks | release (default for `build`) |
| Source-level debugging | debug |
| Timing comparisons and benchmarks | release, identical flags, identical machine; state all three |

## Benchmark requirements

Both sides of any comparison must use the same profile, toolchain, machine, and workload, with verified output. Repeat measurements sufficiently to observe variation; report the median and spread, not only the best run; state whether timing includes startup, compilation, or steady state only. A single fast run is not a median, and a median is not proof. Measurement requirements are given in [Tests and verification](./08-tests-and-verification.md); verification that a transformation occurred is described in [Generated C++ inspection](./10-generated-cpp-inspection.md).

The exact compile and link commands for a build are printed by `--verbose`; retain that output with any timing measurement or defect report.

## Related pages

- [Run, build, and warm](./01-cli-commands/01-run-build-and-warm.md)
- [Project settings](./09-project-settings-and-cache/index.md)
- [Tests and verification](./08-tests-and-verification.md)
