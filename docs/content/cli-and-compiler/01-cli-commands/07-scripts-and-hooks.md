---
title: Scripts and hooks
---
`package.json` can store named scripts. Entering the script name runs the stored shell command. The same storage provides **lifecycle hooks**: commands that run automatically before and after certain built-in commands. This lesson describes both mechanisms.

## Examples

```sh
cp3c start
cp3c verify
cp3c build
cp3c run src/index.cp3
```

The first two lines run scripts named `start` and `verify`. The last two are built-in commands, which may also trigger hooks.

## Named scripts: `cp3c <name>`

```json
{
  "scripts": {
    "start": "cp3c run src/index.cp3",
    "greet": "echo hello from my project"
  }
}
```

Here, `cp3c start` runs `cp3c run src/index.cp3` through the system shell, in the project root (the nearest `package.json` searching upward from the current directory). The compiler prints `running script '<name>': <command>` to standard error first.

The following rules are defined by the implementation:

- The first word must not start with `-` and must not be a `.cp3` path (that is the `run` shorthand).
- `scripts` must be an object, and the named entry must be a non-empty string; anything else is a usage error (exit `2`) naming the problem.
- A script invocation takes **no extra arguments**. `cp3c start extra` is a usage error; scripts receive the shell, not arguments. Run the underlying command directly to pass arguments.
- The script runs through the platform shell, so redirects, pipes, and chains in the script behave as shell syntax defines.
- The script exit code becomes the command exit code. A script that cannot start a shell reports `could not start a shell for script` and is treated as a compile-style failure (`1`).

`cp3c init` writes three scripts, `start`, `verify`, and `build`, pointing at the entry file (see [Init](./05-init.md)). `build` here is a *script* name that shares a word with a built-in command; the next section explains why that is permitted.

## Reserved names

Built-in command words are reserved. If `package.json` defines a script with a reserved name, invoking it fails:

```text
cp3c: package.json script 'run' conflicts with the reserved cp3c command 'run'; rename the script in package.json
```

The built-in commands `dev`, `build` and `check` run even when entries with those names exist in `scripts`. To make a custom build step callable by name, give it a distinct name such as `build-assets`. To run it automatically, use `prebuild`.

## Lifecycle hooks: `pre<command>` and `post<command>`

Hooks are scripts with special names. For the built-in commands `run`, `build`, `check`, `dev`, `fmt`, `clean`, and `install`:

- `pre<name>` — the literal prefix `pre` plus the command word (`prerun`, `prebuild`, `precheck`, `predev`, `prefmt`, `preclean`, `preinstall`) — runs **before** the command. If it fails or cannot start, the command aborts and the hook's exit code is reported instead.
- `post<name>` (`postrun`, `postbuild`, and so on) runs **only after a successful command**. A failed build never triggers its post hook.

```json
{
  "scripts": {
    "prebuild": "echo about to build",
    "postbuild": "echo built ok"
  }
}
```

Common pitfall: naming a hook `pre-run` or `pre_build`. The name is the literal concatenation of `pre` and the command word, with no separator.

## Scripts that call `cp3c`

A script may itself call `cp3c` (for example `start` calling `cp3c run`). Such a nested invocation runs the built-in command directly and does not trigger the same hooks again; no manual setting is required. The compiler marks the child shell environment so that nested invocations behave in this way (see [Environment variables](../09-project-settings-and-cache/04-environment-variables.md)).

Commands that never run hooks at all: `lsp`, `dap`, `native-install`, and `docs`. Merely opening a file in an editor must not execute project scripts.

## Output and exit behaviour

- `running script '<name>': <command>` prints to standard error before each script or hook.
- A failing `pre` hook aborts the command: its exit code is reported (`script '<name>' failed (exit <n>)`) and the built-in never runs.
- A failing `post` hook replaces the command's success with the hook's failure code.
- A script-name conflict with a reserved word exits `2` with the rename advice above.

## Lookup location

Script and hook lookup finds the nearest `package.json` by walking **upward** from the current directory, and the shell command runs with that directory as its working directory. Running `cp3c start` from a subdirectory of the project therefore behaves as execution from the root. (`clean`, by contrast, is current-directory only; see [Format and clean](./04-fmt-and-clean.md).)
