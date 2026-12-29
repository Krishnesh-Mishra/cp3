# CP3 workspace maintenance

- Run `python -m scripts.cp3dev status` before working with generated directories.
  Check `git worktree list` before moving or cleaning anything under `build/`.
  This directory contains live Git worktrees. Never delete it wholesale.
- Check existing tooling before adding scripts. Use `python -m scripts.cp3dev
  scratch create TASK` with a unique task name for temporary scripts and outputs.
  Keep experiments out of the root of `build/`.
- Move reusable checks into the relevant test area before marking a workspace
  complete with `python -m scripts.cp3dev scratch finish TASK`. Preview eligible
  workspaces with `python -m scripts.cp3dev clean scratch`. Review every candidate
  before applying cleanup. Preserve active work and unclassified files.
- Create new Git worktrees outside disposable output directories. Keep each
  build target and configuration in its own directory. Use `cp3dev doctor`
  to check configuration before reusing a build. Use a separate workspace
  for experimental compiler flags.
- Record the compiler revision, target, build configuration and flags with
  benchmark results. Keep release packages separate from intermediate outputs
  and verify the package before distribution.
