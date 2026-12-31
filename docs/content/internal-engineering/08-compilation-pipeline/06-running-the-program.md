---
title: "Step 6: Running the program"
---
**Input:** the linked executable. **Output:** program behaviour, consisting of output, files, network calls, and an exit code. **Inspection:** at the terminal; no file is produced for inspection at this stage.

## Program launch

`cp3c run` (and the bare-filename shorthand) builds through step 5 and then starts the executable as a child process. Extra words after the file, and everything after `--`, are passed as program arguments. The child standard output is not modified: short progress lines during the build ("checking source and imports…", "generating native code…", "preparing native build…") are written to standard error on a terminal and never enter program output. Scripts capturing standard output receive exactly the program output, byte for byte. The launch and the exit-code pass-through are implemented in `src/cli/src/commands/build/build.cpp` (`buildWithToolchain`) and, for package tools, in `src/cli/src/commands/run/exec.cpp`.

```sh
cp3c run app.cp3 -- --port 8080
cp3c app.cp3 extra words here
```

## Exit codes

- The build failed (steps 1–5): `run` exits `1` (compile error) or `2` (usage error) and the program never starts.
- The program ran: `run` returns **the program exit code**. A program exiting `7` causes the command to exit `7`. This pass-through is a common source of the incorrect interpretation "the compiler failed with code 7"; the program, not the compiler, selected 7.
- `cp3c exec` behaves the same way for a package tool's binary (see [Packages and .cp3pak](/package-management/00-overview)). `cp3c test` collapses each file's result to pass/fail and reports its own `0`/`1` (see [Test your programs](/cli-and-compiler/01-cli-commands/06-test)).

## Development loop

`cp3c dev` automates this step: it runs the program, watches the module-graph files (plus `config/package.json`), and after a substantive save rebuilds through the complete pipeline. The replacement rules are as follows:

- Saves within a 25 ms quiet window collapse into one rebuild.
- A save with unchanged content (hash-verified) restarts nothing.
- The old program keeps running during a rebuild and is swapped only when the new executable is ready.
- A failed rebuild leaves the last successful program running; diagnostics are printed and the session continues.
- `--once` turns `dev` into a single build-and-run that exits with the program.

Full treatment: [Dev mode](/cli-and-compiler/01-cli-commands/03-dev).

## Step 6 failures

A stack trace, a thrown value, a hang, or an incorrect result after launch is a step-6 (program) failure, regardless of perceived relation to the compiler. The build succeeded; the artifact is in `.cp3/out/`. Debug it as a program: reproduce the failure with the built executable directly, reduce the input, and only then investigate the translation. If the same CP3 source is shown to misbehave only after translation, report the CP3 source, command, profile, toolchain, and the generated C++ from `.cp3/build/`.

## Progress output on standard error

Tools that consume program standard output (pipes, test harnesses, CI logs) depend on byte-exact output from the *program*. Build messages would corrupt that output. Every phase line emitted during `run`, including progress, `formatted ...`, `removed ...`, and script banners, therefore uses standard error, and standard output remains reserved for the program. Piping `cp3c run app.cp3` into a file yields program output only.
