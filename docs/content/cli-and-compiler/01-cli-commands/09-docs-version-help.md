---
title: Docs, version, and help
---
Use `docs` to read the bundled guide, `version` to report the compiler version, `help` to print command usage, and `upgrade` to update CP3 itself.

## Examples

```sh
cp3c docs
cp3c docs --port 0
cp3c docs --help
cp3c version
cp3c --version
cp3c -v
cp3c help
cp3c --help
cp3c -h
```

Open the printed address, typically `http://127.0.0.1:4173/`, in a browser. Stop the server with Ctrl+C.

## `docs`: guide bundled in the compiler

`cp3c docs` serves the documentation included **in the compiler binary**, frozen at build time, on the local machine only. It binds the loopback address (`127.0.0.1`), so it is not reachable from other machines and requires no network access.

| Flag | Default | Meaning |
| --- | --- | --- |
| `--port <0-65535>` | `4173` | TCP port to listen on. `0` asks the operating system for a free port; the chosen address is printed. |
| `--help`, `-h` | — | Print `Usage: cp3 docs [--port <0-65535>]` and exit `0`. |

Any other token is a usage error (exit `2`). `--port` with a missing or non-numeric value, or a number above `65535`, is also a usage error. If the port is already taken, the command reports that it could not listen on `127.0.0.1:<port>` and exits `1`.

Notes:

- The server runs until interrupted. That behaviour is normal, not a hang.
- The guide served is bundled with the compiler version in use. If the web copy and `cp3c docs` disagree, the binary differs in version from the website; the binary is authoritative for flag behaviour.
- `docs` never runs project scripts or hooks, like `lsp` and `dap` (see [Editor, LSP, and DAP](./08-editor-lsp-and-dap.md)).

## `version`

`version` as the first word, or `-v` / `--version` as the first word, prints one line — the program name followed by this build's version number — and nothing else, and exits `0`. No other arguments are read. Include this line (with the operating system) in every defect report; see [Diagnostics](../06-diagnostics.md).

Common pitfall: `-v` **after** a command means `--verbose`, not version. `cp3c run -v app.cp3` builds verbosely; it does not print the version. Position determines the meaning.

## `help`: usage summary

`help` as the first word, or `-h` / `--help` as the first word, prints the full usage text (commands, options, exit codes) to standard output and exits `0`. With no arguments, `cp3c` prints the same usage and exits `0`.

After any other command word, `--help` is **not** special: `cp3c build --help` is an unknown-option usage error (exit `2`). The only commands with their own help flags are `cp3c toolchain help` (also `toolchain --help`), `cp3c docs --help`, and `cp3c native-install --help`.

The usage text is a summary. Most value flags accept both `--name value` and `--name=value` forms. If the summary and the observed behaviour of a command disagree, the observed behaviour prevails.

## Upgrade CP3

`cp3c upgrade --dry-run` shows the proposed compiler upgrade. `cp3c upgrade` checks the latest public CP3 GitHub release and verifies the chosen installer against its SHA-256 manifest. Use `--yes` to approve a noninteractive upgrade, or `--json` for machine-readable output. To update a project dependency, see [Update an installed package](/package-management/01-using-packages/02-link-update-and-remove/#update-an-installed-package).
