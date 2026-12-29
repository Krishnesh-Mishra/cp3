# CP3 workspace maintenance

- Use `.\cp3dev.cmd` from the repository root for all developer operations
  (`./cp3dev` on Linux). See [the command guide](docs/BUILD.md).
  Never manipulate `build/` directly or hard-code paths into generated trees.
  Use the command's scratch workspace for temporary work. If an operation is
  missing, implement it in `scripts/` and expose it through cp3dev first.
- Whenever you change a build, test, benchmark, documentation, release or
  helper script, keep the corresponding cp3dev commands, aliases, forwarded
  flags, wizard, help, examples and CI calls in sync. Exercise the affected
  command before finishing. Keep each benchmark's `runner.py` beside its
  inputs under `benchmarks/<suite>/cases/` for automatic discovery.
  Keep shared launchers and tooling in `scripts/benchmarks/`.
  Follow the [tooling structure](scripts/README.md) for command registration
  and run `.\cp3dev.cmd tool workspace-tests` after changing the launcher.
- Run `.\cp3dev.cmd status` before working with generated directories.
  Check `git worktree list` before moving or cleaning anything under `build/`.
  This directory contains live Git worktrees. Never delete it wholesale.
- Check existing tooling before adding scripts. Use `.\cp3dev.cmd scratch create TASK` with a unique task name for temporary scripts and outputs.
  Keep experiments out of the root of `build/`.
- Move reusable checks into the relevant test area before discarding a workspace
  with `.\cp3dev.cmd scratch finish TASK`. Preview with
  `.\cp3dev.cmd scratch finish TASK --dry-run`. Review every candidate
  before applying cleanup. Preserve active work and unclassified files.
- Create new Git worktrees outside disposable output directories. Keep each
  build target and configuration in its own directory. Use `.\cp3dev.cmd doctor`
  to check configuration before reusing a build. Use a separate workspace
  for experimental compiler flags.
- Record the compiler revision, target, build configuration and flags with
  benchmark results. Keep release packages separate from intermediate outputs
  and verify the package before distribution.
