# CP3 development

Before starting a task, read and follow the [cp3dev usage guide](.agents/cp3dev-usage.md).
Use `.\cp3dev.cmd` from the repository root (`./cp3dev` on Linux) for developer
operations. Manage `build/` exclusively through cp3dev.

Read the [documentation guide](.agents/docs-usage.md) before writing docs and
the [test guide](.agents/test-usage.md) before adding or changing tests.
Apply both guides in the same change for the following work.

- **Optimizations** — Update the optimization inventory and cover the
  optimized path, fallback and relevant edge cases with regression tests.
- **Features and changes to language behavior or public APIs** — Update
  the affected documentation and examples. Add tests for the new behavior
  and any new diagnostics. Extend existing suites wherever possible.
