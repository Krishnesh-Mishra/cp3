---
title: Environment variables
---
An **environment variable** is a named setting that the shell passes to every program it launches. CP3 reads several such variables. Most are optional refinements; some are set by the compiler itself and are encountered in scripts.

## User-settable variables

| Variable | Effect | Default when unset |
| --- | --- | --- |
| `CP3_CONFIG_DIR` | Override the directory holding local probe and update records. Used by tests and CI to isolate configuration. | `%APPDATA%\cp3` on Windows; `$XDG_CONFIG_HOME/cp3` or `~/.config/cp3` elsewhere. |
| `NO_COLOR` | Disable colour in formatted diagnostic output. Setting the variable (to any value) turns colour off; the layout stays. | Unset: colour on interactive terminals. |
| `CP3_NO_UPDATE_CHECK` | Silence the background "newer compiler available" reminder most commands may print. Any non-empty value disables it. | Unset: the periodic check may run (cached, throttled). |
| `CP3_GITHUB_API_URL` | Override the GitHub API base URL used by install/update/upgrade network calls. Mainly for mirrors, proxies, and tests. | The public GitHub API endpoint. |
| `CP3_GITHUB_TOKEN` | Authenticate GitHub API calls made by `install`, `update`, and `upgrade`, for example to access private repositories or a higher rate limit. | Unset: unauthenticated requests. |
| `CP3_ROOT` | Tell parts of the toolchain (editor VSIX lookup, runtime location) where the CP3 installation root is, when it cannot be derived from the executable path. | Derived from the executable's location. |

## Variable set by the compiler

| Variable | Effect |
| --- | --- |
| `CP3_SCRIPT_GUARD` | Set to `1` inside shells spawned by the compiler for `config/scripts.json` scripts and hooks, so nested `cp3c` calls skip hook dispatch instead of recursing. Manual setting is not required; its presence in a script environment indicates a parent `cp3c` invocation. See [Scripts and hooks](../01-cli-commands/07-scripts-and-hooks.md). |
| `CP3_SCRIPT_DEPTH` | The compiler counts nested named scripts and stops at a depth of 16 to catch cycles. Leave this unset in your shell. |

## Diagnostic switches

Setting these variables prints additional diagnostics. Setting them in normal use is harmless but unnecessary:

| Variable | Effect |
| --- | --- |
| `CP3_INCREMENTAL_DEBUG` | Additional diagnostics during incremental builds in `run`. |
| `CP3_DEV_WATCH_DEBUG` | Additional diagnostics from the `dev` file watcher. |

## Isolate a build

In a POSIX shell, prefix one command with the variables that apply to it.

```sh
CP3_CONFIG_DIR="$PWD/.cp3/tmp/config" CP3_NO_UPDATE_CHECK=1 cp3 check
```

This isolates local configuration and suppresses the update reminder for that invocation. The project still reads `config/package.json` and `config/lock.json` from its own directory. An isolated configuration directory does not replace dependency restoration.
