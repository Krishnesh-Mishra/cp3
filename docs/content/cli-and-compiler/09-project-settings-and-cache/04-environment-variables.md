---
title: Environment variables
---
An **environment variable** is a named setting that the shell passes to every program it launches. CP3 reads several such variables. Most are optional refinements; two are internal mechanisms encountered in scripts. Each entry below was verified in the source that reads it.

## User-settable variables

| Variable | Effect | Default when unset |
| --- | --- | --- |
| `CP3_TOOLCHAIN` | Pin the C++ compiler for the session, using the same spellings as the flag (`clang`, `clang@18`, a path). Sits between `--toolchain` and the project pin in precedence. See [Native toolchains](../05-native-toolchains.md). | Unset: no environment pin. |
| `CP3_CONFIG_DIR` | Override the directory holding `toolchain.conf` (and the update-check records). Used by tests and CI to isolate configuration. | `%APPDATA%\cp3` on Windows; `$XDG_CONFIG_HOME/cp3` or `~/.config/cp3` elsewhere. |
| `NO_COLOR` | Disable colour in pretty diagnostic rendering. Presence (any value, even empty handling aside) turns colour off; layout stays. | Unset: colour on interactive terminals. |
| `CP3_NO_UPDATE_CHECK` | Silence the background "newer compiler available" reminder most commands may print. Any non-empty value disables it. | Unset: the periodic check may run (cached, throttled). |
| `CP3_GITHUB_API_URL` | Override the GitHub API base URL used by install/update/upgrade network calls. Mainly for mirrors, proxies, and tests. | The public GitHub API endpoint. |
| `CP3_ROOT` | Tell parts of the toolchain (editor VSIX lookup, runtime location) where the CP3 installation root is, when it cannot be derived from the executable path. | Derived from the executable's location. |
| `CP3_MINGW_ROOT` | Point Windows target probing at a specific MinGW-w64 installation root. | Probed from the selected compiler's location. |

## Variable set by the compiler

| Variable | Effect |
| --- | --- |
| `CP3_SCRIPT_GUARD` | Set to `1` inside shells spawned by the compiler for `package.json` scripts and hooks, so nested `cp3c` calls skip hook and script dispatch instead of recursing. Manual setting is not required; its presence in a script environment indicates a parent `cp3c` invocation. See [Scripts and hooks](../01-cli-commands/07-scripts-and-hooks.md). |

## Internal debug switches (for compiler developers)

These exist to debug the compiler itself. Setting them in normal use is harmless but unnecessary:

| Variable | Effect |
| --- | --- |
| `CP3_INCREMENTAL_DEBUG` | Extra diagnostics around incremental reuse decisions in `run`. |
| `CP3_DEV_WATCH_DEBUG` | Extra diagnostics from the `dev` file watcher. |

## Usage guidance

- Set variables for a **single command** by prefixing them in the shell (`CP3_TOOLCHAIN=clang@18 cp3c build` on POSIX shells), or use the corresponding flag (`--toolchain clang@18`) when one exists. Flags remain visible in the recorded command line; environment variables do not.
- **`CP3_CONFIG_DIR` provides CI isolation**: point it at a fresh directory so that global toolchain pins cannot affect other jobs.
- If behaviour differs between a terminal and CI, compare these variables first. In most cases, the "same" command executes under different pins.

## Precedence with environment variables

Toolchain choice resolves as: `--toolchain` flag → `CP3_TOOLCHAIN` → project `package.json` pin → global `toolchain.conf` (in `CP3_CONFIG_DIR` or the platform default) → bundled Clang → auto-detection. Editor and runtime location resolve `CP3_ROOT` before falling back to executable-relative derivation. The update reminder consults its cache under the same config directory `CP3_CONFIG_DIR` selects — one more reason that variable isolates a machine completely.
