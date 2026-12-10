---
title: Dev mode
---
`dev` automates the editing loop. It builds the program, runs it, watches the project files, and after each save rebuilds and restarts the program. The previous executable continues running during a rebuild and is replaced only when the new build is ready. If a rebuild fails, the last successful executable remains running.

## Examples

```sh
cp3c dev
cp3c dev src/index.cp3
cp3c dev src/index.cp3 --once
cp3c warm
cp3c dev
```

Run `warm` before a long session. It performs the one-time cold build in advance, so the first save in `dev` does not stall.

## Watched files

`dev` watches every file in the program's module graph — the entry file, every local import, injected prelude files — plus the project's `package.json`. Watching uses operating-system file events where available (directory-change notifications on Windows, inotify on Linux, kqueue on macOS), with a polling fallback.

Details that matter in practice:

- Saves are grouped: a burst of edits triggers one rebuild after a short quiet window (25 milliseconds), not one rebuild per keystroke.
- A save whose content did not change (confirmed by a content hash) does not restart the program.
- On a compile error, diagnostics print and the previously running copy is left untouched.

## Flags

| Flag | Default | Meaning |
| --- | --- | --- |
| `--once` | off (watch forever) | Build and run exactly once, then exit when the program exits. Useful in scripts and CI. |
| `--release`, `--incremental`, `--debug` | incremental | The usual build profiles. `dev` runs the full pipeline each rebuild; the profile still decides speed versus optimisation. See [Build profiles and PGO](../11-build-profiles-and-pgo.md). |
| `--verbose` | off | Show the chosen toolchain and pipeline steps on every rebuild. |
| `--show-runtime` / `--show` | off | Mirror runtime sources into `.cp3/build/_runtime/` (see [Generated C++ inspection](../10-generated-cpp-inspection.md)). |

With no file argument, `dev` resolves the entry like `run` and `build` (see [Run, build, and warm](./01-run-build-and-warm.md)).

## Output and exit behaviour

- Program output is written to the terminal as usual; compiler diagnostics are written to standard error.
- In watch mode, `dev` runs until interrupted (Ctrl+C). There is no "success" exit in this mode.
- With `--once`, the session ends when the program ends. Exit codes then follow the build-and-run rules: build failure exits `1`; a usage problem exits `2`.
- A failed rebuild in watch mode does **not** stop the session or terminate the running program. Correct the error and save again; the loop resumes.

## Common pitfalls

- **Expecting `dev` to stop on the first error.** It deliberately does not. The last successful program continues running, so an incomplete edit does not terminate the session.
- **Running from the wrong directory.** `dev` resolves the entry from the current directory. Run it from the project root or pass the file explicitly.
- **Using `dev` in CI.** Watch mode never exits. Use `dev --once` or `run` in scripts.

## Executable replacement after process exit

On Windows, a running executable file cannot always be overwritten. Internally, `dev` may defer replacement of the executable until the old child process exits, and then complete the replacement. No action is required. The behaviour is described so that it is not unexpected. The environment variable `CP3_DEV_WATCH_DEBUG` enables additional watcher diagnostics (see [Environment variables](../09-project-settings-and-cache/04-environment-variables.md)).
