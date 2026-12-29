# CP3 developer tooling

Start at the repository root with `.\cp3dev.cmd` on Windows or `./cp3dev`
on Linux. The [command guide](../docs/BUILD.md) covers day-to-day use.

## Package boundaries

| Path | Responsibility |
| --- | --- |
| `cp3dev/__main__.py` | Start the package from either repository launcher |
| `cp3dev/cli.py` | Parse forwarded arguments, dispatch handlers, manage the workspace lock and exit codes |
| `cp3dev/commands/registry.py` | Register command modules in help order |
| `cp3dev/commands/` | Own the flags and behavior of each command family |
| `cp3dev/options.py` | Share build targets, configurations and argument types |
| `cp3dev/process.py` | Set up child processes and compiler environment variables |
| `cp3dev/workspace.py` | Resolve paths, validate removal boundaries, lock operations and write receipts |
| `cp3dev/output_cleanup.py` | Identify and discard generated test directories |
| `cp3dev/ui/controls.py` | Implement keyboard navigation, text fields and confirmations |
| `cp3dev/ui/wizard.py` | Turn menu choices into the same arguments used by the CLI |
| `benchmarks/` | Implement the shared suite engines and upstream adapters |
| `tests/` | Exercise the CLI, terminal controls, process environment and filesystem safeguards |

## Adding a command

1. Add a module in `cp3dev/commands/`, or extend the module that already owns
   the operation. Use lowercase names with underscores. Define `register(sub)`
   and bind the handler with `set_defaults(handler=run)`. Return an integer
   exit code. Use `needs_confirm=True` for handlers receiving a confirmation
   callback. Keep imports free of process launches and file writes.
2. Add the module to `COMMAND_MODULES` in `registry.py`. Operations acquire
   the workspace lock by default. Review read-only behavior in `cli.py` if
   the command needs to run concurrently. Reuse shared options and import
   definitions from their owning module.
3. Expose interactive choices in `ui/wizard.py`. Return arguments to the
   dispatcher. Keep optional terminal imports inside `ui/` so a clean
   checkout can use direct commands before installing the wizard.
4. Add focused tests under `scripts/tests/test_*.py`. Use temporary directories
   for filesystem tests. Run `.\cp3dev.cmd tool workspace-tests` and exercise
   the command and its wizard path. Update examples and CI consumers together.

For a new custom benchmark, keep `runner.py` with the case inputs in
`benchmarks/custom/cases/<category>/<case>/`. The CLI and wizard discover
the case automatically. Verify with `.\cp3dev.cmd bench custom --list`.

## Environment

The launchers use the active Python interpreter on PATH. Set `CP3DEV_PYTHON`
to an interpreter executable to override that choice. For compiler, test and
managed benchmark invocations, the selection order is `--cp3c`, then `CP3C`,
then a managed compiler build. An explicit compiler path skips rebuilding.

The launcher supplies `CP3_ROOT`, `CP3C` and the selected compiler's directory
on PATH to compiler-dependent child processes. These changes end when the
command exits. The user's shell and global PATH remain unchanged.
