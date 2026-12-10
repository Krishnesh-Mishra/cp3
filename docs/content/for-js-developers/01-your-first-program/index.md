---
title: "First CP3 program"
---
Create a project, check it, run it, and build one native executable. The remaining chapters document the differences in spelling and semantics.

## In this section

- [Create and run](./01-create-and-run.md) - `init`, `check`, `run`, `build`, and a first typed program
- [Console, Math, and builtins](./02-console-math-and-builtins.md) - what needs an import and what is already global

## The four commands

| Command | Job |
| --- | --- |
| `cp3 init name --yes` | Scaffold `package.json` plus `src/index.cp3` |
| `cp3 check` | Parse and type-check only; does not run, and does not prove native linking works |
| `cp3 run` | Build, then execute |
| `cp3 build` | Build and link the executable under `.cp3/out/`; does not run it |

Install a full CP3 distribution first (it includes the Clang toolchain). In a repository checkout, the built binary is `cp3c`; the installed `cp3` command forwards to it.

**Next:** [Create and run](./01-create-and-run.md).
