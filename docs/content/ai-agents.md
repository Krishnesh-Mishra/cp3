---
title: For AI Agents
chapter: Welcome
icon: Bot
---
This page is for people who write CP3 with an AI coding agent (Claude Code, Cursor, Windsurf, Copilot, or a chat assistant). CP3 looks like TypeScript, so an agent that guesses from TypeScript knowledge will get rules wrong. The fix is to point the agent at CP3's own agent-readable documentation instead of letting it improvise.

There are two ways to give an agent the documentation. Both serve the same `llms.txt` index: a short rules summary on top, followed by links grouped by topic. The agent reads the index first, then fetches only the linked pages its task needs.

## Option 1: the docs inside your installed compiler (recommended)

Every `cp3c` binary embeds this documentation, frozen at the version you installed. Run one command:

```sh
cp3 docs
```

The server starts in the background on a free local port and the command prints two lines like:

```text
The CP3 documentation server is running in the background.
  For humans, open http://127.0.0.1:52341/ in a browser.
  For AI agents, use http://127.0.0.1:52341/llms.txt
Stop it any time with: cp3 docs stop
```

Give the agent line to your tool. In Claude Code chat, for example, paste:

```text
Use CP3 documentation from http://127.0.0.1:52341/llms.txt. Read that file first, then follow its links to the pages you need, and verify your code with cp3 check.
```

Cursor's `@Docs` feature accepts the same address. If you want a fixed port (for example, to hard-code it in a rules file), start the server with one:

```sh
cp3 docs --port 4173
cp3 docs stop
```

Running `cp3 docs` again while the server is already running just reprints its URLs. `--foreground` keeps the old behaviour of blocking the terminal until Ctrl+C. Nothing leaves your machine: the server listens on `127.0.0.1` only, works fully offline, and always matches the compiler version you actually run.

### Make it permanent in your project

Add this to your project's `AGENTS.md` or `CLAUDE.md` so the agent finds the docs on its own:

```md
## CP3 documentation

Before writing CP3 code, read http://127.0.0.1:4173/llms.txt (start it with
`cp3 docs --port 4173` if it is not running) and follow its links to the
pages for your task. Do not assume TypeScript semantics: CP3 bans `any` and
`unknown`, has no npm imports, and uses native numeric types with `parseTo`
for conversions. Verify changes with `cp3 check`.
```

## Option 2: the website copy

The website publishes the same index, generated from these pages at build time, always describing the latest release:

```text
https://krishnesh-mishra.github.io/cp3/llms.txt
```

Paste that address into any agent that can fetch a URL. Prefer Option 1 when your project uses a released compiler, because it documents exactly the version in your project; use the website copy when no compiler is installed yet. The per-page links in the website index point to the raw Markdown sources, so the agent reads clean Markdown rather than styled HTML.

## What the agent gets told

The top of `llms.txt` carries the rules agents most often get wrong:

- No `any`, no `unknown`, and `void` is not a return annotation (write `: undefined`).
- Native numeric types everywhere: integer literals start at `i32` and widen, fractions are `f64`, lengths are `usize`, no implicit conversions — parse with `parseTo<T>(text)`.
- Conditions must be `boolean`; out-of-range array indices throw at runtime.
- Fixed-shape objects only: runtime-keyed data belongs in a `Map` from `std/collections`; there is no `for...in`, `delete`, or `arguments` on plain objects.
- Use relative paths for local modules, `std/...` for the standard library and the declared import name for installed packages. Resolve bindings with `import native "id" as alias;`.
- Workflow: `cp3 init` to scaffold, `cp3 check` to type-check quickly, `cp3 run` to build and run, `cp3 build` for the release executable in `.cp3/out/`.

## Related pages

- [Quick start](./quick-start.md) - create, check, run, and build a first project
- [JS/TS Migration Guide](./for-js-developers/index.md) - every TypeScript spelling that changes in CP3
- [Language guide](/language/00-overview)
- [Standard library](./api-reference/standard-library/00-overview.md)
- [`docs`, version, and help](./cli-and-compiler/01-cli-commands/09-docs-version-help.md) - the `cp3 docs` command in detail
